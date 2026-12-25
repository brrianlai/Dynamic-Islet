// The screens, and the one the island is on.

HMONITOR PrimaryMonitor() { return MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY); }

// @testing
std::optional<POINT> g_pretendPointer;   // the tests have a desktop, but no mouse on it. Window thread
std::optional<DWORD> g_pretendInput;       // when a key or the mouse was last used: whoever runs the tests may be typing
bool g_pretendTwoScreens = false;   // the halves of the primary one, as 1 and 2: most PCs that run the tests have one
HMONITOR PretendScreen(int which) { return reinterpret_cast<HMONITOR>(static_cast<INT_PTR>(which)); }
// @end testing
// False for one that is no longer there.
bool ScreenOf(HMONITOR monitor, MONITORINFO& info) {
    info = {.cbSize = sizeof(info)};
    // @testing
    if (g_pretendTwoScreens && (monitor == PretendScreen(1) || monitor == PretendScreen(2))) {
        GetMonitorInfoW(PrimaryMonitor(), &info);
        const LONG middle = (info.rcWork.left + info.rcWork.right) / 2;
        (monitor == PretendScreen(1) ? info.rcWork.right : info.rcWork.left) = middle;
        info.rcMonitor = info.rcWork;
        return true;
    }
    // @end testing
    return monitor && GetMonitorInfoW(monitor, &info);
}

// All of them, in the order the setting counts them: Display 1 is the first.
std::vector<HMONITOR> Screens() {
    // @testing
    if (g_pretendTwoScreens) return {PretendScreen(1), PretendScreen(2)};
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
    if (g_pretendTwoScreens) return monitor == PretendScreen(1) ? L"pretend 1" : L"pretend 2";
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
        GetCursorPos(&pointer);
        // @testing
        if (g_pretendPointer) pointer = *g_pretendPointer;
        if (g_pretendTwoScreens) {
            MONITORINFO right;
            ScreenOf(PretendScreen(2), right);
            return g_followed = PretendScreen(pointer.x >= right.rcWork.left ? 2 : 1);
        }
        // @end testing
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
