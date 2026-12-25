// Runs the island's own loop on a desktop nobody sees and counts the frames it draws (see build/build.py --test).
int g_failures = 0, g_last = 0;
#define CHECK(cond) \
    do { if (!(cond)) { ++g_failures; std::printf("  FAILED %s:%d  %s (%d frames)\n", __func__, __LINE__, #cond, g_last); } } while (0)
// The timer, stopwatch and reminders are in the state the clicks change.
Tools::State& ToolsNow() { return StateStore::app.tools.Edit(); }

HDESK g_desk = nullptr;
HANDLE g_loop = nullptr;   // the island's thread
// Its own, so that the parts which run at the same time don't cover each other.
std::wstring DesktopName() { return std::format(L"IslandLoop-{}", GetCurrentProcessId()); }
int Frames(double seconds) {
    const auto count = [] { return std::atomic_ref(g_frame.number).load(); };
    const uint64_t before = count();
    Sleep(static_cast<DWORD>(seconds * 1000));
    return g_last = static_cast<int>(count() - before);
}
// Waits until nothing moves any more: no frame for half a second.
bool Settles() {
    for (int i = 0; i < 30; ++i) if (Frames(0.5) == 0) return true;
    return false;
}
bool Within(double seconds, auto&& ask) {
    for (const double until = NowSeconds() + seconds; NowSeconds() < until; Sleep(20)) if (ask()) return true;
    return ask();
}
void Change(auto&& change) {
    {
        std::lock_guard lock(g_settingsMutex);
        auto next = std::make_shared<Settings>(*g_publishedSettings);
        change(*next);
        g_publishedSettings = std::move(next);
    }
    RequestFrame();
}
// The window does it, between two frames.
void OnWindow(const std::function<void()>& what) { SendMessageTimeoutW(g_hwnd, WM_APP + 99, 0, reinterpret_cast<LPARAM>(&what), SMTO_NORMAL, 3000, nullptr); }
void Pin(bool open) { OnWindow([=] { g_store.view.pinnedExpanded = open; }); }
LRESULT CALLBACK TestWndProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
    if (msg != WM_APP + 99) return OverlayWndProc(hwnd, msg, w, l);
    (*reinterpret_cast<const std::function<void()>*>(l))();
    RequestFrame();
    return 0;
}

void AStillIslandDrawsNothing() {
    CHECK(IsWindowVisible(g_hwnd));
    CHECK(Frames(1.5) <= 1);   // the minute may change
    Pin(true);
    CHECK(Frames(0.5) > 10);   // it opens
    Sleep(4000);               // and the page dots go
    CHECK(Settles() && Frames(1.0) <= 1);
    Pin(false);
    CHECK(Settles());
}
void APausedPlayerDrawsNothing() {
    Pin(true);
    Media::Polled poll;
    poll.media.available = true;
    poll.media.title = L"A Song", poll.media.artist = L"Someone", poll.media.endTicks = 2000000000;
    poll.tick = GetTickCount64();
    PostEvent(std::move(poll));
    OnWindow([] { GoToTab(Tab::Media); });
    CHECK(Frames(0.5) > 10);
    Sleep(4000);               // and the page dots go
    CHECK(Settles() && Frames(1.0) <= 1);
    // It only stood still: the play button answers with a movement.
    OnWindow([] { g_store.pointer.pressed = Spot{HitKind::Transport, 1}; });
    CHECK(Frames(0.4) > 4);
    OnWindow([] { g_store.pointer.pressed = Spot{}; });
    Pin(false);
    CHECK(Settles());
}
void PlaySong(const wchar_t* title, bool playing) {
    Media::Polled poll;
    poll.media.available = true, poll.media.playing.reported = playing;
    poll.media.title = title, poll.media.artist = L"Someone", poll.media.endTicks = 2000000000;
    poll.tick = GetTickCount64();
    PostEvent(std::move(poll));
}
// It rests at its start without any pictures, and then goes slowly: not at the monitor's full rate.
void ALongTitleScrollsGently() {
    Pin(true);
    OnWindow([] { GoToTab(Tab::Media); });
    PlaySong(L"A Song", false);
    Sleep(4000);   // the page dots go
    CHECK(Settles());
    PlaySong(L"A title that is much too long for the room there is beside the cover of the open player", false);
    Sleep(1500);
    CHECK(Frames(1.0) <= 1);
    Sleep(1200);
    static int s_hz;
    OnWindow([] { s_hz = GetMonitorRefreshRate(GetAnchorMonitor()); });
    const int frames = Frames(2.0);
    CHECK(frames > 20 && frames < 2 * (s_hz < 120 ? s_hz : 90) + 10);
    Pin(false);
}
void TheClockComesToAPausedSong() {
    PlaySong(L"A Song", false);
    CHECK(Settles());
    Change([](Settings& s) { s.mediaPillClock = true; });   // the clock comes with a movement, and then all is still
    CHECK(Frames(0.4) > 10 && Settles());
    Change([](Settings& s) { s.mediaPillClock = false; });
    CHECK(Frames(0.4) > 10 && Settles());
}
// The waveform on the closed island is there for hours.
void TheSmallWaveformIsCheap() {
    PlaySong(L"A Song", true);
    Sleep(7000);   // the title has had its time
    const int frames = Frames(2.0);
    CHECK(frames > 20 && frames < 100);
    PlaySong(L"A Song", false);
}
// Seconds that only the clock tab shows, and the times on the cards, ask for no more than they need.
void OnlyWhatShowsTicks() {
    Change([](Settings& s) { s.secondsExpanded = true; });
    Settles();
    CHECK(Frames(3.0) <= 1);
    Change([](Settings& s) { s.secondsExpanded = false; });
    CHECK(Settles());
}
void AnOpenTimerTicksUntilItIsPaused() {
    OnWindow([] { GoToTab(Tab::Control); Tools::StartTimer(Tools::ToolMs(600000), L""); });
    Pin(true);
    Sleep(4500);
    const int running = Frames(3.0);
    CHECK(running >= 2 && running <= 8);
    OnWindow([] { Tools::ToggleTimer(); });
    CHECK(Settles() && Frames(1.0) <= 1);
    OnWindow([] { Tools::ResetTimer(); });
    Pin(false);
}
// Nothing to show a picture through: it tries again now and then, instead of as fast as it can, and comes back by itself.
void WithoutASwapChainItWaits() {
    static winrt::Windows::UI::Composition::Compositor s_kept{nullptr};
    OnWindow([] {
        s_kept = std::exchange(Compose::compositor, nullptr);
        g_menuRenderer->target_->SetTarget(nullptr);
        g_menuRenderer->backBuffer_.Reset();
        g_menuRenderer->swapChain_.Reset();
    });
    const auto used = [] {
        FILETIME made, ended, kernel, user;
        GetThreadTimes(g_loop, &made, &ended, &kernel, &user);
        return static_cast<double>((static_cast<int64_t>(kernel.dwHighDateTime + user.dwHighDateTime) << 32) + kernel.dwLowDateTime + user.dwLowDateTime) / 1e7;
    };
    const double before = used();
    Sleep(2000);
    CHECK(used() - before < 0.7);
    OnWindow([] { Compose::compositor = std::exchange(s_kept, nullptr); });
    static bool s_shows;
    CHECK(Within(5.0, [] { OnWindow([] { s_shows = g_menuRenderer->swapChain_ && g_menuRenderer->backBuffer_; }); return s_shows; }));
}
void AnAlertComesAndGoes() {
    PostEvent(Alerts::AlertTimesSet{{.quick = 6.0}});   // so that a busy PC gets to look at it
    PostEvent(Alerts::CapsLockPressed{true});
    CHECK(Frames(0.5) > 10);
    CHECK(CurrentState()->alerts->capsLock.active);
    CHECK(Settles() && Frames(1.0) <= 1 && CurrentState()->alerts->capsLock.active);   // it just sits there
    Sleep(4500);                                                                       // until its time is up
    CHECK(Settles() && !CurrentState()->alerts->capsLock.active);
}
// Airplane mode from the registry, with a key of our own in place of Windows', and Do Not Disturb as Windows tells of it.
void ModesAreNoticed() {
    using namespace Alerts;
    const std::wstring path = std::format(L"Software\\DynamicIsletTest{}", GetCurrentProcessId());
    HKEY key = nullptr;
    CHECK(RegCreateKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, nullptr, REG_OPTION_VOLATILE, KEY_ALL_ACCESS, nullptr, &key, nullptr) == ERROR_SUCCESS);
    const auto write = [&](DWORD value) { RegSetValueExW(key, nullptr, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value)); };
    const auto shows = [](StatusKind kind, bool on) { const auto state = CurrentState(); return state->alerts->status.active && state->alerts->status.kind == kind && state->alerts->status.on == on; };
    write(0);
    if (Tasks::Stopping()) Tasks::Start();
    Tasks::Run(AirplaneWatch::Follow(HKEY_CURRENT_USER, path));
    Sleep(500);
    CHECK(!CurrentState()->alerts->status.active);        // as it was all along: nothing to tell
    write(0);
    Sleep(300);
    CHECK(!CurrentState()->alerts->status.active);        // written again, but the same
    for (const bool on : {true, false, true, false}) {    // it is told of each one, not only of the first
        write(on);
        CHECK(Within(2.0, [&] { return shows(StatusKind::Airplane, on); }));
    }
    RegCloseKey(key);
    RegDeleteKeyW(HKEY_CURRENT_USER, path.c_str());

    const auto told = [](int profile) { WnfDndCallback(kWnfQuietHoursActiveProfileChanged, 0, nullptr, nullptr, &profile, sizeof(profile)); };
    g_dndInitialized = true, g_isDnDActive = false;
    for (const int profile : {1, 0, 2}) {                 // on, off, and alarms only
        told(profile);
        CHECK(Within(2.0, [&] { return shows(StatusKind::DoNotDisturb, profile != 0); }));
    }
    PostEvent(AlertsDismissed{});
    CHECK(Within(2.0, [] { return !CurrentState()->alerts->status.active; }));
    told(1);                                              // from one kind of quiet to the other: it was on already
    Change([](Settings& s) { s.dndAlerts = false; });
    told(0);
    Sleep(300);
    CHECK(!CurrentState()->alerts->status.active && !g_isDnDActive);
    CHECK(Settles());
}
void ClocksTickOnTime() {
    OnWindow([] { Tools::StartTimer(Tools::ToolMs(60000), L""); });
    Settles();
    const int timer = Frames(3.0);
    CHECK(timer >= 2 && timer <= 8);
    OnWindow([] { Tools::ResetTimer(); });
    CHECK(Settles());
}
void AStopwatchTicksOnTime() {
    OnWindow([] { Tools::ToggleStopwatch(); });   // with its hundredths, but no more pictures than those need
    Sleep(1500);
    const int stopwatch = Frames(1.0);
    CHECK(stopwatch >= 12 && stopwatch <= 45);
    OnWindow([] { Tools::ClearStopwatch(); });
    CHECK(Settles());
}
void SecondsTickOnTime() {
    Change([](Settings& s) { s.secondsCollapsed = true; });
    Frames(1.5);
    const int clock = Frames(3.0);
    CHECK(clock >= 2 && clock <= 8);
    Change([](Settings& s) { s.secondsCollapsed = false; });
    CHECK(Settles());
}
void HiddenItSleepsAndATimerStillRings() {
    OnWindow([] { g_store.view.manuallyHidden = true; });
    Sleep(200);
    CHECK(!IsWindowVisible(g_hwnd) && Frames(0.5) == 0);
    OnWindow([] { Tools::StartTimer(Tools::ToolMs(700), L""); });
    Sleep(1200);
    static bool s_rang;
    OnWindow([] { s_rang = !ToolsNow().alerts.empty(); });
    CHECK(s_rang && !IsWindowVisible(g_hwnd));
    OnWindow([] { g_store.view.manuallyHidden = false; });
    CHECK(Frames(0.5) > 10 && IsWindowVisible(g_hwnd));
    OnWindow([] { ToolsNow().alerts.clear(); });
    CHECK(Settles());
}

