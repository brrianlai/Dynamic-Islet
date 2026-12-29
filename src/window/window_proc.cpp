// Which message goes where.

// For plugging in, unplugging, each percent of charge, the energy saver, and the display (0 off, 1 on, 2 dimmed; over
// Remote Desktop it is about the screen there).
void AskForPowerNews(HWND hwnd) {
    for (const GUID* what : {&GUID_ACDC_POWER_SOURCE, &GUID_BATTERY_PERCENTAGE_REMAINING, &Alerts::kBatterySaverStatus, &Alerts::kEnergySaverStatus, &GUID_SESSION_DISPLAY_STATUS}) {
        RegisterPowerSettingNotification(hwnd, what, DEVICE_NOTIFY_WINDOW_HANDLE);
    }
}
void PowerChanged(WPARAM what, LPARAM details) {
    if (what == PBT_POWERSETTINGCHANGE || what == PBT_APMPOWERSTATUSCHANGE) {
        if (what == PBT_POWERSETTINGCHANGE && details) {
            const auto& news = *reinterpret_cast<const POWERBROADCAST_SETTING*>(details);
            if (IsEqualGUID(news.PowerSetting, GUID_SESSION_DISPLAY_STATUS)) {
                g_store.view.screenOff = news.DataLength > 0 && news.Data[0] == 0;
                return RequestFrame();
            }
            Alerts::BatteryWatch::Told(news);
        }
        LookAgain(kPower);
    } else if (what == PBT_APMRESUMEAUTOMATIC) {   // always sent; PBT_APMRESUMESUSPEND comes as well when somebody is there
        Weather::Woke();
        Alerts::UsbWatch::Woke();
        LookAgain(kEverything);
        RequestFrame();
    }
}

// The window is a big transparent stage. Only the pill can be clicked, the rest is for the windows below.
bool OnThePill(HWND hwnd, LPARAM screen) {
    POINT at = {GET_X_LPARAM(screen), GET_Y_LPARAM(screen)};
    ScreenToClient(hwnd, &at);
    const PillClientRect& pill = g_pillClientRect;
    return pill.valid && at.x >= pill.left && at.x <= pill.right && at.y >= pill.top && at.y <= pill.bottom;
}

bool SetIslandCursor(HWND hwnd, const Settings& settings) {
    POINT at;
    GetCursorPos(&at);
    ScreenToClient(hwnd, &at);
    const wchar_t* cursor = CursorOver(at.x, at.y, settings);
    if (cursor) SetCursor(LoadCursorW(nullptr, cursor));
    return cursor != nullptr;
}

// True when the key was the island's: it only has the keyboard while something is typed on it, or Tab goes through its buttons.
bool KeyPressed(UINT msg, WPARAM key, bool again, const Settings& settings) {
    if (msg == WM_SYSKEYDOWN) {
        if (key != VK_F4) return false;
        if (IslandKeys::active && !g_onIsland.Covered() && Tools::OnToolForm()) Tools::CloseForm();   // Alt+F4 closes the form, never the island's window
        return true;
    }
    if (!IslandKeys::active) return false;
    // Under an alert, the form isn't seen: what is typed still goes there, and nothing is saved, closed, or moved.
    if (g_onIsland.Covered() && msg != WM_CHAR && key != VK_BACK) return true;
    if (msg != WM_CHAR) g_store.keys.held = again;
    const bool ctrl = GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0, shift = GetKeyState(VK_SHIFT) < 0;   // Ctrl with Alt is AltGr, which types characters
    if (g_store.keys.browsing && !Tools::FormInSight(settings)) {
        if (msg != WM_CHAR) BrowseKey(key, ctrl, shift, again, settings);
        return true;
    }
    if (msg == WM_CHAR) Tools::FormChar(static_cast<wchar_t>(key));
    else Tools::FormKeyDown(key, ctrl, shift);
    return true;
}

