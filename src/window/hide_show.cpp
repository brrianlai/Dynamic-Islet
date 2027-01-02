// The island's global shortcuts: hide and show, and expand and collapse. Window thread only: a hot key belongs to its
// window's thread.

bool RegisterShortcut(int id, UINT modifiers, UINT key) {
	const bool registered = RegisterHotKey(g_hwnd, id, modifiers, key);
	if (!registered) Wh_Log(L"Failed to register shortcut %d (error %lu).", id, GetLastError());
	return registered;
}

// Again after each change of the settings, so the old ones are always let go of first.
void RebindShortcuts(const Settings& settings, auto release, auto bind, auto wake) {
	release(ID_HIDE_SHOW_HOTKEY);
	release(ID_OPEN_HOTKEY);
	g_hotkeyRegistered = settings.hideShowModifiers && bind(ID_HIDE_SHOW_HOTKEY, settings.hideShowModifiers, settings.hideShowVk);
	if (settings.openModifiers) bind(ID_OPEN_HOTKEY, settings.openModifiers, settings.openVk);
	// Without the shortcut, there would be no way back.
	if (!g_hotkeyRegistered && std::exchange(g_store.view.manuallyHidden, false)) wake();
}

void ApplyShortcuts() {
	if (const HWND hwnd = g_hwnd) {
		RebindShortcuts(*CurrentSettings(), [hwnd](int id) { UnregisterHotKey(hwnd, id); }, RegisterShortcut,
						[hwnd] { PostMessageW(hwnd, WM_APP_NEW_EVENT, 0, 0); });
	}
}

// Over an app the island makes way for, it brings the island in front, or lets it go again. A pin is
// set aside meanwhile: it counts again once another app is in front.
void HideOrShow() {
	IslandStore::View& view = g_store.view;
	RefreshForegroundSuppression(g_hwnd);
	const bool over = view.MakesWay();
	const bool hidden = over ? view.manuallyHidden || BehindFront(view.Facts()) :
						view.manuallyHidden || view.autoHiddenParked || !IsWindowVisible(g_hwnd);
	view.fullscreenOverrideVisible = over && hidden;
	view.pinSetAside = over && !hidden;
	view.manuallyHidden = !over && !hidden;
	if (hidden || over) view.autoHiddenParked = false;
	if (!hidden) {
		IslandKeys::Release();
		view.clickExpanded = false;
		view.openUntil = 0.0;
	}
	// The loop shows the window after settling its visibility and starting the reveal animation.
	PostMessageW(g_hwnd, WM_APP_NEW_EVENT, 0, 0);
}
