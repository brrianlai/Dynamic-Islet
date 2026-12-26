// Snipping Tool detection
namespace ClipUi {

bool ScreenClipUiActive() {
    const std::wstring name = ProgramName(ProgramPath(GetForegroundWindow()));
    return name == L"snippingtool" || name == L"screenclippinghost";
}

// Set from the foreground-change event (see ForegroundChanged), so the check costs nothing per frame. Until that hook
// exists, it polls every 100 ms.
std::atomic<bool> g_clipUiActive{false};
std::atomic<bool> g_foregroundHooked{false};

// While the Snipping Tool is in front, the island must not raise or show itself.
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

// The bar with the Stop button, at the top of the screen while it is recorded: a small window that is always in front.
// The frame around what is recorded lets clicks through, which tells them apart. Nothing if none is over `place`.
HWND BarOver(const RECT& place, RECT& bar) {
    int most = 1000;   // windows can change places meanwhile: don't loop forever
    for (HWND at = GetTopWindow(nullptr); at && most-- > 0; at = GetWindow(at, GW_HWNDNEXT)) {
        const LONG style = GetWindowLongW(at, GWL_EXSTYLE);
        if (!(style & WS_EX_TOPMOST)) break;
        RECT both;
        if ((style & WS_EX_TRANSPARENT) || !IsWindowVisible(at) || !GetWindowRect(at, &bar) || !IntersectRect(&both, &bar, &place)) continue;
        MONITORINFO screen = {.cbSize = sizeof(screen)};
        GetMonitorInfoW(MonitorFromWindow(at, MONITOR_DEFAULTTONEAREST), &screen);
        const bool small = 3 * (bar.bottom - bar.top) < screen.rcMonitor.bottom - screen.rcMonitor.top;   // not the overlay while a part is picked
        if (small && IsSnippingTool(at)) return at;
    }
    return nullptr;
}

}
