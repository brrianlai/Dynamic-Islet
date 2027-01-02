// Runs the island's own loop on a desktop nobody sees and counts its frames and wakes (see build/build.py --test and --wakes).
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
// The island's clock in these tests: it goes on as usual, but the minute is over when a test says. Each test begins with a
// whole one, and none takes that long, so there is never a frame too many because of when it was run.
std::atomic<double> g_minuteEnds = 0.0;   // NowSeconds() at 10:30
void NextMinuteIn(double seconds) { g_minuteEnds = NowSeconds() + seconds; }
SYSTEMTIME TestTime() {
    const int ms = (10 * 60 + 30) * 60000 - static_cast<int>(std::ceil((g_minuteEnds - NowSeconds()) * 1000.0));
    const auto part = [ms](int unit, int of) { return static_cast<WORD>(ms / unit % of); };
    return {2026, 3, 2, 10, part(3600000, 24), part(60000, 60), part(1000, 60), part(1, 1000)};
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
// The same without a frame for it: only looks.
void OnWindowQuietly(const std::function<void()>& what) { SendMessageTimeoutW(g_hwnd, WM_APP + 99, 1, reinterpret_cast<LPARAM>(&what), SMTO_NORMAL, 3000, nullptr); }
void Pin(bool open) { OnWindow([=] { g_store.view.pinnedExpanded = open; }); }
LRESULT CALLBACK TestWndProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
    if (msg != WM_APP + 99) return OverlayWndProc(hwnd, msg, w, l);
    (*reinterpret_cast<const std::function<void()>*>(l))();
    if (w == 0) RequestFrame();
    return 0;
}

