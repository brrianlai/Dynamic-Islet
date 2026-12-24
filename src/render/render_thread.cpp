// The thread that owns the window and draws on it.
DWORD WINAPI RenderThreadProc(void*) {
    SetThreadDescription(GetCurrentThread(), L"Island: draw");
    HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = OverlayWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kWindowClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE |
            WS_EX_TRANSPARENT,
        kWindowClass, L"Dynamic Islet", WS_POPUP, 0, 0, 520, 140,
        nullptr, nullptr, wc.hInstance, nullptr);

    if (!hwnd) {
        Wh_Log(L"Failed to create the island window.");
        if (SUCCEEDED(hrCo)) {
            CoUninitialize();
        }
        return 0;
    }

    g_hwnd = hwnd;
    // Composition content on a layered window: the window's opacity is the
    // island's, and WS_EX_TRANSPARENT (toggled per frame) lets clicks through.
    SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA);
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);

    g_store.view.pinnedExpanded.store(Wh_GetIntValue(L"PinnedExpanded", 0) != 0);
    LoadLastTab(*CurrentSettings());
    ApplyHideShowHotkey();
    ReadReduceMotion();

    g_store.view.manuallyHidden = false;  // A previous session may have had no working unhide hotkey.

    // Windows 11 treats this process (no ordinary window) as background work: it may
    // run it on efficiency cores at low clocks (EcoQoS) and ignore its timer-resolution
    // requests, which stretches every short sleep to ~15.6 ms. Either one turns a
    // 165 Hz animation into a ~60 Hz one, and whether it kicks in depends on what else
    // is running. The process is the island's own, so opt it out of both.
    {
        PROCESS_POWER_THROTTLING_STATE throttling = {};
        throttling.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
        throttling.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED |
                                 PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
        throttling.StateMask = 0;  // never throttle, always honour timer resolution
        SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &throttling, sizeof(throttling));
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    }

    IslandLoop island(hwnd);
    if (island.Start()) {
        island.Run();
        island.Stop();
    }
    Compose::stage.Detach();
    Compose::Stop();
    DestroyWindow(hwnd);
    g_hwnd = nullptr;
    UnregisterClassW(kWindowClass, wc.hInstance);

    if (SUCCEEDED(hrCo)) {
        CoUninitialize();
    }

    return 0;
}

