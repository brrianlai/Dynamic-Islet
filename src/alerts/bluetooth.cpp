namespace Alerts {

void ShowStatusPill(StatusKind kind, std::wstring title, std::wstring detail) {
    PostEvent(StatusRaised{kind, std::move(title), std::move(detail)});
}

// Paired Bluetooth devices (classic and LE), watched for connecting. Windows calls back on threads of its own.
namespace BluetoothWatch {
using namespace winrt::Windows::Devices;
std::mutex m;
std::unordered_map<std::wstring, std::pair<std::wstring, bool>> known;   // id -> name, connected
std::wstring lastName;
double lastAt = -100.0;
std::vector<Enumeration::DeviceWatcher> watchers;
constexpr wchar_t kConnected[] = L"System.Devices.Aep.IsConnected";

void Changed(const Enumeration::DeviceInformationUpdate& update) {
    const auto value = update.Properties().TryLookup(kConnected);
    if (!value) return;
    const bool connected = winrt::unbox_value_or<bool>(value, false);
    std::lock_guard lock(m);
    const auto it = known.find(std::wstring(update.Id()));
    if (it == known.end()) return;
    const std::wstring& name = it->second.first;
    if (std::exchange(it->second.second, connected) || !connected || name.empty() || !CurrentSettings()->bluetoothAlerts) return;
    const double now = NowSeconds();
    if (name == lastName && now - lastAt < 5.0) return;   // one device can show up as classic and LE
    lastName = name;
    lastAt = now;
    ShowStatusPill(StatusKind::Bluetooth, L"Connected", name);
}
Task<> Start() {
    try {
        for (const winrt::hstring& selector : {Bluetooth::BluetoothDevice::GetDeviceSelectorFromPairingState(true),
                                               Bluetooth::BluetoothLEDevice::GetDeviceSelectorFromPairingState(true)}) {
            auto w = Enumeration::DeviceInformation::CreateWatcher(selector, {winrt::hstring(kConnected)},
                                                                    Enumeration::DeviceInformationKind::AssociationEndpoint);
            w.Added([](const auto&, const Enumeration::DeviceInformation& info) {
                bool connected = false;
                if (auto v = info.Properties().TryLookup(kConnected)) connected = winrt::unbox_value_or<bool>(v, false);
                std::lock_guard lock(m);
                known[std::wstring(info.Id())] = {std::wstring(info.Name()), connected};
            });
            w.Updated([](const auto&, const Enumeration::DeviceInformationUpdate& update) { Changed(update); });
            w.Removed([](const auto&, const Enumeration::DeviceInformationUpdate& gone) {
                std::lock_guard lock(m);
                known.erase(std::wstring(gone.Id()));
            });
            w.Start();
            watchers.push_back(w);
        }
    } catch (...) {
        Wh_Log(L"Bluetooth watcher unavailable");
    }
    co_return;
}
void Stop() {   // once the tasks are done
    for (auto& w : watchers) {
        try {
            w.Stop();
        } catch (...) {
        }
    }
    watchers.clear();
}
}

}