void AStillIslandDrawsNothing() {
    CHECK(IsWindowVisible(g_hwnd));
    CHECK(Frames(1.5) == 0);
    Pin(true);
    CHECK(Frames(0.5) > 10);   // it opens
    Sleep(4000);               // and the page dots go
    CHECK(Settles() && Frames(1.0) == 0);
    Pin(false);
    CHECK(Settles());
}
// What is read there asks for no frame unless it is news. The tab looks again all the same, and does nothing in between.
void TheTogglesLookAgain() {
    OnWindow([] { GoToTab(Tab::Toggles); });
    Pin(true);
    Sleep(4000);   // the page dots go
    CHECK(Settles());
    CHECK(Frames(7.0) >= 2);
    CHECK(g_last <= 6);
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
    CHECK(Settles() && Frames(1.0) == 0);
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
    CHECK(Frames(1.0) == 0);
    Sleep(1200);
    static int s_hz;
    OnWindow([] { s_hz = GetMonitorRefreshRate(GetAnchorMonitor()); });
    const int frames = Frames(2.0);
    CHECK(frames > 20 && frames < 2 * (s_hz < 120 ? s_hz : 90) + 10);
    Pin(false);
}
// A line of the lyrics that is too long for the closed island slides along it, which is gentle motion too.
void ALongLyricLineSlidesGently() {
    Media::Polled poll;
    poll.media.available = poll.media.playing.reported = poll.hasTimeline = true;
    poll.media.title = L"A Song", poll.media.artist = L"Someone", poll.media.endTicks = 2000000000;
    poll.tick = poll.media.lastUpdatedTicks = poll.stamp = GetTickCount64();
    PostEvent(std::move(poll));
    Lyrics::LyricsLine line;
    line.timeMs = 0, line.endMs = 30000;
    line.text = L"a line of the lyrics that is far too long for the closed island to hold all at once";
    Lyrics::State lyrics;
    lyrics.hasData = lyrics.synced = true;
    lyrics.matchedTitle = L"A Song", lyrics.matchedArtist = L"Someone";
    lyrics.lines = Lyrics::LyricsLines({line});
    PostEvent(Lyrics::LyricsChanged{lyrics});
    Sleep(9000);   // the title has had its time, and the line is on its way
    static int s_hz;
    OnWindow([] { s_hz = GetMonitorRefreshRate(GetAnchorMonitor()); });
    const int frames = Frames(2.0);
    CHECK(frames > 20 && frames < 2 * (s_hz < 120 ? s_hz : 90) + 10);
    PlaySong(L"A Song", false);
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
    CHECK(Frames(3.0) == 0);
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
    CHECK(Settles() && Frames(1.0) == 0);
    OnWindow([] { Tools::ResetTimer(); });
    Pin(false);
}
// How long the loop has kept the processor busy so far, in seconds.
double LoopWorked() {
    FILETIME made, ended, kernel, user;
    GetThreadTimes(g_loop, &made, &ended, &kernel, &user);
    return static_cast<double>((static_cast<int64_t>(kernel.dwHighDateTime + user.dwHighDateTime) << 32) + kernel.dwLowDateTime + user.dwLowDateTime) / 1e7;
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
    const double before = LoopWorked();
    Sleep(2000);
    CHECK(LoopWorked() - before < 0.7);
    OnWindow([] { Compose::compositor = std::exchange(s_kept, nullptr); });
    static bool s_shows;
    CHECK(Within(5.0, [] { OnWindow([] { s_shows = g_menuRenderer->swapChain_ && g_menuRenderer->backBuffer_; }); return s_shows; }));
}
void AnAlertComesAndGoes() {
    PostEvent(Alerts::AlertTimesSet{{.quick = 6.0}});   // so that a busy PC gets to look at it
    PostEvent(Alerts::LockKeyPressed{true});
    CHECK(Frames(0.5) > 10);
    CHECK(CurrentState()->alerts->lockKey.active);
    CHECK(Settles() && Frames(1.0) <= 1 && CurrentState()->alerts->lockKey.active);   // it just sits there
    Sleep(4500);                                                                       // until its time is up
    CHECK(Settles() && !CurrentState()->alerts->lockKey.active);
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

    const auto told = [](int profile) {
        DoNotDisturbWatch::Changed(DoNotDisturbWatch::kActiveProfileChanged, 0, nullptr, nullptr, &profile, sizeof(profile));
    };
    DoNotDisturbWatch::initialized = true;
    g_isDnDActive = false;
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
// A frame that takes long neither draws the old minute again just before the next one, nor misses one that begins meanwhile.
void ASlowFrameKeepsTheMinute() {
    for (const double left : {0.3, 0.06}) {   // the minute begins after the slow frame, and in the middle of it
        CHECK(Settles());
        const uint64_t before = std::atomic_ref(g_frame.number).load();
        OnWindow([left] { NextMinuteIn(left), GpuSurface::slowMs = 110; });
        Sleep(1000);
        g_last = static_cast<int>(std::atomic_ref(g_frame.number).load() - before);
        CHECK(g_last == 2);   // the slow one, and the new minute
        NextMinuteIn(60);
    }
}
void HiddenItSleepsAndATimerStillRings() {
    OnWindow([] { g_store.view.manuallyHidden = true; });
    CHECK(Within(2.0, [] { return !IsWindowVisible(g_hwnd); }) && Frames(0.5) == 0);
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

// A timer that rings has nothing to open, so Caps Lock beside it stays with the pointer on it, and goes when its time is up.
void CapsLockStaysBesideATimerAlert() {
    static bool s_both;
    const auto both = [] {
        OnWindow([] { s_both = g_onIsland.split > 0.0f && g_onIsland.kinds == std::vector{IslandKind::ToolAlert, IslandKind::LockKey}; });
        return s_both;
    };
    Change([](Settings& s) { s.capsLock = true; });
    PostEvent(Alerts::AlertTimesSet{{.quick = 4.0}});
    OnWindow([] { Tools::StartTimer(Tools::ToolMs(300), L""); });
    CHECK(Within(3.0, [] { return !CurrentState()->tools->alerts.empty(); }));
    PostEvent(Alerts::LockKeyPressed{true});
    CHECK(Within(2.0, both));
    Sleep(600);
    OnWindow([] {
        POINT at{static_cast<LONG>(g_onIsland.split) + 60, static_cast<LONG>(g_pillClientRect.top + g_pillClientRect.bottom) / 2};
        ClientToScreen(g_hwnd, &at);
        g_pretendPointer = at;
    });
    for (int i = 0; i < 12; ++i) {
        Sleep(100);
        CHECK(both());
    }
    CHECK(Within(4.0, [&] { return !both(); }));
    OnWindow([] { ToolsNow().alerts.clear(), g_pretendPointer.reset(); });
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
    CHECK(Frames(1.0) == 0 && OutOfSight());
    OnWindow([] { Tools::StartTimer(Tools::ToolMs(500), L""); });
    Sleep(900);
    static bool s_rang;
    OnWindow([] { s_rang = !ToolsNow().alerts.empty(); });
    CHECK(s_rang && Frames(0.5) == 0);
    TurnScreen(1);
    CHECK(Frames(0.5) > 10 && !OutOfSight());
    // Windows never says that it is back on, but a key was pressed.
    TurnScreen(0);
    Sleep(100);
    CHECK(Frames(0.5) == 0);
    OnWindow([] { g_pretendInput = 2; });   // the message wakes it, or else it looks within ten seconds
    CHECK(Within(1.0, [] { return !OutOfSight(); }) && Frames(0.5) > 10);
    OnWindow([] { g_pretendInput.reset(), ToolsNow().alerts.clear(); });
    Pin(false);
}

void CapsLockStaysOutOfGames() {
    Change([](Settings& s) { s.capsLock = true; });
    static bool s_wanted, s_inGame;
    OnWindow([] {   // in one go: the loop looks for full-screen apps itself
        s_wanted = LockKeysWanted();
        g_store.view.front = FrontFacts{.covers = true, .autoHide = true};
        s_inGame = LockKeysWanted();
        g_store.view.front = FrontFacts{};
    });
    CHECK(s_wanted && !s_inGame && LockKeysWanted());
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
    OnWindow([] { Media::MediaMenuItems(*CurrentSettings(), false).front().run(); });
    Sleep(2500);
    CHECK(open());
    Sleep(4500);
    CHECK(!open());
    OnWindow([] { CHECK(!g_store.view.clickExpanded); });
}

// The same from the clock's menu, on the pages of the timer and the stopwatch. One that runs is beside the island then.
void TheClocksMenuOpensThePages(bool onHover) {
    static bool s_open;
    static int s_page;
    const auto open = [] {
        OnWindow([] { s_open = g_pillClientRect.bottom - g_pillClientRect.top > 150.0f, s_page = Tools::g_ui.page; });
        return s_open;
    };
    Change([&](Settings& s) { s.expandOnHover = onHover; });
    OnWindow([] { Tools::ToggleStopwatch(); });
    Sleep(1000);
    CHECK(!open());
    for (const auto& [item, page] : {std::pair{size_t{0}, Tools::ToolPage::kTimer}, {size_t{1}, Tools::ToolPage::kStopwatch}}) {
        OnWindow([item] { ClockMenuItems(*CurrentSettings())[item].run(); });
        CHECK(Within(2.5, open) && s_page == page);
        Sleep(1500);
        CHECK(open());
        CHECK(Within(6.0, [&] { return !open(); }));
    }
    OnWindow([] { Tools::ClearStopwatch(); });
    CHECK(Settles());
}

// The alert that is up goes, the next ones stay away, a timer rings all the same, and afterward they are back.
void PausedAlertsStayAway() {
    static IslandKind s_kind;
    const auto shows = [](IslandKind kind) {
        OnWindow([] { s_kind = g_onIsland.kinds.front(); });
        return s_kind == kind;
    };
    Change([](Settings& s) { s.capsLock = true; });
    PostEvent(Alerts::AlertTimesSet{{.quick = 6.0}});
    PostEvent(Alerts::LockKeyPressed{true});
    CHECK(Within(2.0, [&] { return shows(IslandKind::LockKey); }));
    PostEvent(Alerts::AlertsPaused{NowSeconds() + 5.0});
    const double from = NowSeconds();
    CHECK(Within(1.0, [&] { return shows(IslandKind::Idle); }) && Settles());
    static double s_nudged;
    OnWindow([] { s_nudged = g_store.view.lastNudgeTime; });
    PostEvent(Alerts::LockKeyPressed{false});
    Sleep(500);
    CHECK(shows(IslandKind::Idle));
    OnWindow([] { s_nudged = g_store.view.lastNudgeTime - s_nudged; });
    CHECK(s_nudged == 0.0);   // the island doesn't even stir
    OnWindow([] { Tools::StartTimer(Tools::ToolMs(200), L""); });
    CHECK(Within(2.0, [&] { return shows(IslandKind::ToolAlert); }));
    OnWindow([] { Tools::Do(Tools::AlertAnswered{.alert = ToolsNow().alerts.front().id}); });
    while (NowSeconds() < from + 5.2) Sleep(50);
    PostEvent(Alerts::LockKeyPressed{true});
    CHECK(Within(2.0, [&] { return shows(IslandKind::LockKey); }));
    PostEvent(Alerts::AlertsDismissed{});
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
            // By its process: another one may be up.
            Within(5.0, [&] {
                for (HWND found = nullptr; (found = FindWindowExW(nullptr, found, L"IslandCover", nullptr));) {
                    DWORD owner = 0;
                    GetWindowThreadProcessId(found, &owner);
                    if (owner == process.dwProcessId && IsWindowVisible(found)) window = found;
                }
                return window != nullptr;
            });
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

// A number of a new timer, like any slider, keeps the island open while it is held, however far the pointer slips off it. Let go of, it closes as always.
void ADragKeepsItOpen() {
    static RECT s_pill, s_bar;
    static POINT s_at;
    const auto look = [] {
        OnWindow([] {
            const PillClientRect& p = g_pillClientRect;
            s_pill = {static_cast<LONG>(p.left), static_cast<LONG>(p.top), static_cast<LONG>(p.right), static_cast<LONG>(p.bottom)};
            s_bar = {};
            for (const HitRegion& r : g_store.hits.regions) if (r.kind == HitKind::Tool && r.index == Tools::ToolHit::kFieldMinutes) s_bar = {static_cast<LONG>(r.l), static_cast<LONG>(r.t), static_cast<LONG>(r.r), static_cast<LONG>(r.b)};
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

// The pointer is on the alert and stays there. Answered with a button, the island stays small under it, but after a click
// beside the buttons it opens.
void AClickOnAnAlertOpensItsPage() {
    static bool s_open, s_up, s_timer;
    static POINT s_at;
    const auto look = [] {
        OnWindow([] {
            s_open = g_pillClientRect.bottom - g_pillClientRect.top > 150.0f;
            s_up = g_onIsland.kinds.front() == IslandKind::ToolAlert;
            s_timer = Tools::g_ui.page == Tools::ToolPage::kTimer;
        });
    };
    for (const bool button : {true, false}) {
        OnWindow([] { Tools::StartTimer(Tools::ToolMs(200), L""); });
        CHECK(Within(2.0, [&] { return look(), s_up; }) && Within(2.0, [] { return Settles(); }));
        OnWindow([] {
            s_at = {static_cast<LONG>(g_pillClientRect.left) + 100, static_cast<LONG>(g_pillClientRect.top + g_pillClientRect.bottom) / 2};
            POINT at = s_at;
            ClientToScreen(g_hwnd, &at);
            g_pretendPointer = at;
        });
        Sleep(400);
        if (button) OnWindow([] { Tools::AnswerToolAlert(ToolsNow().alerts.front().id, Tools::Answer::Done, *CurrentSettings()); });
        else for (const UINT what : {WM_LBUTTONDOWN, WM_LBUTTONUP}) SendMessageTimeoutW(g_hwnd, what, 0, MAKELPARAM(s_at.x, s_at.y), SMTO_NORMAL, 3000, nullptr);
        if (button) Sleep(1000);
        CHECK(Within(2.0, [&] { return look(), s_open != button && !s_up; }));
        CHECK(s_timer != button);
        OnWindow([] { g_pretendPointer->y += 600; });
        CHECK(Within(3.0, [&] { return look(), !s_open; }));
        OnWindow([] { g_pretendPointer.reset(); });
    }
}

// Caps Lock only confirms a key press. Pointing at its pill opens the island, once, and it doesn't come back when that closes.
void PointingAtCapsLockOpensTheIsland() {
    static bool s_open, s_up;
    static int s_kind;
    const auto look = [] {
        OnWindow([] {
            s_open = g_pillClientRect.bottom - g_pillClientRect.top > 150.0f;
            s_up = StateStore::app.alerts->lockKey.active;
            s_kind = static_cast<int>(g_onIsland.kinds.front());
        });
        return s_open;
    };
    Change([](Settings& s) { s.capsLock = true; });
    PostEvent(Alerts::AlertTimesSet{{.quick = 6.0}});
    PostEvent(Alerts::LockKeyPressed{true});
    CHECK(Within(2.0, [&] { return look(), s_kind == static_cast<int>(IslandKind::LockKey); }));
    Sleep(500);
    OnWindow([] {
        POINT at{static_cast<LONG>(g_pillClientRect.left + g_pillClientRect.right) / 2, static_cast<LONG>(g_pillClientRect.top + g_pillClientRect.bottom) / 2};
        ClientToScreen(g_hwnd, &at);
        g_pretendPointer = at;
    });
    CHECK(Within(2.0, look));
    CHECK(Within(1.0, [&] { return look(), !s_up; }));
    PostEvent(Alerts::LockKeyPressed{false});   // while it is open it passes
    Sleep(300);
    OnWindow([] { g_pretendPointer = POINT{-5000, -5000}; });
    CHECK(Within(3.0, [&] { return !look(); }));
    CHECK(s_kind != static_cast<int>(IslandKind::LockKey) && !s_up);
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
            s_ready = Tools::g_tabKeys.held;
            s_pages = Tools::g_pageKeys.held;
            s_browsing = g_store.keys.browsing && IslandKeys::active;
        });
        return s_open;
    };
    OnWindow([] { GoToTab(Tab::Clock); Tools::ShortcutKeys::pretend = true; });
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
    // The expand shortcut opens it with the pointer away, and closes it again.
    SendMessageTimeoutW(g_hwnd, WM_HOTKEY, ID_OPEN_HOTKEY, 0, SMTO_NORMAL, 3000, nullptr);
    CHECK(Within(3.0, look) && s_browsing);
    SendMessageTimeoutW(g_hwnd, WM_HOTKEY, ID_OPEN_HOTKEY, 0, SMTO_NORMAL, 3000, nullptr);
    CHECK(Within(3.0, [&] { return !look(); }) && !s_browsing);
    OnWindow([] { g_pretendPointer.reset(), IslandKeys::pretend = false; });
}

// On a page inside a tab, Esc goes back, but only after a click: pointing at the page leaves the key with the app in front.
void EscGoesBackAfterAClick() {
    static bool s_open, s_escape, s_pages;
    static POINT s_spot;
    const auto look = [] {
        OnWindow([] {
            const PillClientRect& p = g_pillClientRect;
            s_open = p.bottom - p.top > 150.0f;
            s_spot = {static_cast<LONG>((p.left + p.right) / 2), static_cast<LONG>(p.top + 8.0f)};   // beside the buttons
            s_escape = Tools::g_escapeKey.held;
            s_pages = Tools::g_pageKeys.held;
        });
        return s_open;
    };
    const auto click = [] {
        for (const UINT what : {WM_LBUTTONDOWN, WM_LBUTTONUP}) SendMessageTimeoutW(g_hwnd, what, 0, MAKELPARAM(s_spot.x, s_spot.y), SMTO_NORMAL, 3000, nullptr);
    };
    OnWindow([] {
        Tools::ShortcutKeys::pretend = true;
        GoToTab(Tab::Control);
        g_pretendPointer = POINT{-5000, -5000};
    });
    CHECK(Within(3.0, [&] { return !look(); }) && Settles());
    look();
    OnWindow([] { POINT at = s_spot; ClientToScreen(g_hwnd, &at); g_pretendPointer = at; });
    CHECK(Within(3.0, look) && Settles());
    OnWindow([] { Tools::g_ui.page = Tools::ToolPage::kStopwatch; RequestFrame(); });
    Sleep(300);
    CHECK(look() && !s_escape);
    click();
    CHECK(Within(1.0, [&] { return look(), s_escape; }) && !s_pages);
    // The key itself doesn't count as typing elsewhere.
    RawKey(VK_ESCAPE, false);
    Sleep(100);
    CHECK(look() && s_escape);
    // Somebody types elsewhere: it is theirs again, until the next click.
    RawKey('H', false);
    CHECK(Within(1.0, [&] { return look(), !s_escape; }));
    click();
    CHECK(Within(1.0, [&] { return look(), s_escape; }));
    SendMessageTimeoutW(g_hwnd, WM_HOTKEY, ID_ESCAPE_HOTKEY, 0, SMTO_NORMAL, 3000, nullptr);
    static bool s_back;
    CHECK(Within(1.0, [&] { OnWindow([] { s_back = Tools::g_ui.page == Tools::ToolPage::kGrid; }); return look(), s_back && !s_escape && s_pages; }));
    // One of the system's pages is left the same way. The wheel and Page Down still turn the tabs there.
    OnWindow([] { GoToTab(Tab::System); System::shown = 1; });
    CHECK(Within(1.0, [&] { return look(), s_escape && s_pages; }));
    SendMessageTimeoutW(g_hwnd, WM_HOTKEY, ID_ESCAPE_HOTKEY, 0, SMTO_NORMAL, 3000, nullptr);
    CHECK(Within(1.0, [&] { OnWindow([] { s_back = System::shown == 0 && CurrentTab(*CurrentSettings()) == Tab::System; }); return look(), s_back && !s_escape; }));
    // The grid of pages is left first. Once there are no others to show in it, it closes, and the key goes back.
    OnWindow([] { System::shown = 1; g_store.tabs.choosing = true; RequestFrame(); });
    CHECK(Within(1.0, [&] { return look(), s_escape; }));
    SendMessageTimeoutW(g_hwnd, WM_HOTKEY, ID_ESCAPE_HOTKEY, 0, SMTO_NORMAL, 3000, nullptr);
    CHECK(Within(1.0, [&] { OnWindow([] { s_back = !g_store.tabs.choosing && System::shown == 1; }); return look(), s_back && s_escape; }));
    OnWindow([] { g_store.tabs.choosing = true; RequestFrame(); });
    static std::vector<int> s_pagesBefore;
    s_pagesBefore = CurrentSettings()->systemPages;
    Change([](Settings& s) { s.systemPages = {System::kCpu}; });
    CHECK(Within(1.0, [&] { OnWindow([] { s_back = !g_store.tabs.choosing; }); return look(), s_back && !s_escape; }));
    Change([](Settings& s) { s.systemPages = s_pagesBefore; });
    OnWindow([] { System::shown = 0; });
    // The pointer leaves: no key stays behind.
    OnWindow([] { GoToTab(Tab::Control); Tools::g_ui.page = Tools::ToolPage::kStopwatch; RequestFrame(); });
    CHECK(Within(1.0, [&] { return look(), s_escape; }));
    OnWindow([] { g_pretendPointer = POINT{-5000, -5000}; });
    CHECK(Within(3.0, [&] { return !look(); }) && !s_escape && !s_pages);
    OnWindow([] { Tools::g_ui.page = Tools::ToolPage::kGrid; GoToTab(Tab::Clock); g_pretendPointer.reset(); });
}

// Clicked before it has opened: the click is the island's from the first moment, and Tab works once it is open.
void AClickBeforeItOpensCounts() {
    static bool s_open, s_ready, s_early, s_wasEarly;
    static POINT s_middle;
    const auto look = [] {
        OnWindow([] {
            const PillClientRect& p = g_pillClientRect;
            s_open = g_store.view.open;
            s_middle = {static_cast<LONG>((p.left + p.right) / 2), static_cast<LONG>((p.top + p.bottom) / 2)};
            s_ready = Tools::g_tabKeys.held;
            s_early |= !s_open && (GetWindowLongPtrW(g_hwnd, GWL_EXSTYLE) & WS_EX_TRANSPARENT) == 0;
        });
        return s_open;
    };
    OnWindow([] { GoToTab(Tab::Clock); g_pretendPointer = POINT{-5000, -5000}; });
    CHECK(Within(3.0, [&] { return !look(); }) && Settles());
    look();
    OnWindow([] {
        s_early = false;
        POINT at = s_middle;
        ClientToScreen(g_hwnd, &at);
        g_pretendPointer = at;
        for (const UINT what : {WM_LBUTTONDOWN, WM_LBUTTONUP}) OverlayWndProc(g_hwnd, what, 0, MAKELPARAM(s_middle.x, s_middle.y));
        s_wasEarly = !g_store.view.open;
    });
    CHECK(Within(3.0, look) && s_wasEarly && s_early);
    CHECK(Within(1.0, [&] { return look(), s_ready; }));
    // Closed again, it is over: only being pointed at doesn't take the key.
    OnWindow([] { g_pretendPointer = POINT{-5000, -5000}; });
    CHECK(Within(3.0, [&] { return !look(); }) && Settles());
    look();   // where it is by now
    OnWindow([] { POINT at = s_middle; ClientToScreen(g_hwnd, &at); g_pretendPointer = at; });
    CHECK(Within(3.0, look) && Settles());
    CHECK(look() && !s_ready);
    OnWindow([] { g_pretendPointer.reset(); });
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
    PostEvent(Alerts::LockKeyPressed{true});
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
int g_shown = 0;   // how often Windows told of the island's window being shown
void CALLBACK CountShown(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG, DWORD, DWORD) {
    g_shown += window == g_hwnd && object == OBJID_WINDOW;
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
    g_shown = 0;
    const HWINEVENTHOOK watch = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr, CountShown, GetCurrentProcessId(), 0, WINEVENT_OUTOFCONTEXT);
    PostEvent(Alerts::LockKeyPressed{true});
    const auto tell = [] { for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&m); };
    CHECK(!Within(0.4, [&] { return tell(), IsWindowVisible(g_hwnd); }));
    CHECK(g_shown == 0);
    PostEvent(Alerts::BatteryAlertRaised{Alerts::BatteryAlertKind::BatteryLow, L"20% Battery", L"Click for battery settings", 20});
    CHECK(Within(0.6, [&] { return IsWindowVisible(g_hwnd) && !InFrontOfTheIsland(game.window); }));
    tell();
    CHECK(g_shown > 0);
    UnhookWinEvent(watch);
    Change([](Settings& s) { s.batteryAlerts = false; });
    g_pretendFront = nullptr;
}

// The battery is looked at with the island out of sight too, or its warning would only come after the game.
void TheBatteryRunsLowOutOfSight() {
    const auto battery = [](int percent) {
        g_pretendBattery.Set({.on = true, .percent = percent}, NowSeconds());
        LookAgain(kPower);
        RequestFrame();
    };
    const AnotherAppsWindow game({0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)});
    CHECK(game.window);
    Change([](Settings& s) { s.batteryAlerts = true; });
    battery(64);
    CHECK(Within(3.0, [] { return CurrentState()->alerts->battery.percent == 64; }));
    g_pretendFront = game.window;
    LookAgain(kFrontWindow);
    CHECK(Within(3.0, [] { return !IsWindowVisible(g_hwnd); }));
    battery(20);
    CHECK(Within(7.0, [] { return IsWindowVisible(g_hwnd) != FALSE; }));
    CHECK(CurrentState()->alerts->batteryAlert.active);
    Change([](Settings& s) { s.batteryAlerts = false; });
    g_pretendBattery.Set({}, NowSeconds());
    OnWindow([] { Alerts::BatteryWatch::known = {}; });
    PostEvent(Alerts::AlertsDismissed{});
    g_pretendFront = nullptr;
}

// Pinned open, the island shows over a full-screen app, and the wheel turns its pages there as elsewhere.
void PinnedOverAFullScreenAppItTakesTheWheel() {
    const AnotherAppsWindow game({0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)});
    Pin(true);
    g_pretendFront = game.window;
    LookAgain(kFrontWindow);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    CHECK(Within(3.0, [] { return g_store.view.MakesWay(); }) && Settles());
    const auto takesIt = [] { return g_store.tabs.routeWheel.load(); };
    OnWindow([] {
        POINT middle{static_cast<LONG>((g_pillClientRect.left + g_pillClientRect.right) / 2), static_cast<LONG>((g_pillClientRect.top + g_pillClientRect.bottom) / 2)};
        ClientToScreen(g_hwnd, &middle);
        g_pretendPointer = middle;
    });
    CHECK(Within(2.0, takesIt));
    Pin(false);   // it makes way
    CHECK(Within(2.0, [&] { return !takesIt(); }));
    OnWindow([] { g_pretendPointer.reset(); });
    g_pretendFront = nullptr;
    LookAgain(kFrontWindow);
}

// Pinned over a full-screen app, the shortcut hides it there and brings it back. The pin is only set aside: it counts again
// once another app is in front.
void TheShortcutHidesAPinnedIslandOverAFullScreenApp() {
    const auto inFront = [](HWND app) {
        g_pretendFront = app;
        LookAgain(kFrontWindow);
        PostMessageW(g_hwnd, WM_NULL, 0, 0);
    };
    const auto press = [] { SendMessageTimeoutW(g_hwnd, WM_HOTKEY, ID_HIDE_SHOW_HOTKEY, 0, SMTO_NORMAL, 3000, nullptr); };
    const auto shows = [] { return IsWindowVisible(g_hwnd) != FALSE; };
    const auto open = [] {
        static bool s_open;
        OnWindowQuietly([] { s_open = g_pillClientRect.bottom - g_pillClientRect.top > 150.0f; });
        return s_open;
    };
    const RECT screen{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    const AnotherAppsWindow game(screen), other(screen), ordinary({40, 40, 480, 320});
    Pin(true);
    inFront(game.window);
    CHECK(Within(3.0, [] { return g_store.view.MakesWay(); }) && Within(2.0, open) && shows());
    for (int i = 0; i < 2; ++i) {
        press();
        CHECK(Within(3.0, [&] { return !shows(); }));
        // The app is looked at again, as Windows has none in front for a moment: it stays away.
        inFront(nullptr);
        inFront(game.window);
        CHECK(!Within(0.8, shows) && g_store.view.pinnedExpanded.load());
        press();
        CHECK(Within(3.0, shows) && Within(2.0, open));
    }
    // An alert still comes up while it is hidden, closed as over any such app.
    press();
    CHECK(Within(3.0, [&] { return !shows(); }));
    OnWindow([] { Tools::StartTimer(Tools::ToolMs(200), L""); });
    CHECK(Within(3.0, shows) && !Within(0.5, open));
    OnWindow([] { ToolsNow().alerts.clear(), PublishState(); });
    CHECK(Within(3.0, [&] { return !shows(); }));
    // Another one that covers the screen, and then an ordinary app.
    inFront(other.window);
    CHECK(Within(3.0, shows) && Within(2.0, open));
    press();
    CHECK(Within(3.0, [&] { return !shows(); }));
    inFront(ordinary.window);
    CHECK(Within(3.0, shows) && Within(2.0, open));
    // Hidden before the app came, the first press there brings it up.
    press();
    CHECK(Within(3.0, [&] { return !shows(); }));
    inFront(game.window);
    Sleep(300);
    press();
    CHECK(Within(3.0, shows) && Within(2.0, open));
    Pin(false);
    inFront(nullptr);
}

// Over a full-screen app, the keyboard going to the island and back leaves it as the hide/show shortcut left it.
void ClosingWithTheShortcutStaysOverAFullScreenApp() {
    OnWindow([] { g_pretendPointer = POINT{-5000, -5000}; });
    const auto tall = [] {
        static bool expanded;
        OnWindow([] { expanded = g_pillClientRect.bottom - g_pillClientRect.top > 100; });
        return expanded;
    };
    const auto shortPill = [] {
        static bool collapsed;
        OnWindow([] { collapsed = g_pillClientRect.bottom - g_pillClientRect.top < 90; });
        return collapsed;
    };
    const AnotherAppsWindow game({0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)});
    g_pretendFront = game.window;
    LookAgain(kFrontWindow);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    CHECK(Within(3.0, [] { return !IsWindowVisible(g_hwnd); }));
    const auto press = [](int id) { SendMessageTimeoutW(g_hwnd, WM_HOTKEY, id, 0, SMTO_NORMAL, 3000, nullptr); };
    press(ID_HIDE_SHOW_HOTKEY);
    CHECK(Within(3.0, [] { return IsWindowVisible(g_hwnd) != FALSE; }));
    OnWindow([] { IslandKeys::pretend = true; });
    press(ID_OPEN_HOTKEY);
    static HWND s_game;
    s_game = game.window;
    OnWindow([] { IslandKeys::previous = s_game; });
    g_pretendFront = g_hwnd.load();   // as Windows has it while the island has the keyboard
    SetWindowPos(game.window, nullptr, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) - 1, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);   // browsers do this without the keyboard
    LookAgain(kFrontWindow);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    CHECK(Within(2.0, tall));
    CHECK(g_store.view.MakesWay() && g_store.view.fullscreenOverrideVisible.load());
    press(ID_OPEN_HOTKEY);
    g_pretendFront = game.window;
    LookAgain(kFrontWindow);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    CHECK(Within(2.0, shortPill));
    SetWindowPos(game.window, nullptr, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);   // only once it has the keyboard again
    LookAgain(kFrontWindow);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    CHECK(!Within(1.0, [] { return !IsWindowVisible(g_hwnd); }));
    CHECK(g_store.view.fullscreenOverrideVisible.load() && IsWindowVisible(g_hwnd));
    const AnotherAppsWindow ordinary({40, 40, 480, 320});
    g_pretendFront = ordinary.window;
    LookAgain(kFrontWindow);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    CHECK(Within(2.0, [] { return !g_store.view.MakesWay(); }));
    press(ID_OPEN_HOTKEY);
    CHECK(Within(2.0, tall));
    OnWindow([] { IslandKeys::Lost(); });   // an external window takes keyboard focus
    CHECK(Within(2.0, shortPill));
    press(ID_OPEN_HOTKEY);
    CHECK(Within(2.0, tall));
    press(ID_OPEN_HOTKEY);
    CHECK(Within(2.0, shortPill));
    OnWindow([] { IslandKeys::pretend = false; });
    g_pretendFront = nullptr;
    LookAgain(kFrontWindow);
}

