// Watching the window in front
//
// Windows tells when another window comes to the front, and when that one moves or changes size, as when it goes full
// screen (F11 in a browser). Both arrive on the window thread, with its messages.
HWINEVENTHOOK g_foregroundHook = nullptr;

// A window that may move, change size, or go away. Only the thread it belongs to is watched, so the rest of the PC costs
// nothing.
struct WindowWatch {
    HWND window = nullptr;
    wil::unique_hwineventhook hook;
    // Any of the events in between counts. nullptr: none.
    void Watch(HWND hwnd, DWORD firstEvent) {
        hook.reset();
        window = hwnd;
        DWORD process = 0;
        const DWORD thread = hwnd ? GetWindowThreadProcessId(hwnd, &process) : 0;
        if (thread) hook.reset(SetWinEventHook(firstEvent, EVENT_OBJECT_LOCATIONCHANGE, nullptr, Changed, process, thread, WINEVENT_OUTOFCONTEXT));
    }
    static void CALLBACK Changed(HWINEVENTHOOK, DWORD, HWND hwnd, LONG object, LONG child, DWORD, DWORD);
} g_frontWindow, g_bar;
void CALLBACK WindowWatch::Changed(HWINEVENTHOOK, DWORD, HWND hwnd, LONG object, LONG child, DWORD, DWORD) {
    if (hwnd && (hwnd == g_frontWindow.window || hwnd == g_bar.window) && object == OBJID_WINDOW && child == CHILDID_SELF) LookAgain(kFrontWindow);
}
void WatchFrontWindow(HWND hwnd) { g_frontWindow.Watch(hwnd, EVENT_OBJECT_LOCATIONCHANGE); }
// The Snipping Tool's bar, while it is where the island belongs: it can be dragged away, and goes when the recording ends.
void WatchBar(HWND bar) {
    if (bar != g_bar.window) g_bar.Watch(bar, EVENT_OBJECT_DESTROY);
}
void CALLBACK ForegroundChanged(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
    ClipUi::g_clipUiActive.store(ClipUi::ScreenClipUiActive(), std::memory_order_relaxed);
    WatchFrontWindow(GetForegroundWindow());
    LookAgain(kFrontWindow);
}
void WatchForeground() {
    g_foregroundHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, ForegroundChanged, 0, 0, WINEVENT_OUTOFCONTEXT);
    if (!g_foregroundHook) return;
    ForegroundChanged(nullptr, 0, nullptr, 0, 0, 0, 0);
    ClipUi::g_foregroundHooked.store(true, std::memory_order_relaxed);
}
void UnwatchForeground() {
    ClipUi::g_foregroundHooked.store(false, std::memory_order_relaxed);
    WatchFrontWindow(nullptr);
    WatchBar(nullptr);
    if (g_foregroundHook) UnhookWinEvent(std::exchange(g_foregroundHook, nullptr));
}
