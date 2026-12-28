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
    static HWND lastExternal = nullptr;   // window thread, including keyboard handoffs
    const HWND front = FrontWindow();
    const auto usable = [](HWND window) { return window && IsWindow(window) && IsWindowVisible(window) && !IsIconic(window); };
    if ((front && island && (front == island || GetWindow(front, GW_OWNER) == island)) ||
        (!front && g_store.view.fullscreenOverrideVisible)) {
        const HWND before = IslandKeys::previous;
        if (before != island && usable(before)) return before;
        return usable(lastExternal) ? lastExternal : nullptr;
    }
    lastExternal = front;
    return front;
}

// Whether it covers the whole screen that the island is on.
bool IsWindowFullscreen(HWND front, HWND island) {
    if (!front || front == island || front == GetDesktopWindow() || front == GetShellWindow() || !IsWindowVisible(front) || IsIconic(front)) return false;
    RECT area = {};
    if (!GetClientRect(front, &area)) return false;
    MapWindowPoints(front, nullptr, reinterpret_cast<POINT*>(&area), 2);
    const HMONITOR monitor = MonitorFromWindow(front, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info = {.cbSize = sizeof(info)};
    if (monitor != GetAnchorMonitor() || !GetMonitorInfoW(monitor, &info)) return false;
    const RECT& screen = info.rcMonitor;
    // Chromium's browsers and apps make their full-screen window a pixel shorter while another window has the keyboard,
    // such as the island. One with a title bar has left full screen.
    const bool wasFullscreen = front == g_store.view.suppressionWindow && (GetWindowLongPtrW(front, GWL_STYLE) & WS_CAPTION) != WS_CAPTION;
    const LONG bottom = screen.bottom - (wasFullscreen ? 1 : 0);
    if (area.left > screen.left || area.top > screen.top || area.right < screen.right || area.bottom < bottom) return false;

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

bool IsAppHidden(HWND front, HWND island, const Settings& settings) {
    static HWND last = nullptr;   // window thread only
    static DWORD lastProcess = 0;
    static std::wstring path;
    if (settings.hiddenApps.empty()) return false;
    const DWORD process = ProcessOf(front);
    if (front == island || !process || process == GetCurrentProcessId()) return false;
    if (std::exchange(last, front) != front || std::exchange(lastProcess, process) != process) path = ProgramPath(process);
    return HidesFor(settings.hiddenApps, {path, path.empty() ? WindowTitle(front) : std::wstring()});
}

// A reveal lasts for the same suppressed window. The island borrowing the keyboard does not end it.
bool UpdateForegroundSuppression(IslandStore::View& view, HWND front, bool suppressed) {
    const bool changed = view.isFullscreen.load() != suppressed;
    if (!suppressed || view.suppressionWindow != front) view.fullscreenOverrideVisible = false;
    view.suppressionWindow = suppressed ? front : nullptr;
    view.isFullscreen = suppressed;
    return changed;
}

bool RefreshForegroundSuppression(HWND island) {
    const HWND front = AppInFront(island);
    auto& view = g_store.view;
    const auto settings = CurrentSettings();
    view.foregroundAppHidden = IsAppHidden(front, island, *settings);
    const bool changed = UpdateForegroundSuppression(view, front, view.foregroundAppHidden || (settings->autoHideFullscreen && IsWindowFullscreen(front, island)));
    if (changed) RequestFullRepaint();   // DWM re-plans the surface as full-screen suppression changes
    return changed;
}
