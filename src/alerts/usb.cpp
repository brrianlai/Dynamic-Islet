// Something plugged into USB. A dock or a headset is several devices at once, and each gets its proper name a moment
// later, so they are looked at together once it is quiet. Windows calls back on threads of its own.
namespace Alerts::UsbWatch {
using namespace winrt::Windows::Devices;
constexpr wchar_t kUsbDevices[] = L"System.Devices.InterfaceClassGuid:=\"{A5DCBF10-6530-11D2-901F-00C04FB951ED}\""
                                  L" AND System.Devices.InterfaceEnabled:=System.StructuredQueryType.Boolean#True";
constexpr wchar_t kContainer[] = L"System.Devices.ContainerId";   // the whole thing it is a part of
constexpr winrt::guid kThisPc{0x00000000, 0x0000, 0x0000, {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}};
constexpr int kSettleMs = 1200;

std::mutex m;
std::vector<winrt::hstring> arrived;
Signal plugged;
std::atomic<bool> listed{false};        // the devices that were there all along have been counted
std::atomic<double> quietUntil{-1.0};

// After sleep, all of them turn up again.
void Woke() { quietUntil = NowSeconds() + 10.0; }

// Empty: nothing to say.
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
        co_return std::wstring();
    }
}

Task<> Follow() {
	DeviceWatch watch;
	try {
		watch.source = Enumeration::DeviceInformation::CreateWatcher(winrt::hstring(kUsbDevices));
		watch.added = watch.source.Added(winrt::auto_revoke, [](const auto&, const Enumeration::DeviceInformation& device) {
			if (!listed || NowSeconds() < quietUntil) return;
			std::lock_guard lock(m);
			if (Tasks::Stopping()) return;
			arrived.push_back(device.Id());
			plugged.Set();
		});
		watch.listed = watch.source.EnumerationCompleted(winrt::auto_revoke, [](const auto&, const auto&) {
			if (!Tasks::Stopping()) listed = true;
		});
		// Windows needs these two handlers to keep delivering additions.
		watch.updated = watch.source.Updated(winrt::auto_revoke, [](const auto&, const auto&) {});
		watch.removed = watch.source.Removed(winrt::auto_revoke, [](const auto&, const auto&) {});
		watch.Start();
	} catch (...) {
		Wh_Log(L"USB watcher unavailable");
		co_return;
	}
	while (!Tasks::Stopping()) {
		co_await plugged.Wait();
		if (Tasks::Stopping()) co_return;
		while (co_await plugged.Wait(kSettleMs)) {
			if (Tasks::Stopping()) co_return;
		}
		std::vector<winrt::hstring> ids;
		{
			std::lock_guard lock(m);
			ids.swap(arrived);
		}
		if (!CurrentSettings()->usbAlerts) continue;
		std::vector<std::wstring> names;
		for (const winrt::hstring& id : ids) {
			names.push_back(co_await NameOf(id));
			if (Tasks::Stopping()) co_return;
		}
		if (const std::wstring name = Say(names); !name.empty()) ShowStatusPill(StatusKind::Usb, L"Connected", name);
	}
}
}