bool ShowsAStatus() {
	static bool s_shows;
	OnWindowQuietly([] { s_shows = g_onIsland.kinds[0] == IslandKind::Status; });
	return s_shows;
}
void TurnDoNotDisturb(bool on) { PostEvent(Alerts::StatusRaised{.kind = Alerts::StatusKind::DoNotDisturb, .title = L"Do Not Disturb", .on = on}); }

// Windows turns Do Not Disturb on for a full-screen app, before the island has noticed that app or just after. Its alert doesn't show
// there, so the island goes away as it does without.
void DoNotDisturbLeavesTheHidingAlone() {
    const auto end = [] {
        g_pretendFront = nullptr;
        LookAgain(kFrontWindow);
        PostMessageW(g_hwnd, WM_NULL, 0, 0);   // what Windows says comes as a message, which wakes it
    };
    Change([](Settings& s) { s.dndAlerts = true; });
    for (const bool noticed : {false, true}) {
        CHECK(Within(3.0, [] { return IsWindowVisible(g_hwnd) != FALSE; }) && Settles());
        const AnotherAppsWindow game({0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)});
        g_pretendFront = game.window;
        if (noticed) {
            LookAgain(kFrontWindow);
            CHECK(Within(3.0, [] { return g_store.view.MakesWay(); }) && IsWindowVisible(g_hwnd));
        }
		TurnDoNotDisturb(true);
        if (!noticed) LookAgain(kFrontWindow);
        static float s_pushed;
        static bool s_alert;
        s_pushed = 0.0f, s_alert = false;
        for (const double until = NowSeconds() + 3.0; NowSeconds() < until && IsWindowVisible(g_hwnd); Sleep(4)) {
            OnWindowQuietly([] {
                s_pushed = std::max(s_pushed, std::fabs(g_menuRenderer->drop_));
                s_alert |= g_onIsland.kinds[0] == IslandKind::Status;
            });
        }
        CHECK(!IsWindowVisible(g_hwnd) && !s_alert && s_pushed == 0.0f);
        if (s_alert || s_pushed > 0.0f) std::printf("    noticed %d: alert %d, pushed %.1f px\n", noticed, s_alert, s_pushed);
        // Nor is it news once the app is gone, also when that is soon. As it was never told, it isn't told that it is off again either.
        Sleep(200);   // the island has heard of it by now
        end();
        if (noticed) CHECK(Within(3.0, [] { return !g_store.view.MakesWay(); }));
		TurnDoNotDisturb(false);
        s_pushed = 0.0f, s_alert = false;
        for (const double until = NowSeconds() + 1.0; NowSeconds() < until; Sleep(4)) {
            OnWindowQuietly([] {
                s_pushed = std::max(s_pushed, std::fabs(g_menuRenderer->drop_));
                s_alert |= g_onIsland.kinds[0] == IslandKind::Status;
            });
        }
        CHECK(IsWindowVisible(g_hwnd) && !s_alert && s_pushed == 0.0f);
        if (s_alert || s_pushed > 0.0f) std::printf("    noticed %d: alert %d, pushed %.1f px as it came back\n", noticed, s_alert, s_pushed);
    }
    // It can also come on once the island is hidden.
    {
        const AnotherAppsWindow game({0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)});
        g_pretendFront = game.window;
        LookAgain(kFrontWindow);
        CHECK(Within(3.0, [] { return !IsWindowVisible(g_hwnd); }));
		TurnDoNotDisturb(true);
        Sleep(200);
        end();
        CHECK(Within(3.0, [] { return IsWindowVisible(g_hwnd) != FALSE; }));
		TurnDoNotDisturb(false);
		CHECK(!Within(0.5, ShowsAStatus));
    }
    // One that was seen before the app came is told of to the end.
	TurnDoNotDisturb(true);
	CHECK(Within(1.0, ShowsAStatus));
    const AnotherAppsWindow game({0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)});
    g_pretendFront = game.window;
    LookAgain(kFrontWindow);
    CHECK(Within(3.0, [] { return !IsWindowVisible(g_hwnd); }));
    end();
    CHECK(Within(3.0, [] { return IsWindowVisible(g_hwnd) != FALSE; }));
	CHECK(!Within(0.3, ShowsAStatus));
	TurnDoNotDisturb(false);
	CHECK(Within(1.0, ShowsAStatus));
    PostEvent(Alerts::QuickPassed{});
}

