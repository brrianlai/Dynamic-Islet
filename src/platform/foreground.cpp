// What is in front, and whether the island makes way for it.

// @testing
std::atomic<HWND> g_pretendFront{nullptr};   // the tests' desktop has none
// @end testing
HWND FrontWindow() {
    // @testing
    if (const HWND front = g_pretendFront) return front;
    // @end testing
    return GetForegroundWindow();
}

// The app in front. The island taking the keyboard doesn't change which one that is: the one the keys came from.
HWND AppInFront(HWND island) {
    const HWND front = FrontWindow();
    return front == island && IslandKeys::previous ? IslandKeys::previous : front;
}

// Whether it covers the whole screen that the island is on.
bool IsForegroundFullscreen(HWND island) {
    const HWND front = AppInFront(island);
    if (!front || front == island || front == GetDesktopWindow() || front == GetShellWindow() || !IsWindowVisible(front)) return false;
    RECT area = {};
    if (!GetClientRect(front, &area)) return false;
    MapWindowPoints(front, nullptr, reinterpret_cast<POINT*>(&area), 2);
    const HMONITOR monitor = MonitorFromWindow(front, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info = {.cbSize = sizeof(info)};
    if (monitor != GetAnchorMonitor() || !GetMonitorInfoW(monitor, &info)) return false;
    const RECT& screen = info.rcMonitor;
    if (area.left > screen.left || area.top > screen.top || area.right < screen.right || area.bottom < screen.bottom) return false;

    // Which program it is comes last: that takes the longest to find out, and most windows don't get here.
    const std::wstring kind = WindowClass(front);
    if (kind == L"WorkerW" || kind == L"Progman" || kind == L"Shell_TrayWnd") return false;
    if (kind == L"CabinetWClass" || kind == L"ExploreWClass") {
        if (IsZoomed(front) && (GetWindowLongPtrW(front, GWL_STYLE) & WS_CAPTION) == WS_CAPTION) return false;   // only maximized
    } else if (ProgramName(ProgramPath(front)) == L"explorer") {
        return false;   // Alt+Tab, Task View and the taskbar's previews
    }
    return true;
}

// For the "Hide while these apps are focused" setting.
struct FrontApp {
    std::wstring path;    // empty when Windows won't say
    std::wstring title;
};
// "rainbowsix" of "Rainbow Six.exe".
std::wstring AppKey(std::wstring_view name) {
    std::wstring key = ToLowerCopy(std::wstring(name));
    std::erase(key, L' ');
    if (key.size() > 4 && key.ends_with(L".exe")) key.resize(key.size() - 4);
    return key;
}
// `apps` has names and whole paths, in lower case.
bool HidesFor(const std::vector<std::wstring>& apps, const FrontApp& front) {
    const std::wstring path = ToLowerCopy(front.path), name = AppKey(BaseNameFromPath(path)), title = AppKey(front.title);
    return std::ranges::any_of(apps, [&](const std::wstring& app) {
        const bool whole = app.contains(L'\\');
        if (!path.empty()) return whole ? app == path : AppKey(app) == name;
        // Only the title is left to go by.
        const std::wstring key = AppKey(app);
        return !whole && key.size() >= 4 && title.contains(key);
    });
}

bool IsForegroundAppHidden(HWND island) {
    static HWND last = nullptr;   // window thread only
    static DWORD lastProcess = 0;
    static std::wstring path;
    const auto settings = CurrentSettings();
    if (settings->hiddenApps.empty()) return false;
    const HWND front = AppInFront(island);
    const DWORD process = ProcessOf(front);
    if (front == island || !process || process == GetCurrentProcessId()) return false;
    if (std::exchange(last, front) != front || std::exchange(lastProcess, process) != process) path = ProgramPath(process);
    return HidesFor(settings->hiddenApps, {path, path.empty() ? WindowTitle(front) : std::wstring()});
}

bool ShouldSuppressForForeground(HWND island) {
    const bool hidden = IsForegroundAppHidden(island);
    g_store.view.foregroundAppHidden = hidden;
    return hidden || (CurrentSettings()->autoHideFullscreen && IsForegroundFullscreen(island));
}