// An alert that waits for an answer doesn't open, so the stopwatch beside it stays while it is pointed at. An open island has it step aside.
void TheStopwatchStaysBesideAnAlert() {
    static float s_split;
    static bool s_open;
    const auto beside = [] { return OnWindow([] { s_split = g_onIsland.split, s_open = g_pillClientRect.bottom - g_pillClientRect.top > 150.0f; }), s_split > 0.0f; };
    OnWindow([] { Tools::ToggleStopwatch(), Tools::StartTimer(Tools::ToolMs(300), L""); });
    CHECK(Within(3.0, [&] { return beside() && [] { static bool s_rings; OnWindow([] { s_rings = g_onIsland.kinds.front() == IslandKind::ToolAlert; }); return s_rings; }(); }));
    Sleep(800);
    OnWindow([] {
        POINT at{static_cast<LONG>(g_pillClientRect.left) + 60, static_cast<LONG>(g_pillClientRect.top + g_pillClientRect.bottom) / 2};
        ClientToScreen(g_hwnd, &at);
        g_pretendPointer = at;
    });
    for (int i = 0; i < 15; ++i) {
        Sleep(100);
        CHECK(beside());
    }
    OnWindow([] { ToolsNow().alerts.clear(); });
    Sleep(500);
    CHECK(beside());
    // Away and back, now that the alert is answered: the island opens.
    static POINT s_at;
    OnWindow([] { s_at = std::exchange(*g_pretendPointer, POINT{-5000, -5000}); });
    Sleep(1000);
    OnWindow([] { g_pretendPointer = s_at; });
    CHECK(Within(3.0, [&] { return !beside() && s_open; }));
    OnWindow([] { g_pretendPointer = POINT{-5000, -5000}, Tools::ClearStopwatch(); });
    CHECK(Within(3.0, [&] { return beside(), !s_open; }));
    OnWindow([] { g_pretendPointer.reset(); });
}