// Nor is it news when the island was brought up over the app: Windows turns it off and on again as the keyboard goes to the
// island and back.
void DoNotDisturbIsNoNewsOnARevealedIsland() {
    Change([](Settings& s) { s.dndAlerts = true; });
    const AnotherAppsWindow game({0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)});
    g_pretendFront = game.window;
    LookAgain(kFrontWindow);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    CHECK(Within(3.0, [] { return !IsWindowVisible(g_hwnd); }));
	TurnDoNotDisturb(true);
    SendMessageTimeoutW(g_hwnd, WM_HOTKEY, ID_HIDE_SHOW_HOTKEY, 0, SMTO_NORMAL, 3000, nullptr);
    CHECK(Within(3.0, [] { return IsWindowVisible(g_hwnd) != FALSE; }));
    for (const bool on : {false, true}) {
		TurnDoNotDisturb(on);
		CHECK(!Within(0.5, ShowsAStatus));
    }
    // Any other alert still shows there.
    PostEvent(Alerts::StatusRaised{.kind = Alerts::StatusKind::Usb, .title = L"USB", .detail = L"Drive"});
	CHECK(Within(1.0, ShowsAStatus));
    PostEvent(Alerts::QuickPassed{});
	CHECK(Within(1.0, [] { return !ShowsAStatus(); }));
	TurnDoNotDisturb(true);
	CHECK(!Within(0.5, ShowsAStatus));
    const AnotherAppsWindow ordinary({40, 40, 480, 320});
    g_pretendFront = ordinary.window;
    LookAgain(kFrontWindow);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    CHECK(Within(3.0, [] { return !g_store.view.MakesWay(); }));
	TurnDoNotDisturb(false);
	CHECK(!Within(0.5, ShowsAStatus));
    // Turned on by hand without such an app, it is told of as always.
	TurnDoNotDisturb(true);
	CHECK(Within(1.0, ShowsAStatus));
	TurnDoNotDisturb(false);
	CHECK(Within(1.0, ShowsAStatus));
    PostEvent(Alerts::QuickPassed{});
    g_pretendFront = nullptr;
    LookAgain(kFrontWindow);
}

// Nor with auto-hide off, where the island stays over the app: Windows turned it on all the same.
void DoNotDisturbIsNoNewsWithAutoHideOff() {
    Change([](Settings& s) { s.dndAlerts = true, s.autoHideFullscreen = false; });
    const auto inFront = [](HWND app) {
        g_pretendFront = app;
        LookAgain(kFrontWindow);
        PostMessageW(g_hwnd, WM_NULL, 0, 0);
    };
    for (const bool noticed : {false, true}) {   // the app, before Windows tells of it
        const AnotherAppsWindow game({0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)});
        if (noticed) {
            inFront(game.window);
            CHECK(Within(3.0, [] { return g_store.view.front.load().covers; }));
        } else {
            g_pretendFront = game.window;
        }
		TurnDoNotDisturb(true);
		CHECK(!Within(0.7, ShowsAStatus) && IsWindowVisible(g_hwnd));
        // Any other alert still shows there.
        PostEvent(Alerts::StatusRaised{.kind = Alerts::StatusKind::Usb, .title = L"USB", .detail = L"Drive"});
		CHECK(Within(1.0, ShowsAStatus));
        PostEvent(Alerts::QuickPassed{});
		CHECK(Within(1.0, [] { return !ShowsAStatus(); }));
        inFront(nullptr);
        CHECK(Within(3.0, [] { return !g_store.view.front.load().covers; }));
		TurnDoNotDisturb(false);
		CHECK(!Within(0.7, ShowsAStatus));
    }
    // Turned on by hand without such an app, it is told of as always.
	TurnDoNotDisturb(true);
	CHECK(Within(1.0, ShowsAStatus));
    PostEvent(Alerts::QuickPassed{});
}

// Nor in the place of another such alert, before the app has been noticed: one of a USB drive, or its own that it was turned off.
void DoNotDisturbIsNoNewsAfterAnotherAlert() {
    Change([](Settings& s) { s.dndAlerts = s.usbAlerts = true, s.autoHideFullscreen = false; });
    for (const bool itsOwn : {false, true}) {
		if (itsOwn) TurnDoNotDisturb(true), TurnDoNotDisturb(false);
        else PostEvent(Alerts::StatusRaised{.kind = Alerts::StatusKind::Usb, .title = L"USB", .detail = L"Drive"});
		CHECK(Within(1.0, ShowsAStatus));
        Sleep(700);   // no look at the app in front is due any more
		CHECK(ShowsAStatus());
        const AnotherAppsWindow game({0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)});
        g_pretendFront = game.window;
		TurnDoNotDisturb(true);
		CHECK(Within(0.5, [] { return !ShowsAStatus(); }));
		TurnDoNotDisturb(false);   // nobody was told that it was on
		CHECK(!Within(0.5, ShowsAStatus));
        g_pretendFront = nullptr;
        LookAgain(kFrontWindow);
        PostMessageW(g_hwnd, WM_NULL, 0, 0);
        CHECK(Within(3.0, [] { return !g_store.view.front.load().covers; }));
    }
}

// Windows turns Do Not Disturb on and off again around a screenshot: neither is news.
void ASnipIsNoNewsOfDoNotDisturb() {
    Change([](Settings& s) { s.dndAlerts = true; });
    const auto snip = [](bool on) {
        OnWindow([=] {
            ClipUi::g_foregroundHooked = true;
            ClipUi::g_clipUiActive = on;
        });
    };
    CHECK(Settles());
    snip(true);
	TurnDoNotDisturb(true);
    Sleep(300);
	CHECK(!ShowsAStatus());
    snip(false);
	TurnDoNotDisturb(false);
	CHECK(!Within(0.5, ShowsAStatus));
}

