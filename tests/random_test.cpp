// Uses the island without any plan: clicks, drags, the wheel, keys, menus, alerts, songs, weather and settings, in an order drawn
// by lot, on the island's own loop. It must not break, and must come to rest afterward. The compiler's checks for bad indexes and
// arithmetic are on (CHECKED in build/build.py). --seed= gives the same order again; the moments differ a little each time.
int g_failures = 0;
std::string g_last[24];   // the latest things done, for when it breaks
int g_done = 0;
void Say(std::string what) { g_last[g_done++ % std::size(g_last)] = std::move(what); }
void SayTheLast() {
    for (int i = std::max(0, g_done - static_cast<int>(std::size(g_last))); i < g_done; ++i) std::printf("    %d: %s\n", i, g_last[i % std::size(g_last)].c_str());
    std::fflush(stdout);
}
#define CHECK(cond) \
    do { if (!(cond)) { ++g_failures; std::printf("  FAILED %s:%d  %s\n", __func__, __LINE__, #cond); SayTheLast(); } } while (0)

uint64_t g_dice = 0;
int Any(int from, int to) {
    g_dice = g_dice * 6364136223846793005u + 1442695040888963407u;
    return to <= from ? from : from + static_cast<int>((g_dice >> 33) % static_cast<uint64_t>(to - from + 1));
}
bool Chance(int percent) { return Any(1, 100) <= percent; }
template <class T> T OneOfThese(std::initializer_list<T> all) { return all.begin()[Any(0, static_cast<int>(all.size()) - 1)]; }

HDESK g_desk = nullptr;
LRESULT CALLBACK TestWndProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
    if (msg != WM_APP + 99) return OverlayWndProc(hwnd, msg, w, l);
    (*reinterpret_cast<const std::function<void()>*>(l))();
    RequestFrame();
    return 0;
}
void OnWindow(const std::function<void()>& what) {
    if (!SendMessageTimeoutW(g_hwnd, WM_APP + 99, 0, reinterpret_cast<LPARAM>(&what), SMTO_NORMAL, 10000, nullptr)) {
        std::printf("  FAILED the island hangs\n");
        SayTheLast();
        TerminateProcess(GetCurrentProcess(), 1);
    }
}
DWORD WINAPI Loop(void*) {
    g_windowThread = GetCurrentThreadId();
    SetThreadDesktop(g_desk);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    BYTE noKeys[256] = {};
    SetKeyboardState(noKeys);
    WNDCLASSW wc{};
    wc.lpfnWndProc = TestWndProc;
    wc.lpszClassName = L"IslandRandom";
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

// Names and numbers as they shouldn't be, too.
std::wstring Words() {
    return OneOfThese<std::wstring>({L"", L"A Song", L" ", L"A title that is much too long for the room there is beside the cover of the open player", L"\U0001F3B5\U0001F468\u200D\U0001F469\u200D\U0001F467",
                                     L"\u05E9\u05DC\u05D5\u05DD \u05E2\u05D5\u05DC\u05DD", L"\xD83D", L"line\nbreak\ttab", L"\u4F60\u597D\u4E16\u754C", std::wstring(3000, L'W')});
}
PixelsRef Picture() {
    if (Chance(30)) return {};
    BitmapPixels p{.width = OneOfThese({1u, 16u, 300u}), .height = OneOfThese({1u, 16u, 200u})};
    p.bgra.assign(static_cast<size_t>(p.width) * p.height * 4, static_cast<uint8_t>(Any(0, 255)));
    p.generation = ++g_artGenerationCounter;
    p.colors = SampleCoverColors(p);
    return PixelsRef(std::move(p));
}
void ASong() {
    Say("a song");
    Media::Polled poll;
    Media::State& m = poll.media;
    m.available = Chance(85), m.playing.reported = Chance(70);
    m.title = Words(), m.artist = Words(), m.albumTitle = Words(), m.sourceAppUserModelId = Words(), m.sourceName = Words(), m.sourceTitle = Words();
    m.art = Picture(), m.sourceIcon = Picture();
    m.artGeneration = static_cast<uint64_t>(Any(0, 5)), m.sourceIconGeneration = static_cast<uint64_t>(Any(0, 5));
    m.endTicks = OneOfThese<int64_t>({0, 1, 2000000000, -5, INT64_MAX / 2});
    m.positionTicks = OneOfThese<int64_t>({0, 1000000000, -1, 3000000000});
    m.rate = OneOfThese({1.0, 0.0, 2.0});
    m.shuffleSupported = Chance(50), m.repeatSupported = Chance(50), m.seekSupported = Chance(70);
    if (Chance(50)) {
        std::vector<Media::SourceInfo> sources(static_cast<size_t>(Any(0, 7)));
        for (size_t i = 0; i < sources.size(); ++i) sources[i] = {std::format(L"app{}", i), Words(), L"A", Chance(50), Picture()};
        poll.sources = sources;
    }
    poll.tick = static_cast<int64_t>(GetTickCount64());
    const std::wstring title = m.title, artist = m.artist;
    PostEvent(std::move(poll));
    if (Chance(60)) {
        Lyrics::State found{.hasData = Chance(90), .synced = Chance(70), .fetching = Chance(10), .instrumental = Chance(10), .matchedTitle = title, .matchedArtist = artist};
        std::vector<Lyrics::LyricsLine> lines(static_cast<size_t>(OneOfThese({0, 1, 8, 400})));
        int64_t at = 0;
        for (Lyrics::LyricsLine& line : lines) {
            line.text = Words(), line.timeMs = found.synced ? at : -1;
            at += Any(0, 9000);
            line.endMs = Chance(50) ? line.timeMs + Any(0, 9000) : -1;
            if (found.synced && Chance(50)) for (uint32_t w = 0; w < 4; ++w) line.words.push_back({w * 2, line.timeMs + w * 300});
        }
        found.lines = Lyrics::LyricsLines(std::move(lines));
        PostEvent(Lyrics::LyricsChanged{std::move(found)});
    }
}
void SomeWeather() {
    Say("weather");
    Weather::Snapshot w;
    w.hasData = Chance(85), w.requestFailed = Chance(20);
    w.temperature = {OneOfThese({0.0f, -40.0f, 53.0f, 21.4f}), OneOfThese({NAN, 128.0f})}, w.feelsLike = {OneOfThese({NAN, 19.0f, -60.0f})};
    w.weatherCode = OneOfThese({0, 2, 45, 63, 75, 95, -7}), w.city = Words();
    w.lastUpdated = NowSeconds() - OneOfThese({0.0, 1800.0, 3599.5, 90000.0});
    w.windKmph = OneOfThese({-1.0, 0.0, 12.0, 220.0}), w.gustKmph = OneOfThese({-1.0, 30.0}), w.humidityPct = OneOfThese({-1.0, 0.0, 100.0});
    w.windFromDeg = OneOfThese({-1.0, 0.0, 359.9}), w.visibilityKm = OneOfThese({-1.0, 0.0, 10.0}), w.precipMm = OneOfThese({-1.0, 0.0, 4.4});
    w.uvIndex = OneOfThese({-1.0, 0.0, 14.0}), w.pressureHpa = OneOfThese({-1.0, 1013.0});
    for (Weather::SunTimes& sun : w.sun) sun = {OneOfThese({-1, 360}), OneOfThese({-1, 1200})};
    w.utcOffsetMin = OneOfThese({INT_MIN, 0, 840, -720}), w.day = OneOfThese<int64_t>({-1, 155000});
    w.dayCount = Any(0, 3), w.unknownPlace = Chance(30), w.checking = Chance(30);
    for (Weather::Day& day : w.days) day = {{OneOfThese({NAN, 25.0f})}, {OneOfThese({NAN, 25.0f, 12.0f})}, 116, Any(-1, 100)};
    w.hourCount = Any(0, 6);
    for (int i = 0; i < w.hourCount; ++i) {
        w.hours[static_cast<size_t>(i)] = {.minutes = 180 * (i + Any(0, 6)), .code = OneOfThese({0, 63, 75}), .temp = {OneOfThese({NAN, 20.0f, 5.0f})}, .chanceRain = OneOfThese({-1, 0, 100}),
                                          .precipMm = OneOfThese({-1.0, 0.0, 30.0}), .windKmph = OneOfThese({-1.0, 9.0}), .uvIndex = OneOfThese({-1.0, 3.0})};
    }
    PostEvent(Weather::Fetched{CurrentState()->weather->revision, w});
}
void AnAlert() {
    using enum Alerts::StatusKind;
    using enum Alerts::BatteryAlertKind;
    const int which = Any(0, 8);
    Say(std::format("alert {}", which));
    switch (which) {
        case 0: PostEvent(Alerts::LockKeyPressed{Chance(50), Chance(50) ? Alerts::LockKey::Num : Alerts::LockKey::Caps}); break;
        case 1: PostEvent(Alerts::OutputChanged{Words()}); break;
        case 2:
            if (Chance(50)) PostEvent(Alerts::BatteryAlertRaised{OneOfThese({BatteryLow, LowPower, Charging, Charged}), Words(), Words(), OneOfThese({-1, 0, 7, 100})});
            else PostEvent(Alerts::StatusRaised{OneOfThese({Bluetooth, Usb, DoNotDisturb, Airplane}), Words(), Words(), Chance(50)});
            break;
        case 3: {
            Alerts::NotificationsArrived e;
            for (int i = Any(1, 5); i > 0; --i) e.items.push_back({.active = true, .app = Words(), .aumid = Words(), .title = Words(), .body = Words(), .icon = Picture(), .arrivedAt = NowSeconds()});
            PostEvent(std::move(e));
            break;
        }
        case 4: PostEvent(Alerts::AlertsDismissed{}); break;
        case 5: PostEvent(Alerts::BatteryRead{{OneOfThese({-1, 0, 50, 100}), Chance(50), Chance(50)}}); break;
        case 6: PostEvent(Alerts::AlertDismissed{Alerts::AlertKind::Notification, CurrentState()->alerts->notification.revision}); break;
        case 7: PostEvent(Alerts::AlertTimesSet{{OneOfThese({0.3, 3.5}), OneOfThese({0.5, 6.0})}}); break;
        case 8: PostEvent(Alerts::AlertsPaused{OneOfThese({0.0, NowSeconds() + 0.2, NowSeconds() + 1.0})}); break;
    }
}
void ATool() {
    using namespace Tools;
    const int which = Any(0, 12);
    Say(std::format("tool {}", which));
    OnWindow([&] {
        std::vector<Reminder> list;
        switch (which) {
            case 0: Do(TimerStarted{ToolMs(OneOfThese({1, 700, 90000, 359999000})), Words()}); break;
            case 1: Do(TimerToggled{}); break;
            case 2: Do(TimerExtended{ToolMs(60000)}); break;
            case 3: Do(TimerCanceled{}); break;
            case 4: Do(StopwatchToggled{}); break;
            case 5: for (int i = Any(1, 40); i > 0; --i) Do(StopwatchLapped{}); break;
            case 6: Do(ReminderSaved{0, UnixNowSeconds() + OneOfThese({-5, 0, 1, 90000, 40000000}), Words()}); break;
            case 7: Do(RemindersCleared{}); break;
            case 8: Do(RemindersBroughtBack{}); break;
            case 9: if (const auto& up = Latest().alerts; !up.empty()) Do(AlertAnswered{static_cast<Answer>(Any(0, 2)), 5, up[static_cast<size_t>(Any(0, static_cast<int>(up.size()) - 1))].id}); break;
            case 10: Do(AlertTried{Chance(50)}); break;
            case 11:
                for (int i = Any(0, 30); i > 0; --i) list.push_back({i, UnixNowSeconds() + 3600 * i, Words()});
                Do(RemindersLoaded{std::move(list)});
                break;
            case 12: if (const auto& have = Latest().reminders; !have.empty()) Do(ReminderTicked{have[static_cast<size_t>(Any(0, static_cast<int>(have.size()) - 1))].id}); break;
        }
    });
}
void TheComputer() {
    Say("readings");
    System::Readings r;
    r.valid = Chance(85);
    r.cpu = OneOfThese({0.0f, 100.0f, 33.0f}), r.gpu = OneOfThese({-1.0f, 50.0f}), r.mem = 60, r.disk = OneOfThese({0.0f, 100.0f}), r.net = 4;
    r.memTotalGB = OneOfThese({0.0, 32.0}), r.memUsedGB = 12, r.gpuTempC = OneOfThese({std::optional<float>(), std::optional(70.0f)}), r.battery = OneOfThese({-1, 0, 100}), r.batterySecondsLeft = OneOfThese({-1, 0, 90000});
    r.cpuName = Words(), r.gpuName = Words(), r.netDownBps = OneOfThese({0.0, 1e9});
    for (int i = Any(0, 80); i > 0; --i) r.past.push_back({NowSeconds() - i * 0.8, {}, 0.0f});
    PostEvent(System::Sampled{std::move(r)});
    Devices::DevicesRead d{.wifi = Any(-1, 1), .bluetooth = Any(-1, 1), .micMuted = Any(-1, 1), .wifiSignal = OneOfThese({-1, 0, 100}), .wifiName = Words(), .bluetoothName = Words()};
    for (int i = Any(0, 5); i > 0; --i) d.outputs.push_back({std::format(L"out{}", i), Words(), i == 1}), d.inputs.push_back({std::format(L"in{}", i), Words(), i == 1});
    PostEvent(std::move(d));
    PostEvent(VolumeReported{OneOfThese({L"out1", L"out2"}), OneOfThese({0.0f, 0.5f, 1.0f}), Chance(30)});
    PostEvent(Devices::BrightnessReported{OneOfThese({-1, 0, 50, 100})});
}
void ASetting() {
    Say("settings");
    {
        std::lock_guard lock(g_settingsMutex);
        auto next = std::make_shared<Settings>(*g_publishedSettings);
        Settings& s = *next;
        for (bool* on : {&s.expandOnHover, &s.clockFollowSystem, &s.use24HourClock, &s.amPmCollapsed, &s.amPmExpanded, &s.secondsCollapsed, &s.secondsExpanded, &s.mediaPillClock, &s.pillDateWhite, &s.dateFirst,
                         &s.media, &s.mediaAutoExpand, &s.keepPillTitle, &s.showTotalTime, &s.collapsedLyrics, &s.lyricsButton, &s.karaokeLyrics, &s.weather, &s.weatherInPill, &s.weatherRainNote,
                         &s.weatherFahrenheit, &s.weatherFeelsLike, &s.quickToggles, &s.controlCenter, &s.systemTab, &s.capsLock, &s.numLock, &s.outputPill, &s.alertsInFullscreen}) if (Chance(12)) *on = !*on;
        if (Chance(30)) s.position = OneOfThese({Position::TopCenter, Position::TopLeft, Position::TopRight, Position::BottomCenter, Position::BottomLeft, Position::BottomRight});
        if (Chance(20)) s.baseSizeScale = OneOfThese({0.75f, 1.0f, 2.0f});
        if (Chance(20)) s.fontFamily = OneOfThese<std::wstring>({L"", L"Georgia", L"No such font"});
        if (Chance(20)) s.batteryInPill = OneOfThese({PillBattery::Off, PillBattery::On, PillBattery::Charging});
        if (Chance(20)) s.dateInPill = OneOfThese({PillDate::Off, PillDate::Before, PillDate::After});
        if (Chance(20)) s.pillDateFormat = OneOfThese<std::wstring>({L"", L"M/d", L"''''d", std::wstring(200, L'd')});
        if (Chance(20)) s.dateFormat = OneOfThese<std::wstring>({L"", L"dddd", L"''''d", std::wstring(200, L'd')});
        if (Chance(20)) s.targetMonitor = Any(-1, 3), s.showOn = OneOfThese<std::wstring>({L"", L"primary", L"follow", L"pretend 1", L"gone"});
        if (Chance(20)) s.zones = Chance(50) ? std::vector<ZoneChoice>{} : FindZones(L"Tokyo, London, New York");
        if (Chance(20)) s.weatherPages = OneOfThese<std::vector<int>>({{0}, {2, 6}, {0, 1, 2, 3, 4, 5, 6, 7}});
        if (Chance(20)) s.systemPages = OneOfThese<std::vector<int>>({{1}, {5}, {0, 4}, {0, 2, 3, 5}, {0, 1, 2, 3, 4, 5}});
        if (Chance(20)) std::swap(s.tabOrder[static_cast<size_t>(Any(0, kTabCount - 1))], s.tabOrder[static_cast<size_t>(Any(0, kTabCount - 1))]);
        if (Chance(20)) s.offsetX = Any(-3000, 3000), s.offsetY = Any(-3000, 3000);
        if (Chance(20)) s.offsetX = s.offsetY = 0;
        if (Chance(30)) s.idleDimSec = OneOfThese({0, 15, 30}), s.idleHideSec = OneOfThese({0, 15, 30, 60}), s.idleOpacity = OneOfThese({0.2f, 0.5f, 0.8f});
        g_motionSpeed = s.motionSpeed = OneOfThese({0.7f, 1.0f, 1.5f});
        g_publishedSettings = std::move(next);
    }
    LookAgain(kEverything);
    RequestFrame();
}

// The pointer, mostly on something that can be clicked.
void ThePointer() {
    static POINT s_at;
    OnWindow([] {
        const auto& regions = g_store.hits.regions;
        const PillClientRect& pill = g_pillClientRect;
        if (!regions.empty() && Chance(75)) {
            const HitRegion& r = regions[static_cast<size_t>(Any(0, static_cast<int>(regions.size()) - 1))];
            CHECK(std::isfinite(r.l + r.t + r.r + r.b) && r.l <= r.r && r.t <= r.b);
            s_at = {static_cast<LONG>((r.l + r.r) * 0.5f), static_cast<LONG>((r.t + r.b) * 0.5f)};
        } else {
            s_at = {Any(static_cast<int>(pill.left) - 20, static_cast<int>(pill.right) + 20), Any(static_cast<int>(pill.top) - 20, static_cast<int>(pill.bottom) + 20)};
        }
        POINT screen = s_at;
        ClientToScreen(g_hwnd, &screen);
        g_pretendPointer = screen;
    });
    const LPARAM at = MAKELPARAM(s_at.x, s_at.y);
    const int which = Any(0, 9);
    Say(std::format("pointer {} at {},{}", which, s_at.x, s_at.y));
    const auto send = [](UINT msg, WPARAM w, LPARAM l) { SendMessageTimeoutW(g_hwnd, msg, w, l, SMTO_NORMAL, 5000, nullptr); };
    send(WM_MOUSEMOVE, 0, at);
    if (which < 5) {
        send(WM_LBUTTONDOWN, MK_LBUTTON, at);
        if (Chance(20)) Sleep(static_cast<DWORD>(Any(5, 60)));
        send(WM_LBUTTONUP, 0, at);
    } else if (which == 5) {
        send(WM_LBUTTONDOWN, MK_LBUTTON, at);
        for (int i = Any(1, 12), x = s_at.x, y = s_at.y; i > 0; --i) {
            x += Any(-40, 40), y += Any(-15, 15);
            send(WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x, y));
            Sleep(4);
            if (Chance(5)) AnAlert();
            if (i == 1) send(Chance(80) ? WM_LBUTTONUP : WM_CAPTURECHANGED, 0, MAKELPARAM(x, y));
        }
    } else if (which == 6) {
        POINT screen = s_at;
        ClientToScreen(g_hwnd, &screen);
        for (int i = Any(1, 6); i > 0; --i) send(Chance(80) ? WM_MOUSEWHEEL : WM_MOUSEHWHEEL, MAKEWPARAM(0, OneOfThese({120, -120, 30, -1200})), MAKELPARAM(screen.x, screen.y));
    } else if (which == 7) {
        send(WM_RBUTTONDOWN, MK_RBUTTON, at);
        send(WM_RBUTTONUP, 0, at);
    } else if (which == 8) {
        send(WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON1), at);
    } else {
        OnWindow([] { g_pretendPointer = POINT{-30000, -30000}; });
        send(WM_MOUSELEAVE, 0, 0);
    }
}
void AKey() {
    static const WPARAM keys[] = {VK_TAB, VK_RETURN, VK_SPACE, VK_ESCAPE, VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_BACK, VK_DELETE, VK_HOME, VK_END, VK_PRIOR, VK_NEXT, 'A', '7'};
    const WPARAM key = keys[Any(0, static_cast<int>(std::size(keys)) - 1)];
    const int which = Any(0, 5);
    Say(std::format("key {} way {}", key, which));
    OnWindow([&] {
        if (which == 0) OverlayWndProc(g_hwnd, WM_HOTKEY, static_cast<WPARAM>(OneOfThese<int>({ID_TAB_HOTKEY, ID_TAB_BACK_HOTKEY, ID_PAGE_UP_HOTKEY, ID_PAGE_DOWN_HOTKEY, ID_ESCAPE_HOTKEY, ID_SPACE_HOTKEY})), 0);
        else if (which == 1) OverlayWndProc(g_hwnd, WM_CHAR, static_cast<WPARAM>(OneOfThese<int>({'x', '9', 0xD83D, 0xDE00, 1, ' '})), 0);
        else OverlayWndProc(g_hwnd, WM_KEYDOWN, key, 0);
    });
}
void InTheMenu() {
    OnWindow([] {
        if (!g_menu.Open()) return;
        const HWND menu = FindWindowW(L"DynamicIslet.Menu", nullptr);   // this desktop has no other
        RECT box = {};
        CHECK(menu && GetClientRect(menu, &box) && box.right > 0 && box.bottom > 0);
        const LPARAM at = MAKELPARAM(Any(0, box.right), Any(0, box.bottom));
        const int which = Any(0, 4);
        Say(std::format("menu {}", which));
        SendMessageW(menu, WM_MOUSEMOVE, 0, at);
        if (which == 0) SendMessageW(menu, WM_LBUTTONDOWN, 0, at), SendMessageW(menu, WM_LBUTTONUP, 0, at);
        if (which == 1) SendMessageW(menu, WM_KEYDOWN, static_cast<WPARAM>(OneOfThese<int>({VK_DOWN, VK_UP, VK_LEFT, VK_RIGHT, VK_RETURN, VK_ESCAPE, VK_TAB})), 0);
    });
}
void TheIsland() {
    const int which = Any(0, 7);
    Say(std::format("island {}", which));
    OnWindow([&] {
        switch (which) {
            case 0: g_store.view.pinnedExpanded = Chance(60); break;
            case 1: g_store.view.clickExpanded = Chance(60); break;
            case 2: GoToTab(static_cast<Tab>(Any(0, kTabCount - 1))); break;
            case 3: Weather::mode = Any(0, 6); break;
            case 4: System::shown = Any(0, StatCount(*CurrentState()->system)); break;
            case 5: g_store.view.manuallyHidden = Chance(30); break;
            case 6: g_menuRenderer->recreateTarget_ = Chance(10); break;   // the graphics driver starts again
            case 7: g_pretendInput = GetTickCount() - static_cast<DWORD>(OneOfThese({0, 20000, 40000, 100000})); break;   // when somebody was last there
        }
    });
}

// Where it was, as places in the program: build it with -g for a debugger to name them.
extern "C" void(__cdecl* signal(int, void(__cdecl*)(int)))(int);   // <signal.h>; 22 is SIGABRT
[[noreturn]] void GiveUp(const char* why) {
    void* from[40];
    const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const int count = CaptureStackBackTrace(0, static_cast<DWORD>(std::size(from)), from, nullptr);
    std::printf("  FAILED it broke: %s\n    at", why);
    for (int i = 0; i < count; ++i) std::printf(" %llx", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(from[i]) - base));
    std::printf("\n");
    SayTheLast();
    TerminateProcess(GetCurrentProcess(), 1);
    std::abort();
}
LONG WINAPI Broke(EXCEPTION_POINTERS* what) {
    const auto at = reinterpret_cast<uintptr_t>(what->ExceptionRecord->ExceptionAddress) - reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    GiveUp(std::format("{:08X} at {:x}", static_cast<uint32_t>(what->ExceptionRecord->ExceptionCode), at).c_str());
}