// Windows says that the display went off or came back.
void TurnScreen(BYTE on) {
    POWERBROADCAST_SETTING news = {.PowerSetting = GUID_SESSION_DISPLAY_STATUS, .DataLength = sizeof(DWORD)};
    news.Data[0] = on;
    SendMessageW(g_hwnd, WM_POWERBROADCAST, PBT_POWERSETTINGCHANGE, reinterpret_cast<LPARAM>(&news));
}
// The display is off: the music draws nothing, and a timer still rings.
void WithTheScreenOffItSleeps() {
    PlaySong(L"A Song", true);
    Pin(true);
    CHECK(Frames(0.5) > 10);
    OnWindow([] { g_pretendInput = 1; });
    TurnScreen(0);
    Sleep(100);
    CHECK(Frames(1.0) == 0 && BehindFullScreen());
    OnWindow([] { Tools::StartTimer(Tools::ToolMs(500), L""); });
    Sleep(900);
    static bool s_rang;
    OnWindow([] { s_rang = !ToolsNow().alerts.empty(); });
    CHECK(s_rang && Frames(0.5) == 0);
    TurnScreen(1);
    CHECK(Frames(0.5) > 10 && !BehindFullScreen());
    // Windows never says that it is back on, but a key was pressed.
    TurnScreen(0);
    Sleep(100);
    CHECK(Frames(0.5) == 0);
    OnWindow([] { g_pretendInput = 2; });   // the message wakes it, or else it looks within ten seconds
    CHECK(Within(1.0, [] { return !BehindFullScreen(); }) && Frames(0.5) > 10);
    OnWindow([] { g_pretendInput.reset(), ToolsNow().alerts.clear(); });
    Pin(false);
}

void CapsLockStaysOutOfGames() {
    Change([](Settings& s) { s.capsLock = true; });
    static bool s_wanted, s_inGame;
    OnWindow([] {   // in one go: the loop looks for full-screen apps itself
        s_wanted = CapsLockWanted();
        g_store.view.isFullscreen = true;
        s_inGame = CapsLockWanted();
        g_store.view.isFullscreen = false;
    });
    CHECK(s_wanted && !s_inGame && CapsLockWanted());
}

// The pointer was on the menu, not on the island: it waits a few seconds for it, then closes.
void ShowLyricsKeepsItOpenForAWhile(bool onHover) {
    static bool s_open;
    const auto open = [] {
        OnWindow([] { s_open = g_pillClientRect.bottom - g_pillClientRect.top > 150.0f; });
        return s_open;
    };
    Media::Polled poll;
    poll.media.available = poll.media.shuffleSupported = true;
    poll.media.title = L"A Song", poll.media.artist = L"Someone", poll.media.endTicks = 2000000000;
    poll.tick = GetTickCount64();
    PostEvent(std::move(poll));
    CHECK(Settles() && !open());
    Change([&](Settings& s) { s.expandOnHover = onHover; });
    OnWindow([] { Media::MediaMenuItems(false).front().run(); });
    Sleep(2500);
    CHECK(open());
    Sleep(4500);
    CHECK(!open());
    OnWindow([] { CHECK(!g_store.view.clickExpanded); });
}