// A timer goes off behind a full-screen app while the display is off: it is there once that is back on.
void WhatRangWithTheScreenOffShowsAfterward() {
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
    OnWindow([] { Tools::AnswerToolAlert(ToolsNow().alerts.front().id, Tools::Answer::Done, *CurrentSettings()); });
    CHECK(Within(3.0, [] { return !IsWindowVisible(g_hwnd); }));   // answered, it makes way again
    // Hidden by hand, it stays hidden, and the alert waits.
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

// To another screen, it doesn't jump: it shrinks away on the one and grows on the other. Called back on the way, it stays.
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
    OnWindow([] { g_pretendScreens = TwoScreens(); });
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
    const auto pick = [](size_t row) { s_row = row; OnWindow([] { ShowOnItem(*CurrentSettings(), NamedScreens()).sub[s_row].run(); }); };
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
    OnWindow([] { g_pretendScreens.clear(); });
    put(0);
    CHECK(Within(3.0, [&] { return look().screen == 0; }) && Settles());
}
// Positions
//
// Three screens that differ in size and scaling: a tall one, and two beside it, one over the other.
std::vector<Pretended> ThreeScreens() {
    const RECT all = PrimaryWorkRect();
    const LONG x = all.left + (all.right - all.left) * 2 / 5, y = all.top + (all.bottom - all.top) * 11 / 20;
    return {{{all.left, all.top, x, all.bottom}, 1.0f}, {{x, all.top, all.right, y}, 1.5f}, {{x, y, all.right, all.bottom}, 1.25f}};
}
constexpr Position kPositions[] = {Position::TopCenter, Position::TopLeft, Position::TopRight, Position::BottomCenter, Position::BottomLeft, Position::BottomRight};
struct Spot3 { int screen = 1; Position position = Position::TopCenter; int x = 0, y = 0; };   // and the offset
// The pill on the whole desktop, as it was last drawn.
struct PillSeen { D2D1_RECT_F at{}; uint64_t frame = 0; float W() const { return at.right - at.left; } float H() const { return at.bottom - at.top; } };
PillSeen LookAtPill() {
    static PillSeen s_seen;
    OnWindowQuietly([] {
        RECT window;
        GetWindowRect(g_hwnd, &window);
        const PillClientRect& p = g_pillClientRect;
        const auto x = static_cast<float>(window.left), y = static_cast<float>(window.top);
        s_seen = {{x + p.left, y + p.top, x + p.right, y + p.bottom}, g_frame.number};
    });
    return s_seen;
}
// How far the pill is from where it belongs: the end or the middle that stays put there.
float AwayFrom(const Spot3& spot, const PillSeen& pill) {
    const RECT work = g_pretendScreens[static_cast<size_t>(spot.screen - 1)].work;
    const auto place = [](LONG at, int by) { return static_cast<float>(at + by); };
    const float x = AtLeft(spot.position) ? pill.at.left - place(work.left + 16, spot.x)
                  : AtRight(spot.position) ? pill.at.right - place(work.right - 16, spot.x)
                                           : (pill.at.left + pill.at.right - static_cast<float>(work.left + work.right)) * 0.5f - static_cast<float>(spot.x);
    const float y = AtBottom(spot.position) ? pill.at.bottom - place(work.bottom - 8, spot.y) : pill.at.top - place(work.top + 8 + static_cast<LONG>(kRenderPadY), spot.y);
    return std::hypot(x, y);
}
void PutAt(const Spot3& spot) {
    Change([=](Settings& s) { s.targetMonitor = spot.screen, s.position = spot.position, s.offsetX = spot.x, s.offsetY = spot.y; });
    LookAgain(kMonitors);   // as LoadSettings does
}
// There, at its full size, and no longer moving.
bool RestsAt(const Spot3& spot, float width = 0.0f) {
    PillSeen before;
    for (const double until = NowSeconds() + 5.0; NowSeconds() < until; Sleep(40)) {
        const PillSeen now = LookAtPill();
        if (now.frame == before.frame && now.W() > 50.0f && AwayFrom(spot, now) < 1.6f && (width <= 0.0f || std::fabs(now.W() - width) < 2.0f)) return true;
        before = now;
    }
    const PillSeen now = LookAtPill();
    std::printf("    not at screen %d, position %d: %.0f px off, %.0f wide\n", spot.screen, static_cast<int>(spot.position), AwayFrom(spot, now), now.W());
    return false;
}
// It is never seen on its way: smaller and smaller in the old place, then larger and larger in the new one.
bool ShrinksAndGrows(const Spot3& from, const Spot3& to, std::optional<Spot3> set = {}) {
    const PillSeen rest = LookAtPill();
    PutAt(set.value_or(to));   // `set`: what is set, if something keeps it from there
    float least = rest.W(), astray = 0.0f, first = -1.0f;
    int frames = 0, shrinking = 0, growing = 0;   // seen on the way, in the old place and in the new one
    uint64_t seen = rest.frame;
    for (const double until = NowSeconds() + 4.0; NowSeconds() < until; Sleep(1)) {
        const PillSeen now = LookAtPill();
        if (now.frame == seen) {
            if (first >= 0.0f && std::fabs(AwayFrom(to, now)) < 1.6f && now.W() > 0.9f * rest.W() * 0.5f && frames > 5) break;
            continue;
        }
        seen = now.frame, ++frames;
        if (now.W() < 2.0f || now.H() < 2.0f) { least = 0.0f; continue; }   // nothing to be seen
        const float old = AwayFrom(from, now), there = AwayFrom(to, now);
        astray = std::max(astray, std::min(old, there));
        least = std::min(least, now.W());
        if (there < old && first < 0.0f) first = now.W();
        if (now.W() < 0.95f * rest.W()) ++(first < 0.0f ? shrinking : growing);
    }
    const bool well = astray < 8.0f && first >= 0.0f && first < 0.5f * rest.W() && least < 0.5f * rest.W() && shrinking >= 3 && growing >= 2;   // some px: the push
    if (!well) std::printf("    screen %d position %d to screen %d position %d: %.1f px astray, %.0f wide at first and %.0f at least, of %.0f, in %d and %d frames\n", from.screen,
                           static_cast<int>(from.position), to.screen, static_cast<int>(to.position), astray, first, least, rest.W(), shrinking, growing);
    return well && RestsAt(to);
}
void OnThreeScreens(const Spot3& first) {
    OnWindow([] { g_pretendScreens = ThreeScreens(), g_pretendPointer = POINT{-30000, -30000}; });
    PutAt(first);
    CHECK(RestsAt(first));
}
// From each of the six to each of the others.
template <int kScreen, size_t kFrom, size_t kTo>
void EveryPositionOnScreen() {
    Spot3 at{kScreen, Position::TopCenter};
    OnThreeScreens(at);
    for (size_t i = kFrom; i < kTo; ++i) {
        for (size_t j = 0; j < i; ++j) {
            for (const Position next : {kPositions[j], kPositions[i]}) {
                if (next == at.position) continue;
                const Spot3 to{kScreen, next};
                CHECK(ShrinksAndGrows(at, to));
                at = to;
            }
        }
    }
}
template <int kScreen> void TheFirstPositionsOnScreen() { EveryPositionOnScreen<kScreen, 0, 5>(); }
template <int kScreen> void TheLastPositionOnScreen() { EveryPositionOnScreen<kScreen, 5, std::size(kPositions)>(); }
// Another screen and another position at once.
void PositionsAcrossScreens() {
    Spot3 at{1, Position::BottomLeft, 0, 0};
    OnThreeScreens(at);
    for (int i = 0; i < 18; ++i) {
        const Spot3 to{at.screen % 3 + 1, kPositions[static_cast<size_t>(i * 5 + i / 6) % 6], (i % 3 - 1) * 20, (i % 2) * 12};
        CHECK(ShrinksAndGrows(at, to));
        at = to;
    }
}
// Only moved a little it glides, at its full size: no jump, and no going past.
template <Position kPosition>
void AnOffsetGlides() {
    Spot3 at{2, kPosition};
    OnThreeScreens(at);
    const float rest = LookAtPill().W();
    for (const POINT by : {POINT{60, 0}, POINT{60, 90}, POINT{-40, 10}, POINT{0, 0}}) {
        const Spot3 to{2, kPosition, by.x, by.y};
        const float way = std::hypot(static_cast<float>(to.x - at.x), static_cast<float>(to.y - at.y));
        PillSeen last = LookAtPill();
        PutAt(to);
        float furthest = 0.0f, narrowest = rest, back = 0.0f, left = way;
        int steps = 0;
        for (const double until = NowSeconds() + 3.0; NowSeconds() < until; Sleep(1)) {
            const PillSeen now = LookAtPill();
            if (now.frame == last.frame) continue;
            const float step = std::hypot(now.at.left - last.at.left, now.at.top - last.at.top), togo = AwayFrom(to, now);
            const auto frames = static_cast<float>(now.frame - last.frame);
            furthest = std::max(furthest, step / frames);
            narrowest = std::min(narrowest, now.W());
            back = std::max(back, togo - left);
            left = togo, last = now, steps += step > 0.5f;
            if (togo < 0.6f) break;
        }
        const bool well = steps >= 6 && furthest < 0.45f * way && narrowest > rest - 2.0f && back < 1.5f;
        if (!well) std::printf("    position %d by %d, %d: %d steps, %.1f of %.1f px at once, %.1f back, %.0f wide of %.0f\n", static_cast<int>(kPosition), to.x, to.y, steps,
                               furthest, way, back, narrowest, rest);
        CHECK(well && RestsAt(to, rest));
        at = to;
    }
}
// Changed back on the way, it grows again where it is, and changed twice it goes to the last one.
void APositionCanBeTakenBack() {
    const Spot3 here{3, Position::TopLeft}, there{3, Position::BottomRight}, third{1, Position::TopRight};
    OnThreeScreens(here);
    PutAt(there);
    Sleep(50);
    PutAt(here);
    float astray = 0.0f;
    for (const double until = NowSeconds() + 1.0; NowSeconds() < until; Sleep(2)) {
        const PillSeen now = LookAtPill();
        if (now.W() > 2.0f) astray = std::max(astray, AwayFrom(here, now));
    }
    CHECK(astray < 8.0f && RestsAt(here));
    PutAt(there);
    Sleep(40);
    PutAt(third);
    CHECK(RestsAt(third));
    // Without animations, it is simply there.
    g_reduceMotion = true;
    PutAt(there);
    CHECK(Within(0.5, [&] { const PillSeen now = LookAtPill(); return now.W() > 50.0f && AwayFrom(there, now) < 1.6f; }));
    Spot3 moved = there;
    moved.x = -50, moved.y = -30;
    PutAt(moved);
    CHECK(Within(0.5, [&] { return AwayFrom(moved, LookAtPill()) < 1.6f; }));
    g_reduceMotion = false;
}
// Open, with a timer beside it, and while an app is full screen.
void PositionsChangeWhateverItShows() {
    Spot3 at{1, Position::TopCenter};
    OnThreeScreens(at);
    const auto go = [&](Position position) {
        const Spot3 to{at.screen, position};
        CHECK(ShrinksAndGrows(at, to));
        at = to;
    };
    Pin(true);
    CHECK(Within(3.0, [] { return LookAtPill().H() > 150.0f; }) && RestsAt(at));
    go(Position::BottomRight);
    CHECK(LookAtPill().H() > 150.0f);
    go(Position::TopLeft);
    Pin(false);
    CHECK(Within(3.0, [] { return LookAtPill().H() < 60.0f; }) && RestsAt(at));
    const float alone = LookAtPill().W();
    OnWindow([] { Tools::StartTimer(Tools::ToolMs(600000), L""), Tools::ToggleTimer(); });   // paused, so nothing else is drawn
    CHECK(Within(3.0, [&] { return LookAtPill().W() > alone + 60.0f; }) && RestsAt(at));
    go(Position::BottomLeft);
    go(Position::TopRight);
    go(Position::BottomCenter);
    CHECK(LookAtPill().W() > alone + 60.0f);
    OnWindow([] { Tools::ResetTimer(); });
    CHECK(Within(3.0, [&] { return LookAtPill().W() < alone + 2.0f; }) && RestsAt(at));
    // Changed behind a full-screen app, it comes up in the new place, and is never seen in the old one.
    OnWindow([] { g_store.view.manuallyHidden = true; });
    CHECK(Within(2.0, [] { return !IsWindowVisible(g_hwnd); }));
    const Spot3 to{2, Position::TopLeft, 30, 20};
    PutAt(to);
    Sleep(200);
    CHECK(!IsWindowVisible(g_hwnd));
    OnWindow([] { g_store.view.manuallyHidden = false; });
    float astray = 0.0f;
    for (const double until = NowSeconds() + 1.0; NowSeconds() < until; Sleep(2)) {
        const PillSeen now = LookAtPill();
        if (IsWindowVisible(g_hwnd) && now.W() > 60.0f) astray = std::max(astray, AwayFrom(to, now));
    }
    CHECK(astray < 8.0f && RestsAt(to));
}
// The Snipping Tool's bar is at the top, in the middle, while it records. There the island glides to below it, and back when it is gone.
// The tests of it start from this: the island at home, and the bar's window somewhere in front.
struct RecordingBar {
    Spot3 home{2, Position::TopCenter};
    float rest = 0.0f;   // the pill's width
    RECT work{}, there{};
    Spot3 below = home;
    std::optional<AnotherAppsWindow> bar;

    RecordingBar() {
        OnThreeScreens(home);
        rest = LookAtPill().W();
        work = g_pretendScreens[1].work;
        const LONG middle = (work.left + work.right) / 2;
        there = {middle - 166, work.top, middle + 167, work.top + 89};
        below.y = 89 + 4 - 8 - static_cast<int>(kRenderPadY);
        bar.emplace(there);
        CHECK(bar->window && Within(4.0, [&] { return !InFrontOfTheIsland(bar->window); }) && RestsAt(home));   // any other window it only comes in front of
        ClipUi::g_pretendTool = bar->window;
    }
    ~RecordingBar() {
        TerminateProcess(bar->process.hProcess, 0);
        CHECK(RestsAt({2, Position::TopCenter}));
        ClipUi::g_pretendTool = nullptr;
    }
    void Put(LONG x, LONG y, LONG height = 89) const { SetWindowPos(bar->window, HWND_TOPMOST, x, y, 333, height, SWP_NOACTIVATE); }
    void Style(LONG more) const { SetWindowLongW(bar->window, GWL_EXSTYLE, WS_EX_TOPMOST | WS_EX_TOOLWINDOW | more); }
    // It is never hidden, and never jumps, on its way there and back.
    bool Glides(const Spot3& to) const {
        PillSeen last = LookAtPill();
        const float way = AwayFrom(to, last);
        float most = 0.0f, narrowest = rest;
        for (const double until = NowSeconds() + 5.0; NowSeconds() < until; Sleep(1)) {
            const PillSeen now = LookAtPill();
            if (now.frame == last.frame) continue;
            most = std::max(most, std::fabs(now.at.top - last.at.top) / static_cast<float>(now.frame - last.frame));
            narrowest = std::min(narrowest, now.W());
            last = now;
            if (AwayFrom(to, now) < 0.6f) break;
        }
        const bool well = way > 20.0f && most < 0.45f * way && narrowest > rest - 2.0f;
        if (!well) std::printf("    %.1f px at once, of %.1f; %.0f wide\n", most, way, narrowest);
        return well && RestsAt(to, rest);
    }
};
void ItMakesWayForTheRecordingBar() {
    const RecordingBar beside;
    const auto& [home, rest, work, there, below, bar] = beside;
    beside.Put(there.left, there.top);
    CHECK(beside.Glides(below) && InFrontOfTheIsland(beside.bar->window));
    Sleep(2500);
    CHECK(RestsAt(below) && InFrontOfTheIsland(beside.bar->window));   // it looks again, and stays
    Pin(true);
    CHECK(Within(3.0, [] { return LookAtPill().H() > 150.0f; }) && RestsAt(below));
    Pin(false);
    CHECK(Within(3.0, [] { return LookAtPill().H() < 90.0f; }) && RestsAt(below));
    // Dragged away, it goes back at once.
    const double from = NowSeconds();
    beside.Put(work.left - 400, work.bottom - 200);
    CHECK(Within(0.8, [&] { return AwayFrom(home, LookAtPill()) < 2.0f; }) && NowSeconds() - from < 0.8);
    beside.Put(there.left, there.top);
    CHECK(beside.Glides(below));
    ShowWindow(beside.bar->window, SW_HIDE);   // the recording is over
    CHECK(beside.Glides(home));
    ShowWindow(beside.bar->window, SW_SHOWNOACTIVATE);
    CHECK(beside.Glides(below));
}
// And only there: in any other place, it stays where it is, and behind the bar.
void StaysBehindTheRecordingBar(std::initializer_list<Position> positions) {
	const RecordingBar beside;
	beside.Put(beside.there.left, beside.there.top);
	CHECK(beside.Glides(beside.below));
	Spot3 from = beside.below;
	for (const Position position : positions) {
        const Spot3 to{2, position};
		CHECK(ShrinksAndGrows(from, to));
        const D2D1_RECT_F pill = LookAtPill().at;
        beside.Put(static_cast<LONG>((pill.left + pill.right) * 0.5f) - 166, static_cast<LONG>(pill.top) - 20);
        Sleep(2300);
        CHECK(RestsAt(to) && InFrontOfTheIsland(beside.bar->window));
        // Another window makes it rise: still behind the bar.
        static RECT s_pill;
        s_pill = {static_cast<LONG>(pill.left), static_cast<LONG>(pill.top), static_cast<LONG>(pill.right), static_cast<LONG>(pill.bottom)};
        OnWindow([] { RaiseIsland(g_hwnd, s_pill); });
        CHECK(InFrontOfTheIsland(beside.bar->window) && (GetWindowLongW(g_hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST));
		from = to;
    }
	PutAt(beside.home);
}
void AtTheTopItStaysBehindTheRecordingBar() { StaysBehindTheRecordingBar({Position::TopLeft, Position::TopRight}); }
void AtTheBottomItStaysBehindTheRecordingBar() { StaysBehindTheRecordingBar({Position::BottomCenter, Position::BottomLeft, Position::BottomRight}); }
void BackInTheMiddleItGrowsBelowTheRecordingBar() {
	const RecordingBar beside;
	const auto& [home, rest, work, there, below, bar] = beside;
	beside.Put(there.left, there.top);
	CHECK(beside.Glides(below));
	const Spot3 corner{2, Position::BottomRight};
	CHECK(ShrinksAndGrows(below, corner));
    // Back in the middle while the bar is there, it grows right below it. An offset counts too: below the bar there is nothing to make way for.
    beside.Put(there.left, there.top);
    const Spot3 center{2, Position::TopCenter};
    CHECK(ShrinksAndGrows(corner, below, center));
    CHECK(RestsAt(below));
    Spot3 low = center;
    low.y = 160;
    PutAt(low);
    CHECK(RestsAt(low));
    PutAt(center);
    CHECK(RestsAt(below));
    // What covers the screen, and the frame that lets clicks through, are not the bar.
    beside.Put(there.left, there.top, GetSystemMetrics(SM_CYSCREEN) / 2);
    CHECK(RestsAt(center));
    beside.Put(there.left, there.top);
    CHECK(RestsAt(below));
    beside.Style(WS_EX_TRANSPARENT);
    CHECK(RestsAt(center));
    beside.Style(0);
    CHECK(RestsAt(below));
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
    OnWindow([] { g_pretendScreens = TwoScreens(); });
    put(2);
    CHECK(Within(7.0, [&] { return IsWindowVisible(g_hwnd) && onSecond(); }));   // it looks every five seconds
    g_pretendFront = nullptr;
    OnWindow([] { g_pretendScreens.clear(); });
    put(0);
    CHECK(Settles());
}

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
    OnWindow([] { g_pretendScreens = TwoScreens(); });
    point(1);
    OnWindow([] { ShowOnItem(*CurrentSettings(), NamedScreens()).sub[1].run(); });
    CHECK(Within(3.0, [&] { return on() == 1; }) && Settles());
    point(2);
    CHECK(Within(3.0, [&] { return on() == 2; }) && Settles());
    point(1);
    CHECK(Within(3.0, [&] { return on() == 1; }) && Settles());
}

