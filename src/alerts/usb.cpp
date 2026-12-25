// Something plugged into USB. Windows tells of every new device, on threads of its own. A dock or a headset is several at
// once, and a device gets its proper name a moment after it is there, so they are looked at together once it is quiet.
namespace Alerts::UsbWatch {
using namespace winrt::Windows::Devices;
constexpr wchar_t kUsbDevices[] = L"System.Devices.InterfaceClassGuid:=\"{A5DCBF10-6530-11D2-901F-00C04FB951ED}\""
                                  L" AND System.Devices.InterfaceEnabled:=System.StructuredQueryType.Boolean#True";
constexpr wchar_t kContainer[] = L"System.Devices.ContainerId";   // which whole thing it is a part of
constexpr winrt::guid kThisPc{0x00000000, 0x0000, 0x0000, {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}};
constexpr int kSettleMs = 1200;

std::mutex m;
std::vector<winrt::hstring> arrived;
Signal plugged;
std::atomic<bool> listed{false};        // those that were there all along have been counted
std::atomic<double> quietUntil{-1.0};
Enumeration::DeviceWatcher watcher{nullptr};

// Back from sleep, all of them turn up again.
void Woke() { quietUntil = NowSeconds() + 10.0; }

// What the pill says about devices that came together. Empty: nothing.
std::wstring Say(const std::vector<std::wstring>& names) {
    std::set<std::wstring> things(names.begin(), names.end());
    things.erase(L"");
    return things.empty() ? std::wstring() : things.size() == 1 ? *things.begin() : std::format(L"{} USB devices", things.size());
}

// Empty for a part of the PC itself, like the hub inside it.
Task<std::wstring> NameOf(winrt::hstring id) {
    try {
        const auto device = co_await Answered(Enumeration::DeviceInformation::CreateFromIdAsync(id, {winrt::hstring(kContainer)}));
        if (!device || winrt::unbox_value_or<winrt::guid>(device.Properties().TryLookup(kContainer), {}) == kThisPc) co_return std::wstring();
        co_return std::wstring(device.Name());
    } catch (...) {
        co_return std::wstring();   // gone again
    }
}

Task<> Follow() {
    try {
        watcher = Enumeration::DeviceInformation::CreateWatcher(winrt::hstring(kUsbDevices));
        watcher.Added([](const auto&, const Enumeration::DeviceInformation& device) {
            if (!listed || NowSeconds() < quietUntil) return;
            std::lock_guard lock(m);
            arrived.push_back(device.Id());
            plugged.Set();
        });
        watcher.EnumerationCompleted([](const auto&, const auto&) { listed = true; });
        watcher.Updated([](const auto&, const auto&) {});   // without these two it stops telling
        watcher.Removed([](const auto&, const auto&) {});
        watcher.Start();
    } catch (...) {
        Wh_Log(L"USB watcher unavailable");
        co_return;
    }
    while (co_await plugged.Wait(), !Tasks::Stopping()) {
        while (co_await plugged.Wait(kSettleMs)) if (Tasks::Stopping()) co_return;
        std::vector<winrt::hstring> ids;
        {
            std::lock_guard lock(m);
            ids.swap(arrived);
        }
        if (!CurrentSettings()->usbAlerts) continue;
        std::vector<std::wstring> names;
        for (const winrt::hstring& id : ids) names.push_back(co_await NameOf(id));
        if (const std::wstring name = Say(names); !name.empty()) ShowStatusPill(StatusKind::Usb, L"Connected", name);
    }
}

void Stop() {   // once the tasks are done
    try {
        if (watcher) watcher.Stop();
    } catch (...) {
    }
    watcher = nullptr;
}
}  // namespace Alerts::UsbWatch