// A window over the island. Another app's is made by this test, started once more with `--cover=` and its place.
bool InFrontOfTheIsland(HWND window) {
    for (HWND w = GetWindow(g_hwnd, GW_HWNDPREV); w; w = GetWindow(w, GW_HWNDPREV)) if (w == window) return true;
    return false;
}
struct AnotherAppsWindow {
    HWND window = nullptr;
    PROCESS_INFORMATION process = {};
    explicit AnotherAppsWindow(const RECT& at) {
        wchar_t exe[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring line = std::format(L"\"{}\" --cover={},{},{},{}", std::wstring(exe), at.left, at.top, at.right, at.bottom), desktop = DesktopName();
        STARTUPINFOW start = {.cb = sizeof(start), .lpDesktop = desktop.data()};
        if (CreateProcessW(exe, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process)) {
            Within(5.0, [&] { return (window = FindWindowW(L"IslandCover", nullptr)) && IsWindowVisible(window); });
        }
    }
    ~AnotherAppsWindow() {
        if (!process.hProcess) return;
        TerminateProcess(process.hProcess, 0);
        WaitForSingleObject(process.hProcess, 3000);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    // The other process.
    static int Run(const wchar_t* place) {
        RECT at = {};
        swscanf_s(place, L"%ld,%ld,%ld,%ld", &at.left, &at.top, &at.right, &at.bottom);
        WNDCLASSW wc{.lpfnWndProc = DefWindowProcW, .hInstance = GetModuleHandleW(nullptr), .lpszClassName = L"IslandCover"};
        RegisterClassW(&wc);
        const HWND window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, at.left, at.top, at.right - at.left, at.bottom - at.top,
                                            nullptr, nullptr, wc.hInstance, nullptr);
        ShowWindow(window, SW_SHOW);
        for (MSG m; GetMessageW(&m, nullptr, 0, 0) > 0;) DispatchMessageW(&m);
        return 0;
    }
};

// The ruler, like any slider, keeps the island open while it is held, however far the pointer slips off it. Let go of, it closes as always.
void ADragKeepsItOpen() {
    static RECT s_pill, s_bar;
    static POINT s_at;
    const auto look = [] {
        OnWindow([] {
            const PillClientRect& p = g_pillClientRect;
            s_pill = {static_cast<LONG>(p.left), static_cast<LONG>(p.top), static_cast<LONG>(p.right), static_cast<LONG>(p.bottom)};
            s_bar = {};
            for (const HitRegion& r : g_store.hits.regions) if (r.kind == HitKind::Tool && r.index == Tools::ToolHit::kDial) s_bar = {static_cast<LONG>(r.l), static_cast<LONG>(r.t), static_cast<LONG>(r.r), static_cast<LONG>(r.b)};
        });
        return s_pill.bottom - s_pill.top > 150;
    };
    const auto point = [](LONG x, LONG y) {
        s_at = {x, y};
        OnWindow([] {
            ClientToScreen(g_hwnd, &s_at);
            g_pretendPointer = s_at;
        });
    };
    const auto mouse = [](UINT what, LONG x, LONG y) { SendMessageTimeoutW(g_hwnd, what, 0, MAKELPARAM(x, y), SMTO_NORMAL, 3000, nullptr); };
    OnWindow([] {
        GoToTab(Tab::Control);
        Tools::g_ui.page = Tools::ToolPage::kTimer;
    });
    CHECK(Settles() && !look());
    point((s_pill.left + s_pill.right) / 2, (s_pill.top + s_pill.bottom) / 2);
    CHECK(Within(3.0, [&] { return look() && s_bar.right > 0; }));
    Settles();
    look();
    const LONG x = (s_bar.left + s_bar.right) / 2, y = (s_bar.top + s_bar.bottom) / 2;
    point(x, y);
    mouse(WM_LBUTTONDOWN, x, y);
    point(x, y - 600);
    mouse(WM_MOUSEMOVE, x, y - 600);
    Sleep(1200);
    CHECK(look());
    mouse(WM_LBUTTONUP, x, y - 600);
    CHECK(Within(3.0, [&] { return !look(); }));
    OnWindow([] { g_pretendPointer.reset(); });
}

// Caps Lock only confirms a key press. Pointing at its pill opens the island, once, and it doesn't come back when that closes.
void PointingAtCapsLockOpensTheIsland() {
    static bool s_open, s_up;
    static int s_kind;
    const auto look = [] {
        OnWindow([] {
            s_open = g_pillClientRect.bottom - g_pillClientRect.top > 150.0f;
            s_up = StateStore::app.alerts->capsLock.active;
            s_kind = static_cast<int>(g_onIsland.kinds.front());
        });
        return s_open;
    };
    Change([](Settings& s) { s.capsLock = true; });
    PostEvent(Alerts::AlertTimesSet{{.quick = 6.0}});
    PostEvent(Alerts::CapsLockPressed{true});
    CHECK(Within(2.0, [&] { return look(), s_kind == static_cast<int>(IslandKind::CapsLock); }));
    Sleep(500);
    OnWindow([] {
        POINT at{static_cast<LONG>(g_pillClientRect.left + g_pillClientRect.right) / 2, static_cast<LONG>(g_pillClientRect.top + g_pillClientRect.bottom) / 2};
        ClientToScreen(g_hwnd, &at);
        g_pretendPointer = at;
    });
    CHECK(Within(2.0, look));
    CHECK(Within(1.0, [&] { return look(), !s_up; }));
    PostEvent(Alerts::CapsLockPressed{false});   // while it is open it passes
    Sleep(300);
    OnWindow([] { g_pretendPointer = POINT{-5000, -5000}; });
    CHECK(Within(3.0, [&] { return !look(); }));
    CHECK(s_kind != static_cast<int>(IslandKind::CapsLock) && !s_up);
    OnWindow([] { g_pretendPointer.reset(); });
}

// A click on the open island makes Tab its own, and only Tab itself takes the keyboard. Then it stays open without the pointer,
// until Esc hands the keyboard back.
void TabTakesTheKeyboardAfterAClick() {
    static bool s_open, s_ready, s_pages, s_browsing;
    static POINT s_middle;
    const auto look = [] {
        OnWindow([] {
            const PillClientRect& p = g_pillClientRect;
            s_open = p.bottom - p.top > 150.0f;
            s_middle = {static_cast<LONG>(p.left + 30.0f), static_cast<LONG>((p.top + p.bottom) / 2)};
            s_ready = Tools::TabKey::held;
            s_pages = Tools::g_pageKeys.held;
            s_browsing = g_store.keys.browsing && IslandKeys::active;
        });
        return s_open;
    };
    OnWindow([] { GoToTab(Tab::Clock); Tools::TabKey::pretend = true; });
    look();
    OnWindow([] { POINT at = s_middle; ClientToScreen(g_hwnd, &at); g_pretendPointer = at; });
    CHECK(Within(3.0, look) && !s_ready);
    Settles();
    look();
    for (const UINT what : {WM_LBUTTONDOWN, WM_LBUTTONUP}) SendMessageTimeoutW(g_hwnd, what, 0, MAKELPARAM(s_middle.x, s_middle.y), SMTO_NORMAL, 3000, nullptr);
    CHECK(Within(1.0, [&] { return look(), s_ready; }) && !s_browsing && s_pages);
    // Page Down turns the tabs right away, and leaves the keyboard with the app in front.
    static int s_tab;
    const auto tab = [] { OnWindow([] { s_tab = g_store.tabs.current; }); return s_tab; };
    const int first = tab();
    SendMessageTimeoutW(g_hwnd, WM_HOTKEY, ID_PAGE_DOWN_HOTKEY, 0, SMTO_NORMAL, 3000, nullptr);
    CHECK(tab() != first && !s_browsing);
    SendMessageTimeoutW(g_hwnd, WM_HOTKEY, ID_PAGE_UP_HOTKEY, 0, SMTO_NORMAL, 3000, nullptr);
    CHECK(tab() == first);
    // Another key: somebody types elsewhere, and a space is theirs. A click on the island brings it all back.
    RawKey(VK_SPACE, false);
    Sleep(100);
    CHECK(look() && s_ready && s_pages);
    RawKey('H', false);
    CHECK(Within(1.0, [&] { return look(), !s_ready && !s_pages; }));
    for (const UINT what : {WM_LBUTTONDOWN, WM_LBUTTONUP}) SendMessageTimeoutW(g_hwnd, what, 0, MAKELPARAM(s_middle.x, s_middle.y), SMTO_NORMAL, 3000, nullptr);
    CHECK(Within(1.0, [&] { return look(), s_ready; }));
    OnWindow([] { IslandKeys::pretend = true; });
    SendMessageTimeoutW(g_hwnd, WM_HOTKEY, ID_TAB_HOTKEY, 0, SMTO_NORMAL, 3000, nullptr);
    CHECK(Within(1.0, [&] { return look(), s_browsing; }));
    CHECK(Within(1.0, [&] { return look(), !s_ready; }));   // its own window has the key now
    OnWindow([] { g_pretendPointer = POINT{-5000, -5000}; });
    Sleep(800);
    CHECK(look() && s_browsing);
    SendMessageTimeoutW(g_hwnd, WM_KEYDOWN, VK_ESCAPE, 0, SMTO_NORMAL, 3000, nullptr);
    CHECK(Within(3.0, [&] { return !look(); }) && !s_browsing && !s_ready);
    OnWindow([] { g_pretendPointer.reset(), IslandKeys::pretend = false; });
}

void TwoQuickChangesAreTwoFrames() {
    CHECK(Settles());
    const auto count = [] { return std::atomic_ref(g_frame.number).load(); };
    const uint64_t before = count();
    RequestFrame();
    Sleep(60);
    RequestFrame();
    Sleep(500);
    g_last = static_cast<int>(count() - before);
    CHECK(g_last >= 1 && g_last <= 4);
}
// The taskbar, open menus and tooltips stay in front of the island, whatever happens on it.
void WhatBelongsAboveStaysThere() {
    WNDCLASSW wc{.lpfnWndProc = DefWindowProcW, .hInstance = GetModuleHandleW(nullptr), .lpszClassName = L"tooltips_class32"};
    RegisterClassW(&wc);
    RECT at = {};
    GetWindowRect(g_hwnd, &at);
    static HWND s_tip;
    s_tip = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"tooltips_class32", L"", WS_POPUP | WS_VISIBLE, at.left, at.top,
                            at.right - at.left, at.bottom - at.top, nullptr, nullptr, wc.hInstance, nullptr);
    CHECK(s_tip && InFrontOfTheIsland(s_tip));
    RequestFrame();
    Sleep(500);
    CHECK(InFrontOfTheIsland(s_tip));
    PostEvent(Alerts::CapsLockPressed{true});
    Sleep(1000);
    CHECK(InFrontOfTheIsland(s_tip));
    DestroyWindow(s_tip);
    PostEvent(Alerts::AlertsDismissed{});
    CHECK(Settles());
}
void AnotherAppsWindowDoesNot() {
    RECT at = {};
    GetWindowRect(g_hwnd, &at);
    const AnotherAppsWindow other(at);
    CHECK(other.window);
    CHECK(Within(3.0, [&] { return !InFrontOfTheIsland(other.window); }));
}
void AnAlertComesUpOverAFullScreenApp() {
    const AnotherAppsWindow game({0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)});
    CHECK(game.window);
    g_pretendFront = game.window;
    LookAgain(kFrontWindow);
    CHECK(Within(3.0, [] { return !IsWindowVisible(g_hwnd); }));   // it makes way
    SetWindowPos(game.window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    Change([](Settings& s) { s.capsLock = s.batteryAlerts = true; });
    // Not for this one, not even for a moment: Windows would tell of its window being shown.
    static int s_shown;
    s_shown = 0;
    const HWINEVENTHOOK watch = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr, [](HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG, DWORD, DWORD) CALLBACK {
        s_shown += window == g_hwnd && object == OBJID_WINDOW;
    }, GetCurrentProcessId(), 0, WINEVENT_OUTOFCONTEXT);
    PostEvent(Alerts::CapsLockPressed{true});
    const auto tell = [] { for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&m); };
    CHECK(!Within(0.4, [&] { return tell(), IsWindowVisible(g_hwnd); }));
    CHECK(s_shown == 0);
    PostEvent(Alerts::StatusRaised{Alerts::StatusKind::BatteryLow, L"20% Battery", L"Click for battery settings", 20});
    CHECK(Within(0.6, [&] { return IsWindowVisible(g_hwnd) && !InFrontOfTheIsland(game.window); }));
    tell();
    CHECK(s_shown > 0);
    UnhookWinEvent(watch);
    Change([](Settings& s) { s.batteryAlerts = false; });
    g_pretendFront = nullptr;
}

