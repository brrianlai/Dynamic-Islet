HANDLE g_inputThread = nullptr;
std::atomic<DWORD> g_inputThreadId = 0;

// The input thread's own.
struct LockToggle {
    int vk;
    int last = -1;          // as last seen, -1 = not looked at
    bool down = false;      // held, so auto-repeat isn't a press
    bool pressed = false;   // a press waiting to be shown
};
LockToggle g_lockToggles[] = {{VK_CAPITAL}, {VK_NUMLOCK}};
ULONGLONG g_lockSettleAt = 0;     // when to look after a press or release, 0 = nothing to wait for

// Windows' own state, never a count of presses: a missed one would leave the pill wrong for good. This works on this
// thread though it gets no keyboard focus.
int ReadLockToggle(int vk) { return GetKeyState(vk) & 1; }
// `settled`: a press is shown even if the state is as before.
void PublishLockToggles(bool settled) {
    for (LockToggle& key : g_lockToggles) {
        const int state = ReadLockToggle(key.vk);
        const int previous = std::exchange(key.last, state);
        if (previous < 0 || (!(settled && key.pressed) && previous == state)) continue;
        key.pressed = false;   // this shows it: not again once it settles
        if (HWND hwnd = g_hwnd) PostMessageW(hwnd, WM_APP_LOCKKEY, key.vk, state);
    }
}
// Raw Input can tell of a press before Windows flips the state, so look a moment later. The release looks again, for
// fast presses.
void LookOnceLockSettles() { g_lockSettleAt = GetTickCount64() + 30; }
// Not during a game: those have their own uses for these keys.
bool LockKeysWanted() {
    const auto settings = CurrentSettings();
    return (settings->capsLock || settings->numLock) && !BehindFullScreen();
}

// Caps Lock and Num Lock, and Previous and Next so the new song slides the right way. They come through Raw Input, not a hook: it
// doesn't hold up typing, and a press can arrive late but is never lost.
void RawKey(USHORT key, bool released) {
    // Somebody types in the app in front, with the pointer still on the island: a space is theirs then. Which key it was isn't told.
    static constexpr USHORT kIslands[] = {VK_TAB, VK_SPACE, VK_PRIOR, VK_NEXT, VK_ESCAPE, VK_SHIFT, VK_LSHIFT, VK_RSHIFT, VK_CONTROL, VK_MENU, VK_LWIN, VK_RWIN};
    const bool media = key >= VK_VOLUME_MUTE && key <= VK_MEDIA_PLAY_PAUSE;
    if (!released && !media && g_store.keys.armed && !std::ranges::contains(kIslands, key)) PostMessageW(g_hwnd, WM_APP_OTHER_KEY, 0, 0);

    if (const auto lock = std::ranges::find(g_lockToggles, key, &LockToggle::vk); lock != std::end(g_lockToggles)) {
        const bool wasDown = std::exchange(lock->down, !released);
        if (!released && !wasDown) lock->pressed = true;   // held keys repeat: one press
        if (released || !wasDown) LookOnceLockSettles();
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

// A driver can send the wheel to the focused window even with the pointer over the island.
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
        // Not over a menu or another window, or while clicks go through.
        if (hwnd && WindowFromPoint(info->pt) == hwnd &&
            !(GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TRANSPARENT) &&
            PostMessageW(hwnd, static_cast<UINT>(msg), MAKEWPARAM(0, HIWORD(info->mouseData)),
                         MAKELPARAM(info->pt.x, info->pt.y))) return 1;
    }
    return CallNextHookEx(g_mouseHook, code, msg, param);
}

DWORD WINAPI InputThreadProc(void*) {
    SetThreadDescription(GetCurrentThread(), L"Island: input");
    g_inputThreadId = GetCurrentThreadId();   // before it first looks at what is wanted, so no change after that is missed
    // The window may never come.
    while (!g_hwnd && WaitForSingleObject(g_stopEvent, 10) == WAIT_TIMEOUT) {
    }

    for (LockToggle& key : g_lockToggles) key.last = ReadLockToggle(key.vk);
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
        const bool locksWanted = LockKeysWanted();
        const bool skipsWanted = Media::HasPlayer(*CurrentState(), *CurrentSettings());   // no player, nothing to slide
        const bool keysWanted = locksWanted || skipsWanted || g_store.keys.armed;   // armed: any other key ends it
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

        // The hook is delivered through this thread's message queue, so this has to keep pumping while it is up.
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

        // A press is shown once Windows has had a moment to flip the state. Without a press or release to look after,
        // this sleeps.
        DWORD waitMs = INFINITE;
        if (locksWanted) {
            const ULONGLONG nowMs = GetTickCount64();
            const bool settled = g_lockSettleAt != 0 && nowMs >= g_lockSettleAt;
            if (settled) g_lockSettleAt = 0;
            PublishLockToggles(settled);
            if (g_lockSettleAt != 0) waitMs = static_cast<DWORD>(g_lockSettleAt - nowMs);
        } else {
            for (LockToggle& key : g_lockToggles) key.last = -1, key.pressed = false;
            g_lockSettleAt = 0;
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
