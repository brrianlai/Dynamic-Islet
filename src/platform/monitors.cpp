// The screens, and the one the island is on.

HMONITOR PrimaryMonitor() { return MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY); }

// @testing
std::optional<POINT> g_pretendPointer;   // the tests have a desktop, but no mouse on it. Window thread
std::optional<DWORD> g_pretendInput;       // when a key or the mouse was last used: whoever runs the tests may be typing
// Parts of the primary one that count as screens, from 1 on: most PCs that run the tests have one.
struct Pretended { RECT work; float scale = 1.0f; };
std::vector<Pretended> g_pretendScreens;
HMONITOR PretendScreen(int which) { return reinterpret_cast<HMONITOR>(static_cast<INT_PTR>(which)); }
const Pretended* PretendedAt(HMONITOR monitor) {
    const auto which = reinterpret_cast<uintptr_t>(monitor);
    return which >= 1 && which <= g_pretendScreens.size() ? &g_pretendScreens[which - 1] : nullptr;
}
RECT PrimaryWorkRect() {
    MONITORINFO info = {.cbSize = sizeof(info)};
    GetMonitorInfoW(PrimaryMonitor(), &info);
    return info.rcWork;
}
// Its halves.
std::vector<Pretended> TwoScreens() {
    const RECT all = PrimaryWorkRect();
    const LONG middle = (all.left + all.right) / 2;
    return {{{all.left, all.top, middle, all.bottom}}, {{middle, all.top, all.right, all.bottom}}};
}
// @end testing
// False for one that is no longer there.
bool ScreenOf(HMONITOR monitor, MONITORINFO& info) {
    info = {.cbSize = sizeof(info)};
    // @testing
    if (const Pretended* screen = PretendedAt(monitor)) {
        info.rcMonitor = info.rcWork = screen->work;
        return true;
    }
    // @end testing
    return monitor && GetMonitorInfoW(monitor, &info);
}

// All of them, in the order the setting counts them: Display 1 is the first.
std::vector<HMONITOR> Screens() {
    // @testing
    if (!g_pretendScreens.empty()) {
        std::vector<HMONITOR> pretended;
        for (size_t i = 1; i <= g_pretendScreens.size(); ++i) pretended.push_back(PretendScreen(static_cast<int>(i)));
        return pretended;
    }
    // @end testing
    std::vector<HMONITOR> all;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR monitor, HDC, LPRECT, LPARAM to) CALLBACK -> BOOL {
        reinterpret_cast<std::vector<HMONITOR>*>(to)->push_back(monitor);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&all));
    return all;
}
// What a screen goes by from one start to the next, whatever its number is by then. Empty if Windows doesn't say.
std::wstring ScreenId(HMONITOR monitor) {
    // @testing
    if (PretendedAt(monitor)) return std::format(L"pretend {}", reinterpret_cast<uintptr_t>(monitor));
    // @end testing
    MONITORINFOEXW info = {};
    info.cbSize = sizeof(info);
    DISPLAY_DEVICEW device = {.cb = sizeof(device)};
    return GetMonitorInfoW(monitor, &info) && EnumDisplayDevicesW(info.szDevice, 0, &device, EDD_GET_DEVICE_INTERFACE_NAME) ? device.DeviceID : L"";
}
// The name each says it has, "DELL U2720Q", by its id.
std::map<std::wstring, std::wstring> ScreenNames() {
    std::map<std::wstring, std::wstring> names;
    UINT32 pathCount = 0, modeCount = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount) != ERROR_SUCCESS) return names;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr) != ERROR_SUCCESS) return names;
    paths.resize(pathCount);
    for (const DISPLAYCONFIG_PATH_INFO& path : paths) {
        DISPLAYCONFIG_TARGET_DEVICE_NAME target = {};
        target.header = {DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME, sizeof(target), path.targetInfo.adapterId, path.targetInfo.id};
        if (DisplayConfigGetDeviceInfo(&target.header) != ERROR_SUCCESS) continue;
        const auto by = target.outputTechnology;
        const bool builtIn = by == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INTERNAL || by == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_LVDS ||
                             by == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EMBEDDED || by == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_UDI_EMBEDDED;
        names[ToLowerCopy(target.monitorDevicePath)] = builtIn ? L"Built-in display" : target.monitorFriendlyDeviceName;
    }
    return names;
}