// A timer goes off behind a full-screen app while the display is off: it is there once that is back on.
void WhatRangWithTheScreenOffShowsAfterwards() {
    const AnotherAppsWindow game({0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)});
    g_pretendFront = game.window;
    LookAgain(kFrontWindow);
    CHECK(game.window && Within(3.0, [] { return !IsWindowVisible(g_hwnd); }));
    OnWindow([] { g_pretendInput = 1; });
    TurnScreen(0);
    OnWindow([] { Tools::StartTimer(Tools::ToolMs(300), L""); });
    Sleep(900);
    static bool s_rang;
    OnWindow([] { s_rang = !ToolsNow().alerts.empty(); });
    CHECK(s_rang && !IsWindowVisible(g_hwnd));
    TurnScreen(1);
    CHECK(Within(1.0, [] { return IsWindowVisible(g_hwnd) != FALSE; }));
    OnWindow([] { Tools::AnswerToolAlert(false, *CurrentSettings()); });
    CHECK(Within(3.0, [] { return !IsWindowVisible(g_hwnd); }));   // answered, it makes way again
    // Hidden by hand it stays hidden, and the alert waits.
    OnWindow([] { g_store.view.manuallyHidden = true; });
    TurnScreen(0);
    OnWindow([] { Tools::StartTimer(Tools::ToolMs(300), L""); });
    Sleep(900);
    TurnScreen(1);
    CHECK(!Within(0.6, [] { return IsWindowVisible(g_hwnd) != FALSE; }));
    OnWindow([] { g_store.view.manuallyHidden = false, g_pretendInput.reset(), ToolsNow().alerts.clear(); });
    g_pretendFront = nullptr;
}
// The closed pill reached further than the open island. A pointer there keeps it open, but what it clicks is the app below.
void BesideTheIslandClicksGoThrough() {
    static float s_left, s_right, s_top, s_bottom;
    static bool s_through;
    const auto look = [] {
        OnWindow([] {
            const PillClientRect& p = g_pillClientRect;
            s_left = p.left, s_right = p.right, s_top = p.top, s_bottom = p.bottom;
            s_through = (GetWindowLongPtrW(g_hwnd, GWL_EXSTYLE) & WS_EX_TRANSPARENT) != 0;
        });
        return s_bottom - s_top > 150.0f;
    };
    const auto point = [](float x, float y) {
        static POINT s_at;
        s_at = {static_cast<LONG>(x), static_cast<LONG>(y)};
        OnWindow([] {
            ClientToScreen(g_hwnd, &s_at);
            g_pretendPointer = s_at;
        });
    };
    Change([](Settings& s) { s.dateInPill = PillDate::After, s.pillDateFormat = L"dddd dddd dddd, dd MMMM yyyy yyyy yyyy yyyy yyyy"; });
    Sleep(300);
    CHECK(Settles() && !look());
    const float x = s_right - 8.0f, y = (s_top + s_bottom) * 0.5f;
    point(x, y);
    CHECK(Within(3.0, look));
    Settles();
    CHECK(look() && s_right < x - 4.0f);   // it is beside the island now, which stays open
    CHECK(s_through);
    point((s_left + s_right) * 0.5f, y);
    CHECK(Within(1.0, [&] { return look() && !s_through; }));
    point(x, y);
    CHECK(Within(1.0, [&] { return look() && s_through; }));
    point(-5000.0f, -5000.0f);
    CHECK(Within(3.0, [&] { return !look(); }));
    OnWindow([] { g_pretendPointer.reset(); });
}

