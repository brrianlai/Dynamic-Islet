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
// One device can connect twice, as classic and LE, and both have its container id. One without counts on its own.
struct Connections {
	std::unordered_map<std::wstring, Device> known;   // by id

	// What has changed about one. The device, if that was the first of its connections to come up.
	std::optional<Device> Change(const std::wstring& id, std::optional<bool> connected, std::optional<winrt::guid> container) {
		const auto it = known.find(id);
		if (it == known.end()) return {};
		Device& device = it->second;
		if (container) device.container = *container;
		if (!connected || std::exchange(device.connected, *connected) || !*connected || device.name.empty()) return {};
		const bool another = device.container != winrt::guid{} && std::ranges::any_of(known, [&](const auto& other) {
			return other.first != id && other.second.connected && other.second.container == device.container && !other.second.name.empty();
		});
		return another ? std::nullopt : std::optional(device);
	}
} connections;
constexpr wchar_t kConnected[] = L"System.Devices.Aep.IsConnected";
constexpr wchar_t kContainer[] = L"System.Devices.Aep.ContainerId";

void Changed(const Enumeration::DeviceInformationUpdate& update) {
	std::optional<bool> connected;
	if (const auto value = update.Properties().TryLookup(kConnected)) connected = winrt::unbox_value_or<bool>(value, false);
	std::optional<winrt::guid> container;
	if (const auto value = update.Properties().TryLookup(kContainer)) container = winrt::unbox_value_or<winrt::guid>(value, {});
	std::lock_guard lock(m);
	if (Tasks::Stopping()) return;
	const auto device = connections.Change(std::wstring(update.Id()), connected, container);
	if (device && CurrentSettings()->bluetoothAlerts) ShowStatusPill(StatusKind::Bluetooth, L"Connected", device->name, device->container);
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
			if (!Tasks::Stopping()) connections.known[std::wstring(info.Id())] = {std::wstring(info.Name()), connected, container};
		});
		watch.updated = watch.source.Updated(winrt::auto_revoke, [](const auto&, const Enumeration::DeviceInformationUpdate& update) {
			Changed(update);
		});
		watch.removed = watch.source.Removed(winrt::auto_revoke, [](const auto&, const Enumeration::DeviceInformationUpdate& gone) {
			std::lock_guard lock(m);
			if (!Tasks::Stopping()) connections.known.erase(std::wstring(gone.Id()));
		});
		watch.Start();
		co_await winrt::resume_on_signal(Tasks::stopped.get());
	} catch (...) {
		Wh_Log(L"Bluetooth watcher unavailable");
	}
}
}

}
