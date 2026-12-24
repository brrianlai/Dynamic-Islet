// Battery and Bluetooth alerts
namespace Alerts {

void ShowStatusPill(StatusKind kind, std::wstring title, std::wstring detail, int percent = 0) {
    PostEvent(StatusRaised{kind, std::move(title), std::move(detail), percent});
}

void ShowLowBattery(int percent) {
    ShowStatusPill(StatusKind::BatteryLow, BatteryTitle(percent), L"Click for battery settings", percent);
}

// Low power mode is Windows' energy saver, or battery saver before that. `percent` -1: a PC without a battery.
void ShowLowPower(int percent) {
    if (percent < 0) ShowStatusPill(StatusKind::LowPower, L"Low power mode", L"On", percent);
    else ShowStatusPill(StatusKind::LowPower, BatteryTitle(percent), L"Low power mode on", percent);
}

// Battery saver going on or off. Its value is in SYSTEM_POWER_STATUS too.
constexpr GUID kBatterySaverStatus = {0xE00958C0, 0xC213, 0x4ACE, {0xAC, 0x77, 0xFE, 0xCC, 0xED, 0x2E, 0xEE, 0xA5}};
// Tells of the energy saver, also on PCs without a battery. From Windows 11 24H2 on: 0 off, 1 or 2 on.
constexpr GUID kEnergySaverStatus = {0x550E8400, 0xE29B, 0x41D4, {0xA7, 0x16, 0x44, 0x66, 0x55, 0x44, 0x00, 0x00}};

// Window thread: called on power notifications, and now and then while plugged in, as charging may stop without one.
// Windows has no general charge limit, but Surface smart charging and some laptop makers' apps stop at about 80%, so
// "Charged" means the battery stopped charging while plugged in, not only that it reached 100%.
namespace BatteryWatch {
// What Windows said last, -1 when it hasn't yet, and which alerts that has led to.
struct Known {
    int percent = -1, ac = -1, energySaver = -1, saver = -1;
    bool charging = false, lowShown = false, criticalShown = false, chargedShown = false;
    Battery said;
} known;
bool PluggedIn() { return known.ac == 1; }

// A power message that came with a value.
void Told(const POWERBROADCAST_SETTING& message) {
    DWORD value = 0;
    if (!IsEqualGUID(message.PowerSetting, kEnergySaverStatus) || message.DataLength < sizeof(value)) return;
    memcpy(&value, message.Data, sizeof(value));
    // Its first word says how things are, not that something happened.
    if (std::exchange(known.energySaver, value != 0) < 0 && value) known.saver = 1;
}

void Look(const SYSTEM_POWER_STATUS& s, const Settings& settings) {
    const bool saver = known.energySaver > 0 || s.SystemStatusFlag == 1;
    const bool none = (s.BatteryFlag & 128) || s.BatteryLifePercent > 100;
    if (none || s.BatteryFlag != 255) {
        const Battery is{none ? -1 : s.BatteryLifePercent, s.ACLineStatus == 1, saver};
        if (std::exchange(known.said, is) != is) PostEvent(BatteryRead{is});
    }
    // On since before the island was: nothing new.
    if (std::exchange(known.saver, saver) == 0 && saver && settings.batteryAlerts) {
        ShowLowPower(none ? -1 : s.BatteryLifePercent);
        if (!none && s.BatteryLifePercent <= 20) known.lowShown = true;
        if (!none && s.BatteryLifePercent <= 10) known.criticalShown = true;
    }
    if (none || s.BatteryFlag == 255) return;
    const int pct = s.BatteryLifePercent;
    const int ac = s.ACLineStatus == 1 ? 1 : 0;
    const bool charging = (s.BatteryFlag & 8) != 0;
    const bool first = known.percent < 0;
    const int prevAc = known.ac;
    const bool prevCharging = known.charging;
    known.percent = pct;
    known.ac = ac;
    known.charging = charging;
    if (first) {
        known.chargedShown = ac && !charging;
        return;
    }
    if (!settings.batteryAlerts) return;
    const std::wstring pctText = std::format(L"{}%", pct);
    if (ac && prevAc == 0) {
        known.chargedShown = false;
        known.lowShown = known.criticalShown = false;
        if (pct >= 100) known.chargedShown = true;   // plugged in full: there is nothing to charge
        ShowStatusPill(known.chargedShown ? StatusKind::Charged : StatusKind::Charging, known.chargedShown ? L"Charged" : L"Charging", pctText, pct);
        return;
    }
    if (!ac) {
        known.chargedShown = false;
        if (pct > 25) known.lowShown = known.criticalShown = false;
        if (pct <= 10 && !known.criticalShown) {
            known.criticalShown = known.lowShown = true;
            saver ? ShowLowPower(pct) : ShowLowBattery(pct);
        } else if (pct <= 20 && !known.lowShown) {
            known.lowShown = true;
            saver ? ShowLowPower(pct) : ShowLowBattery(pct);
        }
        return;
    }
    if (!known.chargedShown && ((prevCharging && !charging && pct >= 50) || pct >= 100)) {
        known.chargedShown = true;
        ShowStatusPill(StatusKind::Charged, L"Charged", pctText, pct);
    }
}

void Check(const Settings& settings) {
    SYSTEM_POWER_STATUS s{};
    if (ReadPower(s)) Look(s, settings);
}
}  // namespace BatteryWatch

// Paired Bluetooth devices (classic and LE), watched for their connected flag going from off to on. Windows calls back
// with the changes, on threads of its own.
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
}  // namespace BluetoothWatch

}  // namespace Alerts