// To another screen it doesn't jump: it shrinks away on the one and grows on the other. Called back on the way, it stays.
void ItShrinksAwayToMoveToAnotherScreen() {
    const auto put = [](int target) {
        Change([=](Settings& s) { s.targetMonitor = target; });
        LookAgain(kMonitors);
    };
    struct Seen { int screen; float width; };
    static Seen s_seen;
    const auto look = [] {
        OnWindow([] { s_seen = {g_islandOn == PretendScreen(1) ? 1 : g_islandOn == PretendScreen(2) ? 2 : 0, g_pillClientRect.valid ? g_pillClientRect.right - g_pillClientRect.left : 0.0f}; });
        return s_seen;
    };
    OnWindow([] { g_pretendTwoScreens = true; });
    put(1);
    CHECK(Within(3.0, [&] { return look().screen == 1; }) && Settles());
    const float rest = look().width;
    RECT before{}, after{};
    GetWindowRect(g_hwnd, &before);
    CHECK(rest > 50.0f);
    put(2);
    Seen last{1, rest}, first{};
    for (const double until = NowSeconds() + 3.0; NowSeconds() < until && !first.screen; Sleep(5)) {
        if (const Seen now = look(); now.screen == 1) last = now;
        else first = now;
    }
    CHECK(first.screen == 2 && last.width < rest * 0.5f && first.width < rest * 0.5f);
    CHECK(Settles() && std::fabs(look().width - rest) < 1.0f);
    GetWindowRect(g_hwnd, &after);
    CHECK(after.left - before.left > 300);
    // Picked in the menu, it goes the same way, and stays there whatever else is set.
    static size_t s_row;
    const auto pick = [](size_t row) { s_row = row; OnWindow([] { ShowOnItem(NamedScreens()).sub[s_row].run(); }); };
    pick(3);
    CHECK(Within(3.0, [&] { return look().screen == 1; }) && Settles());
    pick(4);
    CHECK(Within(3.0, [&] { return look().screen == 2; }) && Settles());
    Change([](Settings& s) { s.showOn.clear(); });

    put(1);
    Sleep(60);
    put(2);
    bool stayed = true;
    for (int i = 0; i < 60; ++i, Sleep(10)) stayed &= look().screen == 2;
    CHECK(stayed && Settles() && std::fabs(look().width - rest) < 1.0f);
    OnWindow([] { g_pretendTwoScreens = false; });
    put(0);
    CHECK(Within(3.0, [&] { return look().screen == 0; }) && Settles());
}
// Hidden for a full-screen app, it comes back on a screen where there is none.
void ItComesBackOnAFreeScreen() {
    const auto put = [](int target) {
        Change([=](Settings& s) { s.targetMonitor = target; });
        LookAgain(kMonitors);
    };
    static bool s_second;
    const auto onSecond = [] {
        OnWindow([] { s_second = g_islandOn == PretendScreen(2); });
        return s_second;
    };
    const AnotherAppsWindow game({0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)});
    g_pretendFront = game.window;
    LookAgain(kFrontWindow);
    CHECK(Within(3.0, [] { return !IsWindowVisible(g_hwnd); }));
    OnWindow([] { g_pretendTwoScreens = true; });
    put(2);
    CHECK(Within(7.0, [&] { return IsWindowVisible(g_hwnd) && onSecond(); }));   // it looks every five seconds
    g_pretendFront = nullptr;
    OnWindow([] { g_pretendTwoScreens = false; });
    put(0);
    CHECK(Settles());
}

