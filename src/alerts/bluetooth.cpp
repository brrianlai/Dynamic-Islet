namespace Alerts {

void ShowStatusPill(StatusKind kind, std::wstring title, std::wstring detail, winrt::guid device = {}) {
    PostEvent(StatusRaised{.kind = kind, .title = std::move(title), .detail = std::move(detail), .device = device});
}

// Paired Bluetooth devices (classic and LE), watched for connecting. Windows calls back on threads of its own.
namespace BluetoothWatch {
using namespace winrt::Windows::Devices;
std::mutex m;
struct Device {
    std::wstring name;
    bool connected = false;
    winrt::guid container{};   // the same as its audio output's
};
std::unordered_map<std::wstring, Device> known;   // by id
std::wstring lastName;
double lastAt = -100.0;
constexpr wchar_t kConnected[] = L"System.Devices.Aep.IsConnected";
constexpr wchar_t kContainer[] = L"System.Devices.Aep.ContainerId";

void Changed(const Enumeration::DeviceInformationUpdate& update) {
    const auto value = update.Properties().TryLookup(kConnected);
    if (!value) return;
    const bool connected = winrt::unbox_value_or<bool>(value, false);
    std::lock_guard lock(m);
    const auto it = known.find(std::wstring(update.Id()));
	if (Tasks::Stopping() || it == known.end()) return;
    Device& device = it->second;
    if (const auto container = update.Properties().TryLookup(kContainer)) device.container = winrt::unbox_value_or<winrt::guid>(container, {});
    const std::wstring& name = device.name;
    if (std::exchange(device.connected, connected) || !connected || name.empty() || !CurrentSettings()->bluetoothAlerts) return;
    const double now = NowSeconds();
    if (name == lastName && now - lastAt < 5.0) return;   // one device can show up as classic and LE
    lastName = name;
    lastAt = now;
    ShowStatusPill(StatusKind::Bluetooth, L"Connected", name, device.container);
}
enum class Transport { Classic, LowEnergy };

// One task per transport. A partial setup failure releases only its own subscriptions.
Task<> Follow(Transport transport) {
	DeviceWatch watch;
	try {
		const auto selector = transport == Transport::Classic
			? Bluetooth::BluetoothDevice::GetDeviceSelectorFromPairingState(true)
			: Bluetooth::BluetoothLEDevice::GetDeviceSelectorFromPairingState(true);
		watch.source = Enumeration::DeviceInformation::CreateWatcher(selector, {winrt::hstring(kConnected), winrt::hstring(kContainer)},
			Enumeration::DeviceInformationKind::AssociationEndpoint);
		watch.added = watch.source.Added(winrt::auto_revoke, [](const auto&, const Enumeration::DeviceInformation& info) {
			bool connected = false;
			if (auto v = info.Properties().TryLookup(kConnected)) connected = winrt::unbox_value_or<bool>(v, false);
			winrt::guid container{};
			if (auto v = info.Properties().TryLookup(kContainer)) container = winrt::unbox_value_or<winrt::guid>(v, {});
			std::lock_guard lock(m);
			if (!Tasks::Stopping()) known[std::wstring(info.Id())] = {std::wstring(info.Name()), connected, container};
		});
		watch.updated = watch.source.Updated(winrt::auto_revoke, [](const auto&, const Enumeration::DeviceInformationUpdate& update) {
			Changed(update);
		});
		watch.removed = watch.source.Removed(winrt::auto_revoke, [](const auto&, const Enumeration::DeviceInformationUpdate& gone) {
			std::lock_guard lock(m);
			if (!Tasks::Stopping()) known.erase(std::wstring(gone.Id()));
		});
		watch.Start();
		co_await winrt::resume_on_signal(Tasks::stopped.get());
	} catch (...) {
		Wh_Log(L"Bluetooth watcher unavailable");
	}
}
}

}