// Which screen the island belongs on. The Monitor setting says so, until another is picked in the right-click menu. That is
// kept with the setting it was picked over, and is forgotten once the setting is changed.
namespace ShowOn {
const std::wstring kPrimary = L"primary", kPointer = L"follow";   // or a ScreenId

std::wstring Stored(int setting, const std::wstring& picked) { return std::format(L"{} {}", setting, picked); }
std::wstring From(const std::wstring& stored, int setting) {
    const std::wstring over = Stored(setting, L"");
    return stored.starts_with(over) ? stored.substr(over.size()) : L"";
}

bool FollowsPointer(const Settings& s) { return s.showOn.empty() ? s.targetMonitor == -1 : s.showOn == kPointer; }
// The one that was chosen by its number or its id, as a place in the list. -1: the primary one, also if it is unplugged.
int Place(const Settings& s, const std::vector<HMONITOR>& screens) {
    if (s.showOn.empty()) return s.targetMonitor > 0 && static_cast<size_t>(s.targetMonitor) <= screens.size() ? s.targetMonitor - 1 : -1;
    const auto at = std::ranges::find_if(screens, [&](HMONITOR screen) { return EqualsNoCase(ScreenId(screen), s.showOn); });
    return at == screens.end() ? -1 : static_cast<int>(at - screens.begin());
}
}  // namespace ShowOn

std::atomic<HMONITOR> g_followed{nullptr};   // the one the pointer was on, when the island follows it

HMONITOR GetAnchorMonitorFor(const Settings& settings) {
    if (ShowOn::FollowsPointer(settings)) {
        // Something on the island is held: it stays where it is until that is let go of, wherever the pointer slips to.
        if (const HMONITOR last = g_followed; last && g_hwnd && GetCapture() == g_hwnd) return last;
        POINT pointer = {};
        const bool known = GetCursorPos(&pointer) != FALSE;   // not on the lock screen
        // @testing
        if (g_pretendPointer) pointer = *g_pretendPointer;
        for (size_t i = g_pretendScreens.size(); i > 0; --i) {
            if (i == 1 || PtInRect(&g_pretendScreens[i - 1].work, pointer)) return g_followed = PretendScreen(static_cast<int>(i));
        }
        // @end testing
        MONITORINFO there = {.cbSize = sizeof(there)};
        if (const HMONITOR last = g_followed; !known && last && GetMonitorInfoW(last, &there)) return last;   // unless it was unplugged
        return g_followed = MonitorFromPoint(pointer, MONITOR_DEFAULTTONEAREST);
    }
    if (settings.showOn.empty() ? settings.targetMonitor == 0 : settings.showOn == ShowOn::kPrimary) return PrimaryMonitor();
    const std::vector<HMONITOR> screens = Screens();
    const int place = ShowOn::Place(settings, screens);
    return place < 0 ? PrimaryMonitor() : screens[static_cast<size_t>(place)];
}

// The one the island is on. When it is to be on another, it shrinks away here first, and then the loop says so.
std::atomic<HMONITOR> g_islandOn{nullptr};
HMONITOR GetAnchorMonitor() {
    MONITORINFO info;
    const HMONITOR on = g_islandOn;
    return ScreenOf(on, info) ? on : GetAnchorMonitorFor(*CurrentSettings());
}

// Without the taskbar.
RECT GetAnchorWorkRect() {
    MONITORINFO info;
    ScreenOf(GetAnchorMonitor(), info);
    return info.rcWork;
}

// Windows' scaling: 1.5 for 150 %.
float GetMonitorDpiScale(HMONITOR monitor) {
    // @testing
    if (const Pretended* screen = PretendedAt(monitor)) return screen->scale;
    // @end testing
    UINT across = 96, down = 96;
    GetDpiForMonitor(monitor ? monitor : PrimaryMonitor(), MDT_EFFECTIVE_DPI, &across, &down);
    return static_cast<float>(across) / 96.0f;
}

int GetMonitorRefreshRate(HMONITOR monitor) {
    MONITORINFOEXW info = {};
    info.cbSize = sizeof(info);
    DEVMODEW mode = {.dmSize = sizeof(mode)};
    const bool known = GetMonitorInfoW(monitor, &info) && EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode);
    // 0 and 1 mean the hardware's own rate.
    const int rate = known && mode.dmDisplayFrequency > 1 ? static_cast<int>(mode.dmDisplayFrequency) : GetDeviceCaps(wil::GetDC(nullptr).get(), VREFRESH);
    return rate > 1 ? rate : 60;
}
