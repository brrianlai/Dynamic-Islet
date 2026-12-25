// Watching the window in front
//
// Windows tells when another window comes to the front, and when that one moves or changes size, as it does when it goes
// full screen (F11 in a browser). Both arrive on the window thread, with its messages.
HWINEVENTHOOK g_foregroundHook = nullptr, g_frontWindowHook = nullptr;
HWND g_frontWindow = nullptr;

void CALLBACK FrontWindowMoved(HWINEVENTHOOK, DWORD, HWND hwnd, LONG object, LONG child, DWORD, DWORD) {
    if (hwnd == g_frontWindow && object == OBJID_WINDOW && child == CHILDID_SELF) LookAgain(kFrontWindow);
}
// Only the thread that window belongs to is watched, so the rest of the PC costs nothing. nullptr: none.
void WatchFrontWindow(HWND hwnd) {
    if (g_frontWindowHook) UnhookWinEvent(std::exchange(g_frontWindowHook, nullptr));
    g_frontWindow = hwnd;
    DWORD process = 0;
    const DWORD thread = hwnd ? GetWindowThreadProcessId(hwnd, &process) : 0;
    if (!thread) return;
    g_frontWindowHook = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, nullptr, FrontWindowMoved,
                                        process, thread, WINEVENT_OUTOFCONTEXT);
}
// The Snipping Tool's bar, while it is where the island belongs: it can be dragged away, and goes when the recording ends.
HWINEVENTHOOK g_barHook = nullptr;
HWND g_bar = nullptr;
void CALLBACK BarChanged(HWINEVENTHOOK, DWORD, HWND hwnd, LONG object, LONG child, DWORD, DWORD) {
    if (hwnd == g_bar && object == OBJID_WINDOW && child == CHILDID_SELF) LookAgain(kFrontWindow);
}
void WatchBar(HWND bar) {
    if (bar == g_bar) return;
    if (g_barHook) UnhookWinEvent(std::exchange(g_barHook, nullptr));
    g_bar = bar;
    DWORD process = 0;
    const DWORD thread = bar ? GetWindowThreadProcessId(bar, &process) : 0;
    if (thread) g_barHook = SetWinEventHook(EVENT_OBJECT_DESTROY, EVENT_OBJECT_LOCATIONCHANGE, nullptr, BarChanged, process, thread, WINEVENT_OUTOFCONTEXT);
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