LRESULT CALLBACK OverlayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    const auto current = CurrentSettings();
    const Settings& settings = *current;
    const int x = GET_X_LPARAM(lParam), y = GET_Y_LPARAM(lParam);   // for the messages of the mouse
    switch (msg) {
        case WM_CREATE: AskForPowerNews(hwnd); WatchForeground(); return 0;
        case WM_DESTROY: UnwatchForeground(); return 0;

        case WM_LBUTTONDOWN: g_pointerInput.Down(hwnd, x, y); return 0;
        case WM_MOUSEMOVE: g_pointerInput.Move(hwnd, x, y); return 0;
        case WM_MOUSELEAVE: g_pointerInput.Leave(); return 0;
        case WM_LBUTTONUP: RequestFrame(); g_pointerInput.Up(x, y, settings); return 0;
        case WM_CAPTURECHANGED: g_pointerInput.Lost(); return 0;
        case WM_RBUTTONDOWN: g_menu.Close(); return 0;
        case WM_RBUTTONUP: OpenMenuAt(hwnd, x, y, settings); return 0;
        case WM_XBUTTONUP:
            if (GET_XBUTTON_WPARAM(wParam) == XBUTTON1) LeavePage(settings);
            return TRUE;
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL: {
            RequestFrame();
            POINT at = {x, y};   // of the screen, unlike the others
            ScreenToClient(hwnd, &at);
            TurnWheel(at.x, at.y, GET_WHEEL_DELTA_WPARAM(wParam), msg == WM_MOUSEHWHEEL, settings);
            return 0;
        }
        case WM_NCHITTEST: return OnThePill(hwnd, lParam) ? HTCLIENT : HTTRANSPARENT;
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT && SetIslandCursor(hwnd, settings)) return TRUE;
            break;

        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
        case WM_CHAR:
            RequestFrame();
            if (KeyPressed(msg, wParam, (lParam & (1 << 30)) != 0, settings)) return 0;
            break;
        case WM_KILLFOCUS: IslandKeys::Lost(g_menu.OwnsFocus(reinterpret_cast<HWND>(wParam))); return 0;
		case WM_HOTKEY:
			RequestFrame();
			switch (static_cast<Shortcut>(wParam)) {
				case Shortcut::Escape: LeavePage(settings); break;
				case Shortcut::HideShow: HideOrShow(); break;
				case Shortcut::Expand: OpenOrCloseWithKeys(); break;
				case Shortcut::Tab: StartBrowsing(1); break;
				case Shortcut::BackTab: StartBrowsing(-1); break;
				case Shortcut::PageUp: StepIdleTab(-1); break;
				case Shortcut::PageDown: StepIdleTab(1); break;
				case Shortcut::PlayPause: PlayPauseWithKeys(settings); break;
				default: break;
			}
			return 0;
        case WM_APP_APPLY_HOTKEY: ApplyShortcuts(); return 0;

        case WM_APP_OTHER_KEY:
			if (!IslandKeys::active) {
				g_store.keys.ready = false;
				RequestFrame();
			}
            return 0;
        case WM_APP_STATE_EVENTS: ApplyEvents(); return 0;
		case WM_APP_LOCKKEY:
			if (wParam != VK_NUMLOCK && wParam != VK_CAPITAL) return 0;
            if (wParam == VK_NUMLOCK ? settings.numLock : settings.capsLock) {
                PostEvent(Alerts::LockKeyPressed{(lParam & 1) != 0, wParam == VK_NUMLOCK ? Alerts::LockKey::Num : Alerts::LockKey::Caps});
            }
            return 0;

        case WM_POWERBROADCAST: PowerChanged(wParam, lParam); return TRUE;
        case WM_DPICHANGED:
        case WM_DISPLAYCHANGE:
            LookAgain(kMonitors);
            RequestFullRepaint();
            PostMessageW(hwnd, WM_APP_NEW_EVENT, 0, 0);
            return 0;
        case WM_SETTINGCHANGE:   // the taskbar moved, say
            ReadReduceMotion();
            RequestFrame();   // it may have been the clock
            LookAgain(kMonitors);
            break;
        case WM_TIMECHANGE: RequestFrame(); break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
