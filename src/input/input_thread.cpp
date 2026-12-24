constexpr UINT WM_APP_CAPSLOCK = WM_APP + 0x444, WM_APP_OTHER_KEY = WM_APP + 0x445;
HANDLE g_inputThread = nullptr;
DWORD g_inputThreadId = 0;

// Caps Lock is only ever posted to the window (WM_APP_CAPSLOCK), which checks the
// setting and records the pill on its own thread. Nothing here takes a lock.
static int ReadLockToggles() {
    return GetKeyState(VK_CAPITAL) & 1;
}
// The pill always shows Windows' own Caps Lock state, read here, never a count of
// presses: a count drifts as soon as one press is missed or lands out of order,
// which left the pill saying "off" with Caps Lock on after fast presses. A press
// only says when to look. GetKeyState on this thread follows the real toggle
// within milliseconds, even though the thread gets no keyboard focus.
static int lastLockToggles = -1;     // input thread only: last state posted
static bool capsKeyDown = false;     // input thread only: held, so auto-repeat isn't a press
static bool capsPressed = false;     // input thread only: a press waiting to be shown
static ULONGLONG capsSettleAt = 0;   // when to look after a press or release, 0 = nothing to wait for
static void PublishLockToggles(bool force) {
    const int state = ReadLockToggles();
    const int previous = std::exchange(lastLockToggles, state);
    if (previous < 0 || (!force && previous == state)) return;
    capsPressed = false;   // this shows it: not again once it settles
    if (HWND hwnd = g_hwnd) PostMessageW(hwnd, WM_APP_CAPSLOCK, VK_CAPITAL, state);
}
// Raw Input can tell of a press before Windows flips the state, so look once it has had a moment. The release
// looks again: the last one of many fast presses leaves the pill right.
static void LookOnceCapsSettles() { capsSettleAt = GetTickCount64() + 30; }
// Not during a game: those have uses of their own for the key.
static bool CapsLockWanted() { return CurrentSettings()->capsLock && !BehindFullScreen(); }