// The graphics can go away, as when a driver is updated. Everything is made again, and nothing keeps the old ones.
// At rest, and picked in the menu rather than in the settings: the pointer goes to the other screen, and the island with it.
void FollowingThePointerItGoesAlong() {
    static int s_x, s_on;
    const auto point = [](int screen) {
        s_x = screen;
        OnWindow([] {
            MONITORINFO info;
            ScreenOf(PretendScreen(s_x), info);
            g_pretendPointer = POINT{(info.rcWork.left + info.rcWork.right) / 2, info.rcWork.top + 200};
        });
    };
    const auto on = [] { OnWindow([] { s_on = g_islandOn == PretendScreen(1) ? 1 : g_islandOn == PretendScreen(2) ? 2 : 0; }); return s_on; };
    OnWindow([] { g_pretendTwoScreens = true; });
    point(1);
    OnWindow([] { ShowOnItem(NamedScreens()).sub[1].run(); });
    CHECK(Within(3.0, [&] { return on() == 1; }) && Settles());
    point(2);
    CHECK(Within(3.0, [&] { return on() == 2; }) && Settles());
    point(1);
    CHECK(Within(3.0, [&] { return on() == 1; }) && Settles());
}

void TheGraphicsCanBeMadeAgain() {
    Pin(true);
    Media::Polled poll;
    poll.media.available = poll.media.shuffleSupported = poll.media.repeatSupported = true;
    poll.media.title = L"A Song", poll.media.artist = L"Someone", poll.media.endTicks = 2000000000;
    poll.tick = GetTickCount64();
    PostEvent(std::move(poll));
    CHECK(Frames(0.5) > 10);
    static ComPtr<ID3D11Device> s_old;
    static ComPtr<ID2D1Device> s_oldDrawing;
    for (int i = 0; i < 5; ++i) {
        OnWindow([] {
            s_old = g_menuRenderer->d3dDevice_;
            s_oldDrawing = g_menuRenderer->d2dDevice_;
            g_menuRenderer->recreateTarget_ = true;
        });
        static bool s_other;
        CHECK(Within(3.0, [] { OnWindow([] { s_other = g_menuRenderer->d3dDevice_ && g_menuRenderer->d3dDevice_ != s_old; }); return s_other; }));
        CHECK(Frames(0.3) > 0);
        static ULONG s_left[2];
        OnWindow([] {
            const auto left = [](auto& device) { device->AddRef(); return device->Release(); };
            s_left[0] = left(s_oldDrawing);
            s_oldDrawing.Reset();
            s_left[1] = left(s_old);
            s_old.Reset();
        });
        if (s_left[0] != 1 || s_left[1] != 1) std::printf("    left: %lu for drawing, %lu for the card\n", s_left[0], s_left[1]);
        CHECK(s_left[0] == 1 && s_left[1] == 1);
    }
    Pin(false);
}