// The graphics can go away, as when a driver is updated. Everything is made again, and nothing keeps the old ones.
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

// They can stay away for a while. What is due rings all the same.
void ATimerRingsWithoutTheGraphics() {
    static winrt::Windows::UI::Composition::Compositor s_kept{nullptr};
    OnWindow([] {
        s_kept = std::exchange(Compose::compositor, nullptr);
        g_menuRenderer->recreateTarget_ = true;
        Tools::StartTimer(Tools::ToolMs(300), L"");
    });
    static bool s_rang, s_gone;
    CHECK(Within(3.0, [] { OnWindow([] { s_rang = !ToolsNow().alerts.empty(), s_gone = g_menuRenderer->NeedsRebuild(); }); return s_rang; }) && s_gone);
    OnWindow([] { Compose::compositor = std::exchange(s_kept, nullptr); });
    CHECK(Within(5.0, [] { OnWindow([] { s_gone = g_menuRenderer->NeedsRebuild(); }); return !s_gone; }));
    static IslandKind s_up;
    CHECK(Within(3.0, [] { OnWindow([] { s_up = g_onIsland.kinds.front(); }); return s_up == IslandKind::ToolAlert; }));
    OnWindow([] { ToolsNow().alerts.clear(), PublishState(); });
    CHECK(Settles());
}
// The look for a full-screen app waits until the menu has closed, and nothing else is due.
void AnOpenMenuLetsTheLoopSleep(int hz) {
    OnWindow([hz] { g_pretendRefreshRate = hz, LookAgain(kMonitors); });
    OnWindow([] { OpenMenu({200, 200}, *CurrentSettings(), [](const Settings& s) { return ContextMenuItems(s, {}); }); });
    static bool s_open;
    Sleep(6000);
    OnWindowQuietly([] { s_open = g_menu.Open(); });
    const double before = LoopWorked();
    CHECK(s_open && Frames(1.0) == 0);
    CHECK(LoopWorked() - before < 0.3);
    OnWindow([] { g_menu.CloseNow(MenuWindow::Keyboard::GiveBack); });
    CHECK(Settles());
}

// Nobody there
//
// As if the mouse and the keyboard had last been used so many seconds ago.
void LastUsed(int secondsAgo) {
    static DWORD s_at;
    s_at = GetTickCount() - static_cast<DWORD>(secondsAgo) * 1000;
    OnWindowQuietly([] { g_pretendInput = s_at; });   // a message, but no frame for it
}
void IdleAt(int dimSec, int hideSec) {
    LastUsed(0);
    Change([=](Settings& s) { s.idleDimSec = dimSec, s.idleHideSec = hideSec; });
}
float Opacity() {
    static float s_opacity;
    OnWindowQuietly([] { s_opacity = Compose::stage.opacity; });
    return s_opacity;
}
bool Shows() { return IsWindowVisible(g_hwnd) != FALSE; }
bool GoesDim() { return Within(1.0, [] { return Opacity() == Settings{}.idleOpacity; }); }
bool GoesBright() { return Within(1.0, [] { return Opacity() == 1.0f; }); }
bool Hides() { return Within(3.0, [] { return !Shows(); }); }
bool ComesUp() { return Within(1.0, Shows); }
bool StaysAway(double seconds) { return !Within(seconds, Shows); }
void PointAtTheIsland() {
    OnWindow([] {
        POINT at{static_cast<LONG>(g_pillClientRect.left + g_pillClientRect.right) / 2, static_cast<LONG>(g_pillClientRect.top + g_pillClientRect.bottom) / 2};
        ClientToScreen(g_hwnd, &at);
        g_pretendPointer = at;
    });
}
void PointAway() { OnWindow([] { g_pretendPointer = POINT{-5000, -5000}; }); }
// Open until just before, the island has alerts waiting for it to close. They don't wait for the app to end.
void ABatteryAlertDoesNotWaitForTheFullScreenApp() {
    PointAway();
    Change([](Settings& s) { s.batteryAlerts = true; });
    CHECK(Settles());
    PointAtTheIsland();
    CHECK(Within(3.0, [] { return CurrentState()->alerts->held; }));
    const AnotherAppsWindow game({0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)});
    g_pretendFront = game.window;
    PointAway();
    LookAgain(kFrontWindow);
    CHECK(Within(5.0, [] { return !IsWindowVisible(g_hwnd); }) && !CurrentState()->alerts->held);
    PostEvent(Alerts::BatteryAlertRaised{Alerts::BatteryAlertKind::BatteryLow, L"20% Battery", L"Click for battery settings", 20});
    CHECK(Within(0.6, [] { return IsWindowVisible(g_hwnd) != FALSE; }));
    Change([](Settings& s) { s.batteryAlerts = false; });
    PostEvent(Alerts::AlertsDismissed{});
    g_pretendFront = nullptr;
}

// An app goes full screen while the keys go through the island: it hides all the same, and gives the keyboard back.
void AFullScreenAppTakesTheKeyboardBack() {
    PointAway();
    Change([](Settings& s) { s.batteryAlerts = true; });
    OnWindow([] { IslandKeys::pretend = IslandKeys::active = g_store.keys.browsing = true; });
    CHECK(Within(3.0, [] { return CurrentState()->alerts->held; }));
    const AnotherAppsWindow game({0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)});
    g_pretendFront = game.window;
    LookAgain(kFrontWindow);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    CHECK(Within(5.0, [] { return !IsWindowVisible(g_hwnd); }));
    static bool s_keys;
    OnWindowQuietly([] { s_keys = IslandKeys::active || g_store.keys.browsing; });
    CHECK(!s_keys);
    PostEvent(Alerts::BatteryAlertRaised{Alerts::BatteryAlertKind::BatteryLow, L"20% Battery", L"Click for battery settings", 20});
    CHECK(Within(0.6, [] { return IsWindowVisible(g_hwnd) != FALSE; }));
    OnWindow([] { IslandKeys::pretend = false; });
    Change([](Settings& s) { s.batteryAlerts = false; });
    PostEvent(Alerts::AlertsDismissed{});
    g_pretendFront = nullptr;
}

// What the loop does while nothing happens
//
// Each on its own in the tests, with the most it may take. With `--wakes`, one after the other, and it says how much it was.
struct Quiet {
    const char* name;
    void (*begin)();
    bool (*there)();   // whether that is what it shows. On the window's thread
    void (*end)();
    double least, frames, wakes;   // in a second: the fewest and the most frames, and the most wakes
};
std::optional<AnotherAppsWindow> g_game;
bool ShowsOnly(IslandKind kind) { return g_onIsland.kinds == std::vector{kind} && !g_store.view.open && !g_menu.Here() && Shows(); }
bool ShowsTheClock() { return ShowsOnly(IslandKind::Idle); }
void Nothing() {}
void NoSong() { PostEvent(Media::Polled{.tick = static_cast<int64_t>(GetTickCount64())}); }
void InFront(HWND app) {
    g_pretendFront = app;
    LookAgain(kFrontWindow);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
}
const Quiet kQuiet[] = {
    {"Clock", Nothing, ShowsTheClock, Nothing, 0, 0, 15},
    {"Clock, open under the pointer", PointAtTheIsland, [] { return g_store.view.open && CurrentTab(*CurrentSettings()) == Tab::Clock; }, PointAway, 0, 0, 75},
    {"Paused player", [] { PlaySong(L"A Song", false); }, [] { return ShowsOnly(IslandKind::Media); }, NoSong, 0, 0, 15},
    {"Paused player, open", [] { PlaySong(L"A Song", false), OnWindow([] { GoToTab(Tab::Media); }), Pin(true); },
     [] { return g_store.view.open && CurrentTab(*CurrentSettings()) == Tab::Media; }, [] { Pin(false), OnWindow([] { GoToTab(Tab::Clock); }), NoSong(); }, 0, 0, 15},
    {"Running timer", [] { OnWindow([] { Tools::StartTimer(Tools::ToolMs(600000), L""); }); },
     [] { return ToolsNow().timer.phase == Tools::TimerState::Phase::Running && g_onIsland.kinds == std::vector{IslandKind::Idle, IslandKind::ToolLive}; }, [] { OnWindow([] { Tools::ResetTimer(); }); }, 0.7, 2.5, 15},
    {"Open menu", [] { OnWindow([] { OpenMenu({200, 200}, *CurrentSettings(), [](const Settings& s) { return ContextMenuItems(s, {}); }); }); }, [] { return g_menu.Open(); },
     [] { OnWindow([] { g_menu.CloseNow(MenuWindow::Keyboard::GiveBack); }); }, 0, 0, 40},
    {"Hidden by hand", [] { OnWindow([] { g_store.view.manuallyHidden = true; }); }, [] { return !Shows() && g_store.view.manuallyHidden; }, [] { OnWindow([] { g_store.view.manuallyHidden = false; }); }, 0, 0, 1},
    {"Behind a full-screen app", [] {
        g_game.emplace(RECT{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)});
        InFront(g_game->window);
    }, [] { return !Shows() && OutOfSight(); }, [] { InFront(nullptr), g_game.reset(); }, 0, 0, 1},
};
void StaysQuiet(int which, bool says = false) {
    const Quiet& quiet = kQuiet[which];
    NextMinuteIn(60);
    static bool (*s_ask)();
    static bool s_there;
    const auto there = [](bool (*ask)()) { return s_ask = ask, OnWindowQuietly([] { s_there = s_ask(); }), s_there; };
    PointAway();
    OnWindow([] { GoToTab(Tab::Clock); });
    CHECK(Settles() && there(ShowsTheClock));   // nothing is left of the one before
    quiet.begin();
    Sleep(5000);   // the page dots go
    CHECK(Settles());   // and whatever else still moved
    CHECK(there(quiet.there));
    constexpr double kSeconds = 4.0;
    const uint64_t before = g_wakes;
    const double from = NowSeconds();
    const int drawn = Frames(kSeconds);
    const double took = NowSeconds() - from, frames = drawn / took, wakes = static_cast<double>(g_wakes - before) / took;
    CHECK(there(quiet.there));
    const bool well = frames >= quiet.least && frames <= quiet.frames && wakes <= quiet.wakes;
    if (says || !well) std::printf("%-32s %5.1f frames/s %6.1f wakes/s\n", quiet.name, frames, wakes);
    std::fflush(stdout);
    CHECK(well);
    quiet.end();
    CHECK(Within(3.0, [&] { return there(ShowsTheClock); }));
	CHECK(Settles());
}
bool IsOpen() {
    static bool s_open;
    OnWindowQuietly([] { s_open = g_store.view.open && g_pillClientRect.bottom - g_pillClientRect.top > 150.0f; });
    return s_open;
}
void AnswerTheTimer() { OnWindow([] { ToolsNow().alerts.clear(), PublishState(); }); }
void ANotification(const wchar_t* title) {
    PostEvent(Alerts::NotificationsArrived{{{.active = true, .app = L"Messages", .aumid = L"Messages", .title = title, .body = L"See you at six?"}}});
}