int main() {
    SetUnhandledExceptionFilter(Broke);
    signal(22, [](int) { GiveUp("a check in the library, named above"); });
    const auto number = [](const wchar_t* name, int otherwise) {
        const wchar_t* at = wcsstr(GetCommandLineW(), name);
        return at ? _wtoi(at + wcslen(name)) : otherwise;
    };
    const int seed = number(L"--seed=", 100 + number(L"--part=", 0)), seconds = number(L"--seconds=", 8);
    g_dice = static_cast<uint64_t>(seed) * 7919;
    g_desk = CreateDesktopW(std::format(L"IslandRandom-{}", GetCurrentProcessId()).c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!g_desk || !SetThreadDesktop(g_desk)) {
        std::printf("random test skipped: no desktop to run it on\n");
        return 2;
    }
    Tasks::refuseWork = true;   // nothing here may reach this PC's sound, radios, screen or apps
    g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    RenderCore::driver = D3D_DRIVER_TYPE_WARP;
    Tools::g_ui.loaded = true;
    Devices::g_toggles.refreshing = true;
    Tools::ShortcutKeys::pretend = true;
    g_pretendScreens = TwoScreens();
    g_pretendScreens[1].scale = 1.5f;
    {
        auto first = std::make_shared<Settings>();
        first->toolSound = first->batteryAlerts = first->bluetoothAlerts = first->usbAlerts = false;
        g_publishedSettings = std::move(first);
    }
    const HANDLE loop = CreateThread(nullptr, 0, Loop, nullptr, 0, nullptr);
    for (int i = 0; i < 1000 && !g_hwnd && WaitForSingleObject(loop, 10) == WAIT_TIMEOUT; ++i) {}
    if (!g_hwnd) {
        std::printf("random test skipped: can't draw here\n");
        return 2;
    }
    for (const double until = NowSeconds() + seconds; NowSeconds() < until;) {
        const int dice = Any(1, 100);
        if (dice <= 45) ThePointer();
        else if (dice <= 58) AKey();
        else if (dice <= 70) InTheMenu();
        else if (dice <= 76) ASong();
        else if (dice <= 80) SomeWeather();
        else if (dice <= 86) AnAlert();
        else if (dice <= 91) ATool();
        else if (dice <= 93) TheComputer();
        else if (dice <= 96) ASetting();
        else TheIsland();
        if (Chance(50)) Sleep(static_cast<DWORD>(Any(1, 25)));
    }
    // Everything is put away: it comes to rest, closed, and draws no more.
    Say("the end");
    {
        std::lock_guard lock(g_settingsMutex);
        auto last = std::make_shared<Settings>();
        last->toolSound = last->batteryAlerts = last->bluetoothAlerts = last->usbAlerts = false;
        g_publishedSettings = std::move(last);
    }
    OnWindow([] {
        g_pretendPointer = POINT{-30000, -30000};
        g_menu.Close();
        Tools::g_editor = {};
        if (IslandKeys::active) IslandKeys::Lost();
        g_store.view.pinnedExpanded = g_store.view.clickExpanded = g_store.view.manuallyHidden = false;
        g_store.view.openUntil = 0.0;   // a menu may just have opened it on a tab, for five seconds
        if (GetCapture()) ReleaseCapture();
        Tools::Do(Tools::TimerCanceled{});
        Tools::Do(Tools::RemindersCleared{});
        Tools::Do(Tools::RemindersLoaded{});
        while (!Tools::Latest().alerts.empty()) Tools::Do(Tools::AlertAnswered{.alert = Tools::Latest().alerts.front().id});
        if (Tools::Latest().stopwatch.running) Tools::Do(Tools::StopwatchToggled{});
        Tools::Do(Tools::StopwatchCleared{});
    });
    PostEvent(Alerts::AlertsDismissed{});
    PostEvent(Media::Polled{.tick = static_cast<int64_t>(GetTickCount64())});
    PostEvent(Alerts::AlertTimesSet{{.quick = 4.25}});   // no alert above picks this one
    const auto frames = [] { return std::atomic_ref(g_frame.number).load(); };
    int still = 0;   // half seconds in a row. One alone may be a single slow frame on a busy PC
    for (int i = 0; i < 40 && still < 3; ++i) {
        const uint64_t before = frames();
        Sleep(500);
        still = frames() == before ? still + 1 : 0;
    }
    const bool rests = still == 3;
    CHECK(rests);
    static bool s_open, s_arrived;
    static std::string s_said;
    OnWindow([] {
        const PillClientRect& pill = g_pillClientRect;
        s_arrived = StateStore::OnWindowThread().alerts->times.quick == 4.25;
        s_open = g_store.view.open || pill.bottom - pill.top > 80.0f * ScreenScale();
        s_said = std::format("kind {}, {:.0f} x {:.0f}", static_cast<int>(g_onIsland.kinds.front()), pill.right - pill.left, pill.bottom - pill.top);
    });
    CHECK(s_arrived);   // or the songs, alerts, and weather above weren't tested either
    CHECK(!s_open);
    if (!rests || s_open) std::printf("    %s\n", s_said.c_str());
    SetEvent(g_stopEvent);
    CHECK(WaitForSingleObject(loop, 5000) == WAIT_OBJECT_0);
    CHECK(g_wrongThread == 0);
    std::printf("random test %d: %s, %d things done, %llu frames\n", seed, g_failures ? "FAILED" : "fine", g_done, static_cast<unsigned long long>(frames()));
    std::fflush(stdout);
    TerminateProcess(GetCurrentProcess(), g_failures ? 1 : 0);
}
