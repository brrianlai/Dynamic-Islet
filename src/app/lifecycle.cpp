std::optional<Alerts::NotificationSubscriptions> g_notificationSubscriptions;

bool StartThreads() {
    g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!g_stopEvent) return false;
    Tasks::Start();
    g_renderThread = CreateThread(nullptr, 0, RenderThreadProc, nullptr, 0, nullptr);
    if (!g_renderThread) return false;

    auto& notificationSubscriptions = g_notificationSubscriptions.emplace();
    // Audio capture and input get threads of their own: neither can wait its turn. While the pointer is on the open
    // island, every turn of the wheel on the PC passes through the input hook.
    g_audioThread = CreateThread(nullptr, 0, AudioThreadProc, nullptr, 0, nullptr);
    if (!g_audioThread) Wh_Log(L"No thread to capture the sound (%lu); the waveform stays still.", GetLastError());
    g_inputThread = CreateThread(nullptr, 0, InputThreadProc, nullptr, 0, nullptr);
    if (!g_inputThread) Wh_Log(L"No input thread (%lu); there are no Caps Lock or Num Lock alerts.", GetLastError());
    FollowOutput(false);
    Media::Start();
    Weather::Start();
    Tasks::Run(Lyrics::LyricsTask());
    Tasks::Run(Alerts::NotificationsTask(notificationSubscriptions.HasToastPublicationEvents()));
	Tasks::Run(Alerts::BluetoothWatch::Follow(Alerts::BluetoothWatch::Transport::Classic));
	Tasks::Run(Alerts::BluetoothWatch::Follow(Alerts::BluetoothWatch::Transport::LowEnergy));
    Tasks::Run(Alerts::UsbWatch::Follow());
    Tasks::Run(Alerts::AirplaneWatch::Follow());
    Tasks::Run(Devices::Brightness::Follow());
    return true;
}

void StopThreads() {
    g_notificationSubscriptions.reset();
    if (g_inputThreadId != 0) PostThreadMessageW(g_inputThreadId, WM_QUIT, 0, 0);
    if (g_stopEvent) SetEvent(g_stopEvent);
    Tools::StopToolSound();

    // Something may hang (a player, a driver). The process ends right after this, so what is still in use is left.
    if (!Tasks::Stop(3000, HttpRequest::CancelAll)) {
        Wh_Log(L"Background work still busy on shutdown, leaving cleanup to the tool process");
        return;
    }
    for (HANDLE* thread : {&g_renderThread, &g_audioThread, &g_inputThread}) {
        if (!*thread) continue;
        if (WaitForSingleObject(*thread, 3000) != WAIT_OBJECT_0) {
            Wh_Log(L"A thread is still busy on shutdown, leaving cleanup to the tool process");
            return;
        }
        CloseHandle(std::exchange(*thread, nullptr));
    }
    g_inputThreadId = 0;
    if (g_stopEvent) CloseHandle(std::exchange(g_stopEvent, nullptr));
}

}

BOOL WhTool_ModInit() {
    LoadSettings();

    if (!StartThreads()) {
        StopThreads();
        return FALSE;
    }

    Wh_Log(L"Dynamic Islet initialized.");
    return TRUE;
}

void WhTool_ModSettingsChanged() {
    LoadSettings();
}

void WhTool_ModUninit() {
    if (g_hwnd) {
        PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
    }
    StopThreads();
    Wh_Log(L"Dynamic Islet unloaded.");
    // Ends here, before Windows lets go of what is still held. By then, only this thread would be left, and letting go of a
    // media session can wait for good for an answer that needs one of the others.
    TerminateProcess(GetCurrentProcess(), 0);
}