void WithNobodyThereItDimsThenHides() {
    PointAway();
    IdleAt(30, 60);
    CHECK(Settles() && Shows() && Opacity() == 1.0f);
    const float rest = LookAtPill().W();
    LastUsed(31);
    CHECK(GoesDim() && Settles() && Shows() && Frames(1.0) == 0);
    Change([](Settings& s) { s.idleOpacity = 0.8f; });    // chosen while it is dimmed, it goes there
    CHECK(Within(1.0, [] { return Opacity() == 0.8f; }));
    Change([](Settings& s) { s.idleOpacity = Settings{}.idleOpacity; });
    CHECK(GoesDim());
    LastUsed(0);
    CHECK(GoesBright() && Shows());
    LastUsed(31);
    CHECK(GoesDim());
    LastUsed(61);
    CHECK(Hides() && Frames(1.0) == 0);
    LastUsed(0);
    CHECK(ComesUp() && Opacity() == 1.0f && Settles() && std::fabs(LookAtPill().W() - rest) < 1.0f);
    // Somebody is back while it shrinks: it grows again, and never goes.
    LastUsed(61);
    Sleep(90);
    LastUsed(0);
    bool stayed = true;
    for (int i = 0; i < 40; ++i, Sleep(10)) stayed &= Shows();
    CHECK(stayed && GoesBright() && Settles() && std::fabs(LookAtPill().W() - rest) < 1.0f);
    // Due together, it only hides.
    IdleAt(30, 30);
    CHECK(Settles());
    LastUsed(31);
    float faintest = 1.0f;
    CHECK(Within(3.0, [&] { faintest = std::min(faintest, Opacity()); return !Shows(); }) && faintest == 1.0f);
    // Turned off meanwhile, it comes back.
    Change([](Settings& s) { s.idleHideSec = 0, s.idleDimSec = 0; });
    CHECK(ComesUp());
    LastUsed(100000);
    CHECK(Settles() && Shows() && Opacity() == 1.0f);
    // Without animations, it is simply gone and there again.
    g_reduceMotion = true;
    IdleAt(0, 30);
    LastUsed(31);
    CHECK(Within(0.5, [] { return !Shows(); }));
    LastUsed(0);
    CHECK(ComesUp());
    g_reduceMotion = false;
}

// Every kind comes up, bright, and leaves again. What waits for an answer stays until it has one.
void AlertsComeUpWithNobodyThere() {
    PointAway();
    Change([](Settings& s) { s.capsLock = s.batteryAlerts = s.outputPill = s.bluetoothAlerts = s.notificationBanners = true; });
    PostEvent(Alerts::AlertTimesSet{{.quick = 1.5}});
    const auto alerts = [](int i) {
        if (i == 0) PostEvent(Alerts::LockKeyPressed{true});
        if (i == 1) PostEvent(Alerts::BatteryAlertRaised{Alerts::BatteryAlertKind::BatteryLow, L"20% Battery", L"Click for battery settings", 20});
        if (i == 2) PostEvent(Alerts::StatusRaised{Alerts::StatusKind::Bluetooth, L"Connected", L"Headphones"});
        if (i == 3) PostEvent(Alerts::OutputChanged{L"Speakers"});
        if (i == 4) ANotification(L"Alex");
        if (i == 5) OnWindow([] { Tools::StartTimer(Tools::ToolMs(300), L""); });
    };
    const auto answer = [] { PostEvent(Alerts::AlertsDismissed{}); AnswerTheTimer(); };
    for (const bool hides : {false, true}) {
        IdleAt(hides ? 0 : 30, hides ? 30 : 0);
        LastUsed(31);
        CHECK(hides ? Hides() : GoesDim());
        for (int i = 0; i < 6; ++i) {
            alerts(i);
            CHECK(Within(1.5, [] { return Shows() && Opacity() == 1.0f; }));
            if (i == 5) {
                Sleep(1500);
                CHECK(Shows() && Opacity() == 1.0f);
            }
            if (i == 0) CHECK(Within(4.0, [&] { return hides ? !Shows() : Opacity() == Settings{}.idleOpacity; }));   // by itself
            answer();
            CHECK(hides ? Hides() : GoesDim());
        }
        // One after the other, and somebody comes back while one is up.
        alerts(1), alerts(4);
        CHECK(ComesUp());
        LastUsed(0);
        Sleep(300);
        answer();
        Sleep(700);
        CHECK(Shows() && Opacity() == 1.0f);
    }
    Change([](Settings& s) { s.batteryAlerts = s.outputPill = false; });
    CHECK(Settles());
}

// Music, also a new song, isn't somebody who is there. Nor is a timer that runs.
void MusicPlaysOnWithNobodyThere() {
    PointAway();
    Change([](Settings& s) { s.mediaAutoExpand = true; });
    PlaySong(L"A Song", true);
    OnWindow([] { Tools::ToggleStopwatch(); });
    Sleep(1500);
    IdleAt(30, 60);
    LastUsed(31);
    CHECK(GoesDim() && Frames(0.5) > 5 && Shows());   // the waveform goes on
    PlaySong(L"Another Song", true);
    Sleep(500);
    CHECK(Opacity() == Settings{}.idleOpacity);
    LastUsed(61);
    CHECK(Hides() && Frames(0.7) == 0 && !g_audioCaptureNeeded);
    PlaySong(L"A Third Song", true);
    CHECK(StaysAway(1.0) && Frames(0.5) == 0);
    PlaySong(L"A Third Song", false);
    CHECK(StaysAway(0.5));
    PlaySong(L"A Third Song", true);
    OnWindow([] { Tools::StartTimer(Tools::ToolMs(900), L""); });
    CHECK(StaysAway(0.4) && Within(2.0, Shows));      // only once it rings
    AnswerTheTimer();
    CHECK(Hides());
    LastUsed(0);
    CHECK(ComesUp() && Within(1.0, [] { return g_audioCaptureNeeded.load(); }) && Frames(0.5) > 5);
    static bool s_beside;
    CHECK(Within(6.0, [] { OnWindow([] { s_beside = g_onIsland.kinds.size() == 2; }); return s_beside; }));   // once the new song has closed again
    OnWindow([] { Tools::ClearStopwatch(); });
    PlaySong(L"A Third Song", false);
    CHECK(Settles());
}

// The pointer was left on the open island, which may still be read: it neither dims nor hides. Closed, it hides, wherever the pointer is.
void ThePointerWasLeftOnIt() {
    const auto staysOpen = [] { return !Within(1.5, [] { return !Shows() || !IsOpen() || Opacity() != 1.0f; }); };
    static POINT s_on;
    const auto pointBack = [] { OnWindow([] { g_pretendPointer = s_on; }); };
    static bool s_up;
    const auto up = [] { OnWindowQuietly([] { s_up = Shows() && g_onIsland.kinds.front() == IslandKind::Notification; }); return s_up; };
    PointAway();
    Change([](Settings& s) { s.usbAlerts = true; });
    IdleAt(15, 30);
    CHECK(Settles());
    PointAtTheIsland();
    OnWindow([] { s_on = *g_pretendPointer; });
    CHECK(Within(3.0, IsOpen) && Settles());
    LastUsed(31);
    CHECK(staysOpen());
    ANotification(L"Alex");
    CHECK(!Within(0.5, up) && staysOpen());
    PointAway();                                       // closed, it hides, and what waited for that comes up first
    CHECK(Within(4.0, up));
    PostEvent(Alerts::AlertsDismissed{});
    CHECK(Hides());
    // An alert passes, though the pointer is where it comes up.
    pointBack();
    PostEvent(Alerts::AlertTimesSet{{.quick = 1.5}});
    PostEvent(Alerts::StatusRaised{Alerts::StatusKind::Usb, L"Connected", L"Card Reader"});
    CHECK(ComesUp() && !Within(0.8, IsOpen) && Hides());
    LastUsed(0);
    CHECK(ComesUp() && Within(3.0, IsOpen));           // somebody is back, with the pointer on it
    PointAway();
    CHECK(Within(3.0, [] { return !IsOpen(); }) && Settles());
    // It only opens with a click: the pointer on it says nothing.
    Change([](Settings& s) { s.expandOnHover = false; });
    pointBack();
    Sleep(500);
    CHECK(!IsOpen());
    LastUsed(31);
    CHECK(Hides());
    LastUsed(0);
    CHECK(ComesUp() && Settles());                     // a click counts once the pointer does
    OnWindow([] { g_store.view.clickExpanded = true; });
    CHECK(Within(3.0, IsOpen));
    LastUsed(31);
    CHECK(staysOpen());
    PointAway();
    CHECK(Hides());
    // Kept open, it is the same: it goes only once the pointer has.
    LastUsed(0);
    Pin(true);
    CHECK(ComesUp() && Within(3.0, IsOpen));
    pointBack();
    Sleep(500);
    LastUsed(31);
    CHECK(staysOpen());
    PointAway();
    LastUsed(16);
    CHECK(GoesDim() && IsOpen());
    pointBack();
    CHECK(GoesBright() && staysOpen());
    PointAway();
    LastUsed(31);
    CHECK(Hides());
    LastUsed(0);
    Pin(false);
    CHECK(ComesUp() && Within(3.0, [] { return !IsOpen(); }) && Settles());
    Change([](Settings& s) { s.expandOnHover = true; });
}

void KeptOpenItHidesAndComesBackOpen() {
    PointAway();
    Pin(true);
    IdleAt(30, 60);
    CHECK(Within(3.0, IsOpen));
    LastUsed(31);
    CHECK(GoesDim() && IsOpen());
    LastUsed(61);
    CHECK(Hides());
    ANotification(L"Alex");
    CHECK(ComesUp() && Opacity() == 1.0f);
    PostEvent(Alerts::AlertsDismissed{});
    CHECK(Hides());
    LastUsed(0);
    CHECK(ComesUp() && Within(3.0, IsOpen) && Opacity() == 1.0f);
    Pin(false);
    CHECK(Within(3.0, [] { return !IsOpen(); }) && Settles());
    // A menu that was left open goes along.
    OnWindow([] { OpenMenu({200, 200}, *CurrentSettings(), [](const Settings& s) { return ContextMenuItems(s, {}); }); });
    static bool s_menu;
    const auto menu = [] { OnWindow([] { s_menu = g_menu.Open(); }); return s_menu; };
    CHECK(Within(1.0, menu));
    LastUsed(61);
    CHECK(Hides() && !menu());
    LastUsed(0);
    CHECK(ComesUp());
    // What is being typed isn't taken away.
    OnWindow([] { IslandKeys::pretend = IslandKeys::active = true, g_store.keys.browsing = true; });
    LastUsed(61);
    Sleep(1200);
    CHECK(Shows() && Opacity() == Settings{}.idleOpacity);
    OnWindow([] { IslandKeys::Release(), IslandKeys::pretend = false; });
    LastUsed(0);
    CHECK(GoesBright() && Settles());
}