DWORD WINAPI Loop(void*) {
    g_windowThread = GetCurrentThreadId();
    SetThreadDesktop(g_desk);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    WNDCLASSW wc{};
    wc.lpfnWndProc = TestWndProc;
    wc.lpszClassName = L"IslandLoop";
    wc.hInstance = GetModuleHandleW(nullptr);
    RegisterClassW(&wc);
    HWND window = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOREDIRECTIONBITMAP | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP,
                                  0, 0, 520, 140, nullptr, nullptr, wc.hInstance, nullptr);
    if (!window) return 1;
    SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA);
    ShowWindow(window, SW_SHOWNOACTIVATE);
    IslandLoop island(window);
    if (!island.Start()) return 1;
    g_hwnd = window;
    island.Run();
    island.Stop();
    return 0;
}

// No graphics yet, as can happen while Windows signs in: it keeps trying until it is told to stop.
void ItWaitsForTheGraphics() {
    std::thread stop([] { Sleep(1500); SetEvent(g_stopEvent); });
    std::thread([] {
        const double from = NowSeconds();
        IslandLoop loop(nullptr);
        CHECK(!loop.Start() && NowSeconds() - from > 1.3);
        Compose::stage.Detach();
        Compose::Stop();
    }).join();
    stop.join();
    ResetEvent(g_stopEvent);
}

int main() {
    if (const wchar_t* cover = wcsstr(GetCommandLineW(), L"--cover=")) return AnotherAppsWindow::Run(cover + 8);
    g_desk = CreateDesktopW(DesktopName().c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!g_desk || !SetThreadDesktop(g_desk)) {
        std::printf("loop tests skipped: no desktop to run them on\n");
        return 0;
    }
    g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    RenderCore::driver = D3D_DRIVER_TYPE_WARP;
    Tools::g_ui.loaded = true;
    Devices::g_toggles.refreshing = true;   // not this PC's radios
    Tools::TabKey::pretend = true;
    Change([](Settings& s) { s.toolSound = s.batteryAlerts = s.outputPill = s.weather = false; s.position = Position::BottomLeft; });   // away from the pointer
    const wchar_t* part = wcsstr(GetCommandLineW(), L"--part=");
    if (!part || _wtoi(part + 7) == 0) ItWaitsForTheGraphics();
    const HANDLE loop = g_loop = CreateThread(nullptr, 0, Loop, nullptr, 0, nullptr);
    for (int i = 0; i < 1000 && !g_hwnd && WaitForSingleObject(loop, 10) == WAIT_TIMEOUT; ++i) {}
    if (!g_hwnd) {
        std::printf("loop tests skipped: can't draw here\n");
        return 0;
    }
    CHECK(Settles());
    // Each in a run of its own (see PARTS in build.py), since they mostly wait.
    constexpr void (*kParts[])() = {AStillIslandDrawsNothing, APausedPlayerDrawsNothing, AnAlertComesAndGoes, ClocksTickOnTime, CapsLockStaysOutOfGames,
                                    HiddenItSleepsAndATimerStillRings, [] { ShowLyricsKeepsItOpenForAWhile(true); }, TwoQuickChangesAreTwoFrames,
                                    WhatBelongsAboveStaysThere, AnotherAppsWindowDoesNot, AnAlertComesUpOverAFullScreenApp, TheGraphicsCanBeMadeAgain, ADragKeepsItOpen, PointingAtCapsLockOpensTheIsland, TabTakesTheKeyboardAfterAClick,
                                    ALongTitleScrollsGently, TheSmallWaveformIsCheap, OnlyWhatShowsTicks, WithoutASwapChainItWaits, ModesAreNoticed, ItShrinksAwayToMoveToAnotherScreen, TheClockComesToAPausedSong, WithTheScreenOffItSleeps, FollowingThePointerItGoesAlong,
                                    AStopwatchTicksOnTime, SecondsTickOnTime, [] { ShowLyricsKeepsItOpenForAWhile(false); }, ItComesBackOnAFreeScreen, AnOpenTimerTicksUntilItIsPaused, TheStopwatchStaysBesideAnAlert,
                                    WhatRangWithTheScreenOffShowsAfterwards, BesideTheIslandClicksGoThrough};
    for (int i = 0; i < static_cast<int>(std::size(kParts)); ++i) {
        if (!part || _wtoi(part + 7) == i) kParts[i]();
    }
    SetEvent(g_stopEvent);
    CHECK(WaitForSingleObject(loop, 3000) == WAIT_OBJECT_0);
    CHECK(g_wrongThread == 0);
    static_cast<void>(g_store.view.clickExpanded.Value());   // and one that does is noticed
    CHECK(g_wrongThread == 1);
    std::printf(g_failures ? "%d check(s) failed\n" : "all loop tests passed\n", g_failures);
    std::fflush(stdout);
    TerminateProcess(GetCurrentProcess(), g_failures ? 1 : 0);
}
