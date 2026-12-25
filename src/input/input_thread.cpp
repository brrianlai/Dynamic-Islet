HANDLE g_inputThread = nullptr;
std::atomic<DWORD> g_inputThreadId = 0;

// The input thread's own.
int g_lastLockToggles = -1;       // the state that was posted last
bool g_capsKeyDown = false;       // held, so auto-repeat isn't a press
bool g_capsPressed = false;       // a press waiting to be shown
ULONGLONG g_capsSettleAt = 0;     // when to look after a press or release, 0 = nothing to wait for

// Windows' own state, never a count of presses: one that is missed would leave the pill wrong for good. This works on this
// thread though it gets no keyboard focus.
int ReadLockToggles() { return GetKeyState(VK_CAPITAL) & 1; }
void PublishLockToggles(bool force) {
    const int state = ReadLockToggles();
    const int previous = std::exchange(g_lastLockToggles, state);
    if (previous < 0 || (!force && previous == state)) return;
    g_capsPressed = false;   // this shows it: not again once it settles
    if (HWND hwnd = g_hwnd) PostMessageW(hwnd, WM_APP_CAPSLOCK, VK_CAPITAL, state);
}
// Raw Input can tell of a press before Windows flips the state, so look once it has had a moment. The release
// looks again: the last one of many fast presses leaves the pill right.
void LookOnceCapsSettles() { g_capsSettleAt = GetTickCount64() + 30; }
// Not during a game: those have uses of their own for the key.
bool CapsLockWanted() { return CurrentSettings()->capsLock && !BehindFullScreen(); }

// Caps Lock, and Previous and Next so the new song slides the right way. They come through Raw Input, not a hook: it
// holds up nobody's typing, and is queued like any message, so a press can arrive late but is never lost.
void RawKey(USHORT key, bool released) {
    // Somebody types in the app in front, with the pointer still on the island: a space is theirs then. Which key it was isn't told.
    static constexpr USHORT kIslands[] = {VK_TAB, VK_SPACE, VK_PRIOR, VK_NEXT, VK_ESCAPE, VK_SHIFT, VK_LSHIFT, VK_RSHIFT, VK_CONTROL, VK_MENU, VK_LWIN, VK_RWIN};
    const bool media = key >= VK_VOLUME_MUTE && key <= VK_MEDIA_PLAY_PAUSE;
    if (!released && !media && g_store.keys.armed && !std::ranges::contains(kIslands, key)) PostMessageW(g_hwnd, WM_APP_OTHER_KEY, 0, 0);

    if (key == VK_CAPITAL) {
        const bool wasDown = std::exchange(g_capsKeyDown, !released);
        if (!released && !wasDown) g_capsPressed = true;   // held keys repeat: one press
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
    g_inputThreadId = GetCurrentThreadId();   // before it first looks at what is wanted, so no change after that is missed
    // The window may never come.
    while (!g_hwnd && WaitForSingleObject(g_stopEvent, 10) == WAIT_TIMEOUT) {
    }

    g_lastLockToggles = ReadLockToggles();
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
        const bool keysWanted = capsWanted || CurrentSettings()->media || g_store.keys.armed;   // armed: any other key ends it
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
            const bool settled = g_capsSettleAt != 0 && nowMs >= g_capsSettleAt;
            if (settled) g_capsSettleAt = 0;
            PublishLockToggles(settled && g_capsPressed);
            if (g_capsSettleAt != 0) waitMs = static_cast<DWORD>(g_capsSettleAt - nowMs);
        } else {
            g_lastLockToggles = -1;
            g_capsPressed = false;
            g_capsSettleAt = 0;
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