void IdleAndAFullScreenApp() {
    PointAway();
    PostEvent(Alerts::AlertTimesSet{{.quick = 1.0}});
    Change([](Settings& s) { s.capsLock = s.batteryAlerts = true; });
    IdleAt(0, 30);
    CHECK(Settles());
    LastUsed(31);
    CHECK(Hides());
    g_shown = 0;
    const HWINEVENTHOOK watch = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr, CountShown, GetCurrentProcessId(), 0, WINEVENT_OUTOFCONTEXT);
    const auto shown = [] { for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&m); return g_shown; };
    {
        // An app goes full screen meanwhile, as a game that is played with a controller.
        const AnotherAppsWindow game({0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)});
        CHECK(game.window);
        g_pretendFront = game.window;
        LookAgain(kFrontWindow);
        PostEvent(Alerts::LockKeyPressed{true});
        CHECK(StaysAway(0.8));                         // that one doesn't show over it
        LastUsed(0);
        CHECK(StaysAway(0.8) && shown() == 0);         // back, but the app is still there: not for a moment
        LastUsed(31);
        PostEvent(Alerts::BatteryAlertRaised{Alerts::BatteryAlertKind::BatteryLow, L"20% Battery", L"Click for battery settings", 20});
        CHECK(ComesUp());
        PostEvent(Alerts::AlertsDismissed{});
        CHECK(Hides());
        shown(), g_shown = 0;
        g_pretendFront = nullptr;
    }
    LookAgain(kFrontWindow);
    CHECK(StaysAway(6.0) && shown() == 0);             // it ends with nobody there
    UnhookWinEvent(watch);
    LastUsed(0);
    CHECK(ComesUp() && Settles());
    Change([](Settings& s) { s.batteryAlerts = false; });
}

// The display goes off and comes back, the shortcut, and what the test menu begins.
void IdleAndTheOtherWaysToHide() {
    PointAway();
    IdleAt(0, 30);
    CHECK(Settles());
    LastUsed(31);
    CHECK(Hides());
    TurnScreen(0);
    Sleep(200);
    OnWindow([] { Tools::StartTimer(Tools::ToolMs(300), L""); });
    Sleep(700);
    TurnScreen(1);
    CHECK(ComesUp());
    AnswerTheTimer();
    CHECK(Hides());
    LastUsed(0);
    CHECK(ComesUp() && Settles());
    // The shortcut brings it back instead of hiding it for good: pressing it is a sign of somebody.
    LastUsed(31);
    CHECK(Hides());
    OnWindow([] { g_pretendInput = GetTickCount(), HideOrShow(); });
    Sleep(300);
    CHECK(Shows());
    OnWindow([] { HideOrShow(); });
    CHECK(Hides());
    LastUsed(31);
    CHECK(StaysAway(0.5));
    OnWindow([] { g_pretendInput = GetTickCount(), HideOrShow(); });
    CHECK(ComesUp() && Settles());

    static bool s_enabled;
    const auto enter = [] { OnWindow([] { const MenuItem item = EnterIdleItem(*CurrentSettings()); if ((s_enabled = item.enabled)) item.run(); }); return s_enabled; };
    IdleAt(15, 17);
    PointAway();
    CHECK(enter() && GoesDim() && Shows());
    OnWindow([] { g_pretendInput = GetTickCount(); });   // the mouse still moves from the click
    Sleep(200);
    CHECK(Opacity() == Settings{}.idleOpacity);
    CHECK(Hides());                                      // the time ran on
    Sleep(500);
    LastUsed(1);
    CHECK(ComesUp() && Opacity() == 1.0f);
    IdleAt(0, 0);
    CHECK(!enter() && Settles());
}

// The shortcut: it is seen to shrink away, whatever it shows and wherever the pointer is, and to grow again.
void HiddenByHandItShrinksAway() {
    static POINT s_on;
    const auto press = [] { OnWindow([] { HideOrShow(); }); };
    // Whether it was seen at several sizes on its way out.
    const auto shrinks = [&] {
        const float from = LookAtPill().W();
        float last = from;
        int steps = 0;
        press();
        const bool gone = Within(2.0, [&] {
            const float now = LookAtPill().W();
            if (Shows() && now > 1.0f && now < last - 1.0f) ++steps, last = now;
            return !Shows();
        });
        return gone && steps >= 3;
    };
    PointAway();
    CHECK(Settles());
    const float rest = LookAtPill().W();
    CHECK(shrinks() && Frames(0.5) == 0);
    press();
    CHECK(ComesUp() && Settles() && std::fabs(LookAtPill().W() - rest) < 1.0f);
    // Pressed again halfway, it grows again and never goes.
    press();
    Sleep(90);
    press();
    bool stayed = true;
    for (int i = 0; i < 40; ++i, Sleep(10)) stayed &= Shows();
    CHECK(stayed && Settles() && std::fabs(LookAtPill().W() - rest) < 1.0f);
    // Open under the pointer, it goes as well, and opens again since the pointer is still there.
    PointAtTheIsland();
    OnWindow([] { s_on = *g_pretendPointer; });
    CHECK(Within(3.0, IsOpen) && Settles() && shrinks());
    CHECK(StaysAway(0.5));
    press();
    CHECK(ComesUp() && Within(3.0, IsOpen));
    PointAway();
    // Kept open, with its menu up.
    Pin(true);
    CHECK(Within(3.0, IsOpen) && Settles());
    OnWindow([] { OpenMenu({200, 200}, *CurrentSettings(), [](const Settings& s) { return ContextMenuItems(s, {}); }); });
    static bool s_menu;
    CHECK(shrinks());
    OnWindow([] { s_menu = g_menu.Open(); });
    CHECK(!s_menu);
    // What comes up meanwhile, and on its way out, waits.
    ANotification(L"Alex");
    CHECK(StaysAway(0.5));
    press();
    CHECK(ComesUp());
    PostEvent(Alerts::AlertsDismissed{});
    CHECK(Within(3.0, IsOpen));
    Pin(false);
    CHECK(Within(3.0, [] { return !IsOpen(); }) && Settles());
    press();
    ANotification(L"Alex");
    CHECK(Hides() && StaysAway(0.5));
    PostEvent(Alerts::AlertsDismissed{});
    press();
    CHECK(ComesUp() && Settles());
    // Without animations, it is simply gone.
    g_reduceMotion = true;
    press();
    CHECK(Within(0.3, [] { return !Shows(); }));
    press();
    CHECK(ComesUp());
    g_reduceMotion = false;
    CHECK(Settles());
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
        return 2;
    }
    g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_pretendTime = TestTime;
    NextMinuteIn(60);
    RenderCore::driver = D3D_DRIVER_TYPE_WARP;
    Tools::g_ui.loaded = true;
    Devices::g_toggles.refreshing = true;   // not this PC's radios
    Tools::ShortcutKeys::pretend = true;
    Change([](Settings& s) { s.toolSound = s.batteryAlerts = s.outputPill = s.weather = false; s.position = Position::BottomLeft; });   // away from the pointer
    Change([](Settings& s) { s.clockFollowSystem = false, s.use24HourClock = true; });   // as wide at 13:00 as at 12:59, which many of them measure
    const wchar_t* part = wcsstr(GetCommandLineW(), L"--part=");
    const bool wakes = wcsstr(GetCommandLineW(), L"--wakes") != nullptr;
    if (!wakes && (!part || _wtoi(part + 7) == 0)) ItWaitsForTheGraphics();
    const HANDLE loop = g_loop = CreateThread(nullptr, 0, Loop, nullptr, 0, nullptr);
    for (int i = 0; i < 1000 && !g_hwnd && WaitForSingleObject(loop, 10) == WAIT_TIMEOUT; ++i) {}
    if (!g_hwnd) {
        std::printf("loop tests skipped: can't draw here\n");
        return 2;
    }
    CHECK(Settles());
    // Each in a run of its own (see PARTS in build.py), since they mostly wait.
    constexpr void (*kParts[])() = {AStillIslandDrawsNothing, APausedPlayerDrawsNothing, AnAlertComesAndGoes, CapsLockStaysOutOfGames,
                                    HiddenItSleepsAndATimerStillRings, [] { ShowLyricsKeepsItOpenForAWhile(true); }, TwoQuickChangesAreTwoFrames,
                                    WhatBelongsAboveStaysThere, AnotherAppsWindowDoesNot, AnAlertComesUpOverAFullScreenApp, ClosingWithTheShortcutStaysOverAFullScreenApp, DoNotDisturbLeavesTheHidingAlone, DoNotDisturbIsNoNewsOnARevealedIsland, ASnipIsNoNewsOfDoNotDisturb, TheGraphicsCanBeMadeAgain, ADragKeepsItOpen, AClickOnAnAlertOpensItsPage, PointingAtCapsLockOpensTheIsland, TabTakesTheKeyboardAfterAClick, EscGoesBackAfterAClick,
                                    ALongTitleScrollsGently, ALongLyricLineSlidesGently, TheSmallWaveformIsCheap, OnlyWhatShowsTicks, WithoutASwapChainItWaits, ModesAreNoticed, ItShrinksAwayToMoveToAnotherScreen, TheClockComesToAPausedSong, WithTheScreenOffItSleeps, FollowingThePointerItGoesAlong,
                                    AStopwatchTicksOnTime, SecondsTickOnTime, [] { ShowLyricsKeepsItOpenForAWhile(false); }, ItComesBackOnAFreeScreen, AnOpenTimerTicksUntilItIsPaused, TheStopwatchStaysBesideAnAlert,
                                    WhatRangWithTheScreenOffShowsAfterward, BesideTheIslandClicksGoThrough, AClickBeforeItOpensCounts,
                                    TheFirstPositionsOnScreen<1>, TheLastPositionOnScreen<1>, TheFirstPositionsOnScreen<2>, TheLastPositionOnScreen<2>, TheFirstPositionsOnScreen<3>, TheLastPositionOnScreen<3>, PositionsAcrossScreens,
                                    AnOffsetGlides<Position::TopCenter>, AnOffsetGlides<Position::TopLeft>, AnOffsetGlides<Position::TopRight>, AnOffsetGlides<Position::BottomCenter>, AnOffsetGlides<Position::BottomLeft>, AnOffsetGlides<Position::BottomRight>,
                                    APositionCanBeTakenBack, ItMakesWayForTheRecordingBar, AtTheTopItStaysBehindTheRecordingBar, AtTheBottomItStaysBehindTheRecordingBar, BackInTheMiddleItGrowsBelowTheRecordingBar, PositionsChangeWhateverItShows,
                                    WithNobodyThereItDimsThenHides, AlertsComeUpWithNobodyThere, MusicPlaysOnWithNobodyThere, ThePointerWasLeftOnIt, KeptOpenItHidesAndComesBackOpen, IdleAndAFullScreenApp, IdleAndTheOtherWaysToHide, HiddenByHandItShrinksAway,
                                    [] { TheClocksMenuOpensThePages(true); }, [] { TheClocksMenuOpensThePages(false); }, PausedAlertsStayAway, TheTogglesLookAgain, ATimerRingsWithoutTheGraphics,
                                    [] { AnOpenMenuLetsTheLoopSleep(59); }, [] { AnOpenMenuLetsTheLoopSleep(60); }, PinnedOverAFullScreenAppItTakesTheWheel,
                                    [] { StaysQuiet(0); }, [] { StaysQuiet(1); }, [] { StaysQuiet(2); }, [] { StaysQuiet(3); }, [] { StaysQuiet(4); }, [] { StaysQuiet(5); }, [] { StaysQuiet(6); }, [] { StaysQuiet(7); }, DoNotDisturbIsNoNewsWithAutoHideOff, TheShortcutHidesAPinnedIslandOverAFullScreenApp, DoNotDisturbIsNoNewsAfterAnotherAlert, ASlowFrameKeepsTheMinute, TheBatteryRunsLowOutOfSight, ABatteryAlertDoesNotWaitForTheFullScreenApp, AFullScreenAppTakesTheKeyboardBack, CapsLockStaysBesideATimerAlert};
    static_assert(std::size(kQuiet) == 8);   // all of them are above
    for (int i = 0; wakes && i < static_cast<int>(std::size(kQuiet)); ++i) StaysQuiet(i, true);
    for (int i = 0; i < static_cast<int>(std::size(kParts)); ++i) {
        if (!wakes && (!part || _wtoi(part + 7) == i)) NextMinuteIn(60), kParts[i]();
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