// Caps Lock, and Previous and Next so the new song slides the right way. They come through Raw Input, not a hook: it
// holds up nobody's typing, and is queued like any message, so a press can arrive late but is never lost.
void RawKey(USHORT key, bool released) {
    // Somebody types in the app in front, with the pointer still on the island: a space is theirs then. Which key it was isn't told.
    static constexpr USHORT kIslands[] = {VK_TAB, VK_SPACE, VK_PRIOR, VK_NEXT, VK_ESCAPE, VK_SHIFT, VK_LSHIFT, VK_RSHIFT, VK_CONTROL, VK_MENU, VK_LWIN, VK_RWIN};
    const bool media = key >= VK_VOLUME_MUTE && key <= VK_MEDIA_PLAY_PAUSE;
    if (!released && !media && g_store.keys.armed && !std::ranges::contains(kIslands, key)) PostMessageW(g_hwnd, WM_APP_OTHER_KEY, 0, 0);

    if (key == VK_CAPITAL) {
        const bool wasDown = std::exchange(capsKeyDown, !released);
        if (!released && !wasDown) capsPressed = true;   // held keys repeat: one press
        if (released || !wasDown) LookOnceCapsSettles();
    } else if (!released && (key == VK_MEDIA_NEXT_TRACK || key == VK_MEDIA_PREV_TRACK)) {
        PostEvent(Media::KeySkipped{key == VK_MEDIA_NEXT_TRACK});
    }
}
LRESULT CALLBACK RawKeysWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_INPUT) {
        RAWINPUT raw = {};
        UINT size = sizeof(raw);
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) != UINT(-1) &&
            raw.header.dwType == RIM_TYPEKEYBOARD) {
            RawKey(raw.data.keyboard.VKey, (raw.data.keyboard.Flags & RI_KEY_BREAK) != 0);
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// Wakes the input thread so it looks again at which input it needs.
void NotifyInputThreadSettingChanged() {
    if (g_inputThreadId != 0) {
        PostThreadMessageW(g_inputThreadId, WM_NULL, 0, 0);
    }
}


// A driver can route the wheel to the focused window even over a no-activate dashboard.
HHOOK g_mouseHook = nullptr;

void RouteDashboardWheel(bool active) {
    if (g_store.tabs.routeWheel.exchange(active) != active && g_inputThreadId) {
        PostThreadMessageW(g_inputThreadId, WM_NULL, 0, 0);
    }
}

LRESULT CALLBACK LowLevelMouseProc(int code, WPARAM msg, LPARAM param) {
    if (code == HC_ACTION && (msg == WM_MOUSEWHEEL || msg == WM_MOUSEHWHEEL) && g_store.tabs.routeWheel.load()) {
        const auto* info = reinterpret_cast<const MSLLHOOKSTRUCT*>(param);
        HWND hwnd = g_hwnd;
        // Respect foreground menus, other windows, and the click-through stage.
        if (hwnd && WindowFromPoint(info->pt) == hwnd &&
            !(GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TRANSPARENT) &&
            PostMessageW(hwnd, static_cast<UINT>(msg), MAKEWPARAM(0, HIWORD(info->mouseData)),
                         MAKELPARAM(info->pt.x, info->pt.y))) return 1;
    }
    return CallNextHookEx(g_mouseHook, code, msg, param);
}

DWORD WINAPI InputThreadProc(void*) {
    SetThreadDescription(GetCurrentThread(), L"Island: input");
    // Bounded by the stop event rather than an open-ended Sleep loop, so an early
    // unload cannot leave this spinning while waiting for a window that is never
    // going to appear.
    while (!g_hwnd && WaitForSingleObject(g_stopEvent, 10) == WAIT_TIMEOUT) {
    }

    lastLockToggles = ReadLockToggles();
    WNDCLASSEXW rawClass = {sizeof(rawClass)};
    rawClass.lpfnWndProc = RawKeysWndProc;
    rawClass.hInstance = GetModuleHandleW(nullptr);
    rawClass.lpszClassName = L"DynamicIslet.RawKeys";
    RegisterClassExW(&rawClass);
    HWND rawWnd = CreateWindowExW(0, rawClass.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                  rawClass.hInstance, nullptr);
    bool rawRegistered = false;
    bool quit = false;
    while (!quit && WaitForSingleObject(g_stopEvent, 0) == WAIT_TIMEOUT) {
        const bool capsWanted = CapsLockWanted();
        const bool keysWanted = capsWanted || CurrentSettings()->media;
        if (rawWnd && keysWanted != rawRegistered) {
            RAWINPUTDEVICE dev = {0x01, 0x06, keysWanted ? DWORD(RIDEV_INPUTSINK) : DWORD(RIDEV_REMOVE),
                                  keysWanted ? rawWnd : nullptr};   // generic desktop / keyboard
            if (RegisterRawInputDevices(&dev, 1, sizeof(dev))) rawRegistered = keysWanted;
            else if (keysWanted) Wh_Log(L"Raw keyboard input unavailable (%lu)", GetLastError());
        }
        const bool wheelWanted = g_store.tabs.routeWheel.load();
        if (wheelWanted && !g_mouseHook) {
            g_mouseHook = SetWindowsHookExW(WH_MOUSE_LL, LowLevelMouseProc, nullptr, 0);
            if (!g_mouseHook) {
                static bool logged = false;
                if (!logged) Wh_Log(L"Dashboard wheel hook unavailable (%lu)", GetLastError());
                logged = true;
            }
        } else if (!wheelWanted && g_mouseHook) {
            UnhookWindowsHookEx(g_mouseHook);
            g_mouseHook = nullptr;
        }

        // A low-level hook is delivered through the installing thread's message
        // queue, so this has to keep pumping while the hook is up.
        MSG msg;
        bool woken = false;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                quit = true;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            woken = true;
        }
        if (quit) {
            break;
        }
        if (woken) continue;   // the message may have been about what is wanted: look again before sleeping

        // A press is shown once Windows has had a moment to flip the state, even if it
        // didn't flip. Any other change is shown when a key next wakes this thread.
        // Nothing here repeats: without a press or release to look after, it sleeps.
        DWORD waitMs = INFINITE;
        if (capsWanted) {
            const ULONGLONG nowMs = GetTickCount64();
            const bool settled = capsSettleAt != 0 && nowMs >= capsSettleAt;
            if (settled) capsSettleAt = 0;
            PublishLockToggles(settled && capsPressed);
            if (capsSettleAt != 0) waitMs = static_cast<DWORD>(capsSettleAt - nowMs);
        } else {
            lastLockToggles = -1;
            capsPressed = false;
            capsSettleAt = 0;
        }
        MsgWaitForMultipleObjects(1, &g_stopEvent, FALSE, waitMs, QS_ALLINPUT);
    }

    if (rawRegistered) {
        RAWINPUTDEVICE dev = {0x01, 0x06, RIDEV_REMOVE, nullptr};
        RegisterRawInputDevices(&dev, 1, sizeof(dev));
    }
    if (rawWnd) DestroyWindow(rawWnd);
    UnregisterClassW(rawClass.lpszClassName, rawClass.hInstance);

    if (g_mouseHook) {
        UnhookWindowsHookEx(g_mouseHook);
        g_mouseHook = nullptr;
    }
    return 0;
}
