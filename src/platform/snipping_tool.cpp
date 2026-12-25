// Snipping Tool detection
//
// Screen-clip helpers the island yields to.
namespace ClipUi {

// True while the foreground window belongs to the Snipping Tool / screen clip UI.
bool ScreenClipUiActive() {
    const std::wstring name = ProgramName(ProgramPath(GetForegroundWindow()));
    return name == L"snippingtool" || name == L"screenclippinghost";
}

// Set from the foreground-change event (see ForegroundChanged), so the check costs
// nothing per frame. Until that hook exists, it falls back to polling every 100 ms.
std::atomic<bool> g_clipUiActive{false};
std::atomic<bool> g_foregroundHooked{false};

// While the Snipping Tool overlay is foreground, the island must not raise or
// show itself.
bool ClipUiActiveCached() {
    if (g_foregroundHooked.load(std::memory_order_relaxed)) return g_clipUiActive.load(std::memory_order_relaxed);
    static std::atomic<ULONGLONG> lastCheck{0};
    static std::atomic<bool> last{false};
    const ULONGLONG now = GetTickCount64();
    if (now - lastCheck.load() >= 100) {
        last.store(ScreenClipUiActive());
        lastCheck.store(now);
    }
    return last.load();
}

// @testing
std::atomic<HWND> g_pretendTool{nullptr};   // a window of the tests that counts as the Snipping Tool's
// @end testing
bool IsSnippingTool(HWND hwnd) {
    // @testing
    if (hwnd == g_pretendTool) return true;
    // @end testing
    return ProgramName(ProgramPath(hwnd)) == L"snippingtool";
}

// The bar with the Stop button, which stays at the top of the screen while the screen is recorded: a small window that is always
// in front. The frame around what is recorded is another one, but that lets clicks through. Nothing if none is over `place`.
HWND BarOver(const RECT& place, RECT& bar) {
    int most = 1000;   // windows that change places meanwhile could lead it round in circles
    for (HWND at = GetTopWindow(nullptr); at && most-- > 0; at = GetWindow(at, GW_HWNDNEXT)) {
        const LONG style = GetWindowLongW(at, GWL_EXSTYLE);
        if (!(style & WS_EX_TOPMOST)) break;
        RECT both;
        if ((style & WS_EX_TRANSPARENT) || !IsWindowVisible(at) || !GetWindowRect(at, &bar) || !IntersectRect(&both, &bar, &place)) continue;
        MONITORINFO screen = {.cbSize = sizeof(screen)};
        GetMonitorInfoW(MonitorFromWindow(at, MONITOR_DEFAULTTONEAREST), &screen);
        const bool small = 3 * (bar.bottom - bar.top) < screen.rcMonitor.bottom - screen.rcMonitor.top;   // not what is over it while a part is picked
        if (small && IsSnippingTool(at)) return at;
    }
    return nullptr;
}

}  // namespace ClipUi
