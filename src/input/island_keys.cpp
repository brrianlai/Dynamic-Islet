// The island only takes the keyboard while one of its text fields is typed in, or Tab goes through its buttons. Its
// window then becomes the active one, and hands the keyboard back afterward.
namespace IslandKeys {
Drawn<bool> active{false};
HWND previous = nullptr;
// @testing
bool pretend = false;   // on the tests' desktop nobody gets the keyboard
// @end testing

// Only works right after a click on the island: Windows lets the app that was just clicked come to the front.
void Take() {
    HWND hwnd = g_hwnd;
    if (active || !hwnd) return;
    HWND front = GetForegroundWindow();
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);
    active = GetForegroundWindow() == hwnd;
    // @testing
    if (pretend) active = true;
    // @end testing
    if (active) previous = front;
    else Wh_Log(L"Windows kept the keyboard with another window");
}
// A menu only borrows the keyboard. Any other window ends the shortcut opening.
void Lost(bool toMenu = false) {
    active = false;
    previous = nullptr;
    g_store.keys.browsing = false;
    if (!toMenu) g_store.view.shortcutExpanded = false;
}
// Back to typing after the island's menu, which had the keyboard for a moment.
void Resume(HWND before) {
    SetForegroundWindow(g_hwnd);
    SetFocus(g_hwnd);
    active = GetForegroundWindow() == g_hwnd;
    previous = active ? before : nullptr;
}
void Release() {
    g_store.view.shortcutExpanded = false;
    g_store.keys.browsing = false;
    if (!active) return;
    active = false;
    HWND back = std::exchange(previous, nullptr);
    if (back && IsWindow(back) && GetForegroundWindow() == g_hwnd) SetForegroundWindow(back);
}

bool TakeForShortcut() {
    Take();
    const bool acquired = active;
    g_store.keys.browsing = acquired;
    g_store.view.shortcutExpanded = acquired;
    return acquired;
}
}
