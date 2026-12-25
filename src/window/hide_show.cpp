// The shortcut that hides the island and brings it back. Window thread only: a hot key belongs to its window's thread.

// Again after each change of the settings, so the one before is always let go of first.
void ApplyHideShowHotkey() {
    if (!g_hwnd) return;
    if (std::exchange(g_hotkeyRegistered, false)) UnregisterHotKey(g_hwnd, ID_HIDE_SHOW_HOTKEY);
    if (const auto settings = CurrentSettings(); settings->hideShowModifiers != 0) {
        g_hotkeyRegistered = RegisterHotKey(g_hwnd, ID_HIDE_SHOW_HOTKEY, settings->hideShowModifiers, settings->hideShowVk);
        if (!g_hotkeyRegistered) Wh_Log(L"Failed to register hide/show hotkey (error %lu).", GetLastError());
    }
    // Without the shortcut there would be no way back.
    if (!g_hotkeyRegistered && std::exchange(g_store.view.manuallyHidden, false)) PostMessageW(g_hwnd, WM_APP_NEW_EVENT, 0, 0);
}

// Over a full-screen app it brings the island in front, or lets it go again.
void HideOrShow() {
    IslandStore::View& view = g_store.view;
    const bool hidden = view.isFullscreen ? !view.fullscreenOverrideVisible
                                          : view.manuallyHidden || view.autoHiddenParked || !IsWindowVisible(g_hwnd);
    view.fullscreenOverrideVisible = view.isFullscreen && hidden;
    view.manuallyHidden = !view.isFullscreen && !hidden;
    if (hidden || view.isFullscreen) view.autoHiddenParked = false;
    if (hidden) ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    PostMessageW(g_hwnd, WM_APP_NEW_EVENT, 0, 0);
}
