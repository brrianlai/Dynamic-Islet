// The screens, and the one the island is on.

HMONITOR PrimaryMonitor() { return MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY); }

std::atomic<HMONITOR> g_followed{nullptr};   // the one the pointer was on, for the setting that follows it

// As in the setting: 0 is the primary one, -1 the one with the pointer, and from 1 they are counted.
HMONITOR GetAnchorMonitorFor(int target) {
    if (target == -1) {
        // Something on the island is held: it stays where it is until that is let go of, wherever the pointer slips to.
        if (const HMONITOR last = g_followed; last && g_hwnd && GetCapture() == g_hwnd) return last;
        POINT pointer = {};
        GetCursorPos(&pointer);
        return g_followed = MonitorFromPoint(pointer, MONITOR_DEFAULTTONEAREST);
    }
    std::vector<HMONITOR> all;
    if (target > 0) {
        EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR monitor, HDC, LPRECT, LPARAM to) CALLBACK -> BOOL {
            reinterpret_cast<std::vector<HMONITOR>*>(to)->push_back(monitor);
            return TRUE;
        }, reinterpret_cast<LPARAM>(&all));
    }
    return target > 0 && static_cast<size_t>(target) <= all.size() ? all[target - 1] : PrimaryMonitor();   // it may be unplugged
}
HMONITOR GetAnchorMonitor() { return GetAnchorMonitorFor(CurrentSettings()->targetMonitor); }

// Without the taskbar.
RECT GetAnchorWorkRect() {
    MONITORINFO info = {.cbSize = sizeof(info)};
    GetMonitorInfoW(GetAnchorMonitor(), &info);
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
