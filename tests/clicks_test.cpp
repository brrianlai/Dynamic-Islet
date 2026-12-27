// Draws the island for real and clicks on it through its window procedure (see build/build.py --test).
// Runs on a desktop of its own, so nothing shows on the screen.
// The timer, stopwatch and reminders are in the state the clicks change.
Tools::State& ToolsNow() { return StateStore::app.tools.Edit(); }

Settings g_testSettings;
Renderer* g_testRenderer = nullptr;
HWND g_testWindow = nullptr;
double g_testNow = 1000.0;

void Draw(AppState state, const Activity& main, const std::optional<Activity>& side) {
    state.tools = StateStore::app.tools;
    for (int i = 0; i < 5; ++i) {
        g_testNow += 0.02;
        g_testRenderer->Render(state, g_testSettings, main, side, side ? 1.0f : 0.0f, main.width, main.height, false, false, g_testNow);
    }
    g_onIsland.kinds = side ? std::vector{main.kind, side->kind} : std::vector{main.kind};   // as the loop does
}
// The same without drawing, for what is in the state now.
void ShowNow(const Settings& settings) {
    g_onIsland = {.kinds = ChooseActivities(StateStore::app, settings, NowSeconds())};
    g_onIsland.item = ProviderFor(g_onIsland.kinds.front()).Item(StateStore::app);
}
bool Click(int id) {
    for (const HitRegion& r : std::vector<HitRegion>(g_store.hits.regions)) {
        if (r.kind != HitKind::Tool || r.index != id) continue;
        const LPARAM at = MAKELPARAM(static_cast<int>((r.l + r.r) * 0.5f), static_cast<int>((r.t + r.b) * 0.5f));
        OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, at);
        OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, at);
        return true;
    }
    return false;
}

// With music on, its small pill sits beside the alert. Drawing it leaves the clicks of the alert alone.
void AnAlertCanBeAnswered(bool music) {
    AppState state;
    const PillContext c{*g_testRenderer, state, g_testSettings, g_testNow};
    state.media.Edit().available = music;
    state.media.Edit().title = L"Song";
    for (bool snooze : {false, true}) {
        ToolsNow().alerts.clear();
        Tools::StartTimer(Tools::ToolMs(0), L"");
        CHECK(Tools::PollTools(g_testSettings));
        state.tools = StateStore::app.tools;
        const std::vector<IslandKind> kinds = ChooseActivities(state, g_testSettings, g_testNow);
        CHECK(kinds.front() == IslandKind::ToolAlert && (kinds.size() > 1) == music);
        std::optional<Activity> side;
        if (kinds.size() > 1) side = ActivityForKind(kinds[1], c, true);
        for (int i = 0; i < 3; ++i) Draw(state, ActivityForKind(kinds.front(), c), side);
        CHECK(Click(snooze ? Tools::ToolHit::kAlertSnooze : Tools::ToolHit::kAlertDismiss));
        CHECK(ToolsNow().alerts.empty());
        CHECK((ToolsNow().timer.phase == Tools::TimerState::Phase::Running) == snooze);
        Tools::ResetTimer();
    }
}
void ThePagesAnswerClicks() {
    AppState state;
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    auto tap = [&](int id) {
        Draw(state, open, std::nullopt);
        g_testNow += 0.6;   // until the page has turned
        Draw(state, open, std::nullopt);
        CHECK(Click(id));
    };
    GoToTab(Tab::Control);
    tap(Tools::ToolHit::kTimer);
    tap(Tools::ToolHit::kPresetFirst + 1);   // only picks it
    CHECK(ToolsNow().timer.phase == Tools::TimerState::Phase::Idle && ToolsNow().timer.duration == std::chrono::minutes(15));
    tap(Tools::ToolHit::kTimerStart);
    CHECK(ToolsNow().timer.phase == Tools::TimerState::Phase::Running);
    tap(Tools::ToolHit::kAddFirst);
    CHECK(ToolsNow().timer.total == std::chrono::minutes(16));
    tap(Tools::ToolHit::kTimerReset);
    // The dial: it is pulled along under the line, a minute at a time.
    g_testNow += 1.0;
    Draw(state, open, std::nullopt);
    for (const HitRegion& r : std::vector<HitRegion>(g_store.hits.regions)) {
        if (r.kind != HitKind::Tool || r.index != Tools::ToolHit::kDial) continue;
        const int y = static_cast<int>((r.t + r.b) * 0.5f);
        const float px = (r.r - r.l) / Tools::TimerDial::kSpan, line = (r.l + r.r) * 0.5f;
        const auto away = [&](float m) { return MAKELPARAM(static_cast<int>(std::lround(line + px * m)), y); };   // minutes from the line
        const auto before = ToolsNow().timer.duration;
        OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, away(2.0f));
        CHECK(Tools::g_ui.dial.held);
        OverlayWndProc(g_testWindow, WM_MOUSEMOVE, 0, away(-1.0f));
        Sleep(80);
        OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, away(-1.0f));
        CHECK(!Tools::g_ui.dial.held && ToolsNow().timer.duration == before + std::chrono::minutes(3));
        CHECK(ToolsNow().timer.phase == Tools::TimerState::Phase::Idle);
        OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, away(4.0f));   // and a click brings a minute to it
        OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, away(4.0f));
        CHECK(ToolsNow().timer.duration == before + std::chrono::minutes(7));
        break;
    }
    tap(Tools::ToolHit::kBack);
    tap(Tools::ToolHit::kStopwatch);
    tap(Tools::ToolHit::kSwStart);
    for (int i = 0; i < 12; ++i) tap(Tools::ToolHit::kSwLap);
    g_testNow += 1.0;
    Draw(state, open, std::nullopt);
    CHECK(Tools::ListUnder(Tools::ToolHit::kLapList) != nullptr);
    tap(Tools::ToolHit::kSwStart);
    tap(Tools::ToolHit::kSwLap);
    CHECK(!ToolsNow().stopwatch.Active());
    tap(Tools::ToolHit::kBack);
    tap(Tools::ToolHit::kReminders);
    tap(Tools::ToolHit::kReminderNew);
    tap(Tools::ToolHit::kDayLabel);
    tap(Tools::ToolHit::kMonthNext);
    tap(Tools::ToolHit::kDayFirst + 15);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kDatePicker && Tools::g_form.day.wDay == 15);
    tap(Tools::ToolHit::kBack);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kReminderForm && Tools::g_form.day.wDay == 15);
    tap(Tools::ToolHit::kSoonFirst + 1);
    CHECK(std::llabs(Tools::g_form.Due() - UnixNowSeconds() - 3600) <= 60);
    tap(Tools::ToolHit::kDayRow + 3);
    CHECK(SameDay(Tools::g_form.day, AddDays(Tools::Today(), 3)));
    tap(Tools::ToolHit::kFieldHours);
    CHECK(Tools::g_form.focus == Tools::ToolHit::kFieldHours);
    tap(Tools::ToolHit::kSubmit);
    CHECK(ToolsNow().reminders.size() == 1);
    tap(Tools::ToolHit::kReminderTick);
    CHECK(ToolsNow().reminders[0].tickedAt > 0.0);
}

// The toggles' sliders fill from the left. The round microphone and the speaker mute, and the rest of their rows has a menu.
void TheTogglesAnswerClicks() {
    AppState state;
    std::vector<AudioOutput>& outputs = StateStore::app.audio.Edit().outputs.list;
    outputs = {{L"a", L"Speakers"}, {L"b", L"Headset"}, {L"c", L"Monitor"}, {L"d", L"TV"}, {L"e", L"Dock"}};
    StateStore::app.audio.Edit().outputs.inUse = {.reported = L"a"};
    state.audio = StateStore::app.audio;
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    const auto find = [&](int id) {
        Draw(state, open, std::nullopt);
        g_testNow += 0.6;
        Draw(state, open, std::nullopt);
        for (const HitRegion& r : std::vector<HitRegion>(g_store.hits.regions)) if (r.kind == HitKind::Toggle && r.index == id) return r;
        CHECK(!"there");
        return HitRegion{};
    };
    const auto send = [](UINT what, const HitRegion& r, float along) {   // from the middle of the one round end to that of the other
        const float end = std::min(r.r - r.l, r.b - r.t) * 0.5f;
        OverlayWndProc(g_testWindow, what, 0, MAKELPARAM(std::lround(r.l + end + (r.r - r.l - 2.0f * end) * along), static_cast<int>((r.t + r.b) * 0.5f)));
    };
    const auto tap = [&](int id) {
        const HitRegion r = find(id);
        send(WM_LBUTTONDOWN, r, 0.5f);
        send(WM_LBUTTONUP, r, 0.5f);
    };
    using namespace Devices::ToggleHit;
    Tools::g_ui.holdClosed = false;
    GoToTab(Tab::Toggles);
    const HitRegion brightness = find(kBrightness);
    send(WM_LBUTTONDOWN, brightness, 0.25f);
    CHECK(std::abs(StateStore::app.devices->brightness.Shown() - 25) <= 1 && StateStore::app.devices->brightnessDrag);
    send(WM_MOUSEMOVE, brightness, 0.80f);
    send(WM_LBUTTONUP, brightness, 0.80f);
    CHECK(std::abs(StateStore::app.devices->brightness.Shown() - 80) <= 1 && !StateStore::app.devices->brightnessDrag);
    const HitRegion volume = find(kVolume);
    send(WM_LBUTTONDOWN, volume, 0.60f);
    CHECK(std::fabs(StateStore::app.audio->level.Shown() - 0.60f) < 0.01f);
    send(WM_LBUTTONUP, volume, 0.60f);
    const auto audio = [] { return *StateStore::app.audio; };
    const auto items = [](bool input) {
        StateStore::published = std::make_shared<AppState>(StateStore::app);
        return Devices::SoundItems(input);
    };
    MenuItems menu = items(false);
    CHECK(menu.size() == 7 && menu[0].checked && !menu[1].checked && menu[5].line && menu[6].label == L"Mute");
    CHECK(Devices::DeviceItems(false).size() == 5 && Devices::DeviceItems(false)[0].checked);   // the speaker button's
    menu[1].run();
    CHECK(audio().outputs.Name() == L"Headset" && items(false)[1].checked && !items(false)[0].checked);
    StateStore::app.audio.Edit().inputs.list = {{L"m", L"Microphone (USB Audio Interface)"}, {L"n", L"Microphone (Webcam)"}};
    StateStore::app.audio.Edit().inputs.inUse = {.reported = L"m"};
    StateStore::app.audio.Edit().micMuted = {.reported = 0};
    state.audio = StateStore::app.audio;
    menu = items(true);
    CHECK(menu.size() == 4 && menu[0].label == L"USB Audio Interface" && menu[0].checked);
    menu[1].run();
    CHECK(audio().inputs.Name() == L"Webcam" && audio().outputs.Name() == L"Headset");
    menu[3].run();
    CHECK(audio().micMuted.Shown() == 1 && items(true)[3].label == L"Unmute");
    tap(kMicMute);
    CHECK(audio().micMuted.Shown() == 0);
    const bool muted = audio().muted.Shown();
    tap(kMic), tap(kSound);                                  // the menus: nothing changes yet
    CHECK(audio().micMuted.Shown() == 0 && audio().muted.Shown() == muted);
    tap(kMute);
    CHECK(audio().muted.Shown() != muted);
    // Also when it is so quiet that the slider ends at the speaker, and at nothing at all. The level stays.
    for (const float level : {0.3f, 0.15f, 0.05f, 0.0f}) {
        StateStore::app.audio.Edit().muted = {}, StateStore::app.audio.Edit().level = {.reported = level};
        state.audio = StateStore::app.audio;
        const HitRegion slider = find(kVolume);
        const auto click = [&] {
            for (const UINT what : {WM_LBUTTONDOWN, WM_LBUTTONUP}) OverlayWndProc(g_testWindow, what, 0, MAKELPARAM(std::lround(slider.l + (slider.b - slider.t) * 14.0f / 22.0f), static_cast<int>((slider.t + slider.b) * 0.5f)));
            state.audio = StateStore::app.audio;
            Draw(state, open, std::nullopt);
        };
        click();
        CHECK(audio().muted.Shown() && audio().level.Shown() == level);
        if (!audio().muted.Shown()) std::printf("  at %.2f it went to %.2f\n", level, audio().level.Shown());
        click();
        CHECK(!audio().muted.Shown() && audio().level.Shown() == level);
    }
    // Dragged from the speaker it is the slider that moves, and nothing is muted or turns the tab.
    StateStore::app.audio.Edit().muted = {}, StateStore::app.audio.Edit().level = {.reported = 0.6f};
    state.audio = StateStore::app.audio;
    const HitRegion speaker = find(kMute), slider = find(kVolume);
    send(WM_LBUTTONDOWN, speaker, 0.5f);
    CHECK(!audio().dragging);
    send(WM_MOUSEMOVE, slider, 0.8f);
    CHECK(audio().dragging && std::fabs(audio().level.Shown() - 0.8f) < 0.01f);
    send(WM_LBUTTONUP, slider, 0.8f);
    CHECK(!audio().dragging && !audio().muted.Shown() && CurrentTab(g_testSettings) == Tab::Toggles);
    StateStore::app.audio.Edit() = {};
    StateStore::app.devices.Edit() = {};
}

// Pressed, and then swept to the next tab: it was no click, and nothing stays held.
void ASwipeLetsGoOfWhatItStartedOn() {
    AppState state;
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    g_testNow += 5.0;
    const int tab = g_store.tabs.current;
    const auto wasOpen = wil::scope_exit([was = std::exchange(g_store.view.open, true)] { g_store.view.open = was; });
    GoToTab(Tab::Toggles);
    Draw(state, open, std::nullopt);
    OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, MAKELPARAM(100, 2));
    g_store.pointer.pressed = Spot{HitKind::Toggle, 1};
    OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, MAKELPARAM(30, 2));
    CHECK(g_store.pointer.pressed == Spot{});
    CHECK(g_store.tabs.current != static_cast<int>(Tab::Toggles));
    GoToTab(static_cast<Tab>(tab));
}

// A press shows on its control while the pointer is there, and only a release on the same one counts. The pointer that
// stays after a click still lights it up, and a release alone is nobody's click.
void APressCanBeTakenBack() {
    using namespace Tools::ToolHit;
    AppState state;
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    Draw(state, open, std::nullopt);
    g_testNow += 0.6;
    Draw(state, open, std::nullopt);
    LPARAM at = 0;
    for (const HitRegion& r : g_store.hits.regions) if (r.kind == HitKind::Tool && r.index == kTimer) at = MAKELPARAM(static_cast<int>((r.l + r.r) * 0.5f), static_cast<int>((r.t + r.b) * 0.5f));
    CHECK(at != 0);
    const LPARAM away = MAKELPARAM(1, 1);
    const auto send = [](UINT what, LPARAM where) { OverlayWndProc(g_testWindow, what, 0, where); };
    const auto& pointer = g_store.pointer;
    send(WM_LBUTTONUP, at);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kGrid);
    send(WM_LBUTTONDOWN, at);
    CHECK(pointer.Pressed(HitKind::Tool) == kTimer);
    send(WM_MOUSEMOVE, away);
    CHECK(pointer.Pressed(HitKind::Tool) == -1 && pointer.Hovered(HitKind::Tool) == -1);
    send(WM_LBUTTONUP, away);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kGrid);
    send(WM_LBUTTONDOWN, at);
    send(WM_MOUSEMOVE, away);
    send(WM_MOUSEMOVE, at);
    CHECK(pointer.Pressed(HitKind::Tool) == kTimer);
    send(WM_LBUTTONUP, at);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kTimer && pointer.Pressed(HitKind::Tool) == -1 && pointer.Hovered(HitKind::Tool) == kTimer);
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    g_store.pointer.hovered = Spot{};
}
void TheWheelTurnsInSteps() {
    WheelSteps wheel;
    CHECK(wheel.Take(120, 1000) == 1 && wheel.Take(-120, 1200) == -1);
    CHECK(wheel.Take(120, 1210) == 0 && wheel.Take(120, 1290) == 1);        // too soon: it waits for its turn
    CHECK(wheel.Take(50, 2000) == 0 && wheel.Take(50, 2050) == 0 && wheel.Take(50, 2100) == 1);
    CHECK(wheel.Take(100, 3000) == 0 && wheel.Take(100, 3300) == 0);        // a pause between them
    CHECK(wheel.Take(-60, 3310) == 0 && wheel.Take(-60, 3320) == -1);       // the other way: only what came since
}

// A hand on a touchpad never moves quite straight: the way it began with counts until it rests.
void TheWheelKeepsItsWay() {
    WheelWay way;
    CHECK(way.Take(false, 1000) && !way.Take(true, 1050) && way.Take(false, 1200) && !way.Take(true, 1300));
    CHECK(way.Take(true, 1500) && !way.Take(false, 1600));
}
void SideSwipesTurnTheTabs() {
    const auto turn = [](UINT what, int delta) { OverlayWndProc(g_testWindow, what, MAKEWPARAM(0, delta), 0); };
    const int before = g_store.tabs.current;
    const auto wasOpen = wil::scope_exit([was = std::exchange(g_store.view.open, true)] { g_store.view.open = was; });
    g_store.hits.regions.clear();
    GoToTab(Tab::Clock);
    const int at = CurrentTabIndex(g_testSettings);
    Sleep(300);
    turn(WM_MOUSEHWHEEL, 120);
    CHECK(CurrentTabIndex(g_testSettings) == at + 1);
    Sleep(300);
    turn(WM_MOUSEHWHEEL, -120);
    CHECK(CurrentTabIndex(g_testSettings) == at);
    // Closed, or under an alert, there are no tabs to be seen: they stay where they are.
    for (const bool covered : {false, true}) {
        g_store.view.open = covered;
        g_onIsland.kinds = {covered ? IslandKind::ToolAlert : IslandKind::Idle};
        for (const UINT wheel : {WM_MOUSEHWHEEL, WM_MOUSEWHEEL}) {
            Sleep(300);
            turn(wheel, wheel == WM_MOUSEWHEEL ? -120 : 120);
            CHECK(CurrentTabIndex(g_testSettings) == at);
        }
    }
    g_onIsland.kinds = {IslandKind::Idle};
    GoToTab(static_cast<Tab>(before));
}
Settings OnScreen(int target) {
    Settings settings;
    settings.targetMonitor = target;
    return settings;
}
// An alert is flicked away toward the edge of the screen it is at. Whatever else is done with it that isn't a click on the
// spot is no click, and turns no tab under it.
void AnAlertIsFlickedAway() {
    const auto drag = [](int dx, int dy, int ms = 0) {
        OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, MAKELPARAM(100, 60));
        Sleep(ms);
        OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, MAKELPARAM(100 + dx, 60 + dy));
        ShowNow(*g_publishedSettings);
    };
    const auto up = [] { return StateStore::app.alerts->notification.active ? StateStore::app.alerts->notification.app : std::wstring(); };
    const auto kept = g_publishedSettings;
    const int tab = g_store.tabs.current;
    GoToTab(Tab::Calendar);
    g_store.hits.regions.clear();
    for (const bool bottom : {false, true}) {
        Settings settings = g_testSettings;
        settings.position = bottom ? Position::BottomCenter : Position::TopCenter;
        g_publishedSettings = std::make_shared<Settings>(settings);
        const int away = bottom ? 40 : -40;
        StateStore::app.alerts.Edit() = {};
        for (const wchar_t* app : {L"Mail", L"Chat"}) Send(Alerts::NotificationsArrived{{{.active = true, .app = app, .title = L"Hi"}}});
        const auto settle = [&] { StateStore::app.alerts.Edit().notification.shownAt -= 1.0, PublishState(), ShowNow(settings); };
        settle();
        drag(0, -away), drag(60, 0), drag(-60, 0), drag(60, 0, 520);
        CHECK(up() == L"Mail" && CurrentTab(settings) == Tab::Calendar);
        drag(5, away);
        CHECK(up() == L"Chat" && CurrentTab(settings) == Tab::Calendar);
        settle();
        drag(0, away / 2, 520);   // slowly is as good
        CHECK(up().empty());
        Send(Alerts::StatusRaised{.kind = Alerts::StatusKind::BatteryLow, .title = L"9% Battery", .percent = 9});
        StateStore::app.alerts.Edit().status.changedAt -= 1.0, PublishState(), ShowNow(settings);
        CHECK(g_onIsland.kinds.front() == IslandKind::Status);
        drag(0, away);
        CHECK(!StateStore::app.alerts->status.active);
        Send(Alerts::CapsLockPressed{true});
        ShowNow(settings);
        drag(0, away);
        CHECK(!StateStore::app.alerts->capsLock.active);
    }
    // With the pointer held on it, the island stays on its screen, also when it follows the pointer.
    g_followed = reinterpret_cast<HMONITOR>(0x123);
    CHECK(GetAnchorMonitorFor(OnScreen(-1)) != reinterpret_cast<HMONITOR>(0x123));
    g_followed = reinterpret_cast<HMONITOR>(0x123);
    const HWND window = g_hwnd.exchange(g_testWindow);
    SetCapture(g_testWindow);
    CHECK(GetAnchorMonitorFor(OnScreen(-1)) == reinterpret_cast<HMONITOR>(0x123));
    ReleaseCapture();
    CHECK(GetAnchorMonitorFor(OnScreen(-1)) != reinterpret_cast<HMONITOR>(0x123));
    g_hwnd = window;
    // A timer that is up waits for its answer.
    ToolsNow().alerts = {{.timer = true, .title = L"Timer"}};
    PublishState(), ShowNow(*g_publishedSettings);
    drag(0, 40);
    CHECK(ToolsNow().alerts.size() == 1 && CurrentTab(*g_publishedSettings) == Tab::Calendar);
    ToolsNow().alerts.clear();
    StateStore::app.alerts.Edit() = {};
    g_publishedSettings = kept;
    PublishState(), ShowNow(*g_publishedSettings);
    GoToTab(static_cast<Tab>(tab));
}
// The sliders of the toggles turn with the wheel as the player's does, unless it only got there by turning the tabs.
void TheWheelTurnsTheSliders() {
    using namespace Devices::ToggleHit;
    const auto turn = [](int delta) { OverlayWndProc(g_testWindow, WM_MOUSEWHEEL, MAKEWPARAM(0, delta), 0); };
    const auto wasOpen = wil::scope_exit([was = std::exchange(g_store.view.open, true)] { g_store.view.open = was; });
    const AudioState kept = *StateStore::app.audio;
    const Devices::State devices = *StateStore::app.devices;
    const int tab = g_store.tabs.current;
    GoToTab(Tab::Toggles);
    StateStore::app.audio.Edit().level = {.reported = 0.5f};
    StateStore::app.devices.Edit().brightness = {.reported = 50};
    PublishState();
    POINT at = {0, 0};
    ScreenToClient(g_testWindow, &at);
    const auto over = [&](int id) { g_store.hits.regions = {HitRegion{HitKind::Toggle, id, 0, at.x - 5.0f, at.y - 5.0f, at.x + 5.0f, at.y + 5.0f}}; };
    const auto level = [] { return StateStore::app.audio->level.Shown(); };
    const auto bright = [] { return StateStore::app.devices->brightness.Shown(); };
    g_store.tabs.wheelAt = -10.0, g_store.tabs.wheelFrom.reset();
    Sleep(300);
    over(kVolume), turn(120);
    CHECK(std::fabs(level() - 0.52f) < 0.001f && !StateStore::app.audio->dragging);
    over(kBrightness), turn(120);
    CHECK(bright() == 52 && !StateStore::app.devices->brightnessDrag);
    for (int i = 0; i < 8; ++i) turn(-30);   // a touchpad, in small steps
    CHECK(bright() == 48 && CurrentTab(g_testSettings) == Tab::Toggles);
    // It got there by turning the tabs: they go on turning until the pointer has moved, however long that takes.
    g_store.hits.regions.clear();
    GoToTab(Tab::Calendar);
    turn(-120);
    CHECK(g_store.tabs.wheelFrom.has_value());
    g_store.tabs.wheelAt = -10.0;
    GoToTab(Tab::Toggles);
    over(kBrightness);
    Sleep(300);
    turn(120);
    CHECK(bright() == 48 && CurrentTab(g_testSettings) != Tab::Toggles);
    GoToTab(Tab::Toggles);
    g_store.tabs.wheelAt = -10.0;
    g_store.tabs.wheelFrom->x += 3;
    Sleep(300);
    turn(120);
    CHECK(bright() == 50);
    g_store.hits.regions.clear();
    StateStore::app.audio.Edit() = kept;
    StateStore::app.devices.Edit() = devices;
    PublishState();
    GoToTab(static_cast<Tab>(tab));
}
// Over the player's slider or speaker, the wheel is the volume's, but not when it only got there by turning the tabs.
void TheWheelTurnsTheVolume() {
    const auto turn = [](int delta) { OverlayWndProc(g_testWindow, WM_MOUSEWHEEL, MAKEWPARAM(0, delta), 0); };
    const AudioState kept = *StateStore::app.audio;
    const int tab = g_store.tabs.current;
    StateStore::app.audio.Edit().level = {.reported = 0.5f};
    PublishState();
    POINT at = {0, 0};
    ScreenToClient(g_testWindow, &at);
    const auto x = static_cast<float>(at.x), y = static_cast<float>(at.y);
    for (const HitRegion on : {HitRegion{HitKind::Volume, 0, 0, x - 5, y - 5, x + 5, y + 5}, HitRegion{HitKind::Transport, kSpeaker, 0, x - 5, y - 5, x + 5, y + 5}}) {
        g_store.hits.regions = {on};
        g_store.tabs.wheelAt = -10.0, g_store.tabs.wheelFrom.reset();
        Sleep(300);
        const float before = StateStore::app.audio->level.Shown();
        turn(120);
        CHECK(std::fabs(StateStore::app.audio->level.Shown() - before - 0.02f) < 0.001f && g_store.tabs.current == tab);
        turn(-60);
        CHECK(std::fabs(StateStore::app.audio->level.Shown() - before - 0.01f) < 0.001f && !StateStore::app.audio->dragging);
    }
    g_store.tabs.wheelAt = NowSeconds();
    const float before = StateStore::app.audio->level.Shown();
    turn(120);
    CHECK(StateStore::app.audio->level.Shown() == before);
    g_store.hits.regions.clear();
    StateStore::app.audio.Edit() = kept;
    PublishState();
    GoToTab(static_cast<Tab>(tab));
}

// Back from sleep, Windows says so twice when somebody is there. Once is enough: the second hid the new weather again.
void WakingUpCountsOnce() {
    ApplyEvents();
    OverlayWndProc(g_testWindow, WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC, 0);
    CHECK(!TakePosted().empty());
    OverlayWndProc(g_testWindow, WM_POWERBROADCAST, PBT_APMRESUMESUSPEND, 0);
    CHECK(TakePosted().empty());
}

// The round button on a reminder is part of it: going from one to the other leaves the reminder lit.
void TheRoundButtonKeepsItsReminderLit() {
    using namespace Tools::ToolHit;
    AppState state;
    const Tools::State before = *StateStore::app.tools;   // what Draw shows
    StateStore::app.tools.Edit().reminders.clear();
    for (int i = 1; i <= 3; ++i) StateStore::app.tools.Edit().reminders.push_back({.id = i, .dueUnix = UnixNowSeconds() + 7200 * i, .message = L"Water the plants"});
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    const auto staysLit = [&](int row, int button) {
        auto& hover = g_testRenderer->tools_.kit_.hover_;
        g_store.pointer.hovered = Spot{HitKind::Tool, row};
        for (int i = 0; i < 12; ++i) Draw(state, open, std::nullopt);
        float least = hover[row];
        for (const int on : {button, row}) {
            g_store.pointer.hovered = Spot{HitKind::Tool, on};
            for (int i = 0; i < 8; ++i) Draw(state, open, std::nullopt), least = std::min<float>(least, hover[row]);
        }
        g_store.pointer.hovered = Spot{};
        return least > 0.98f;
    };
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kReminders;
    CHECK(staysLit(kReminderFirst, kReminderTick));
    CHECK(staysLit(kReminderFirst + 1, kReminderTick + 1));
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    GoToTab(Tab::Calendar);
    CHECK(staysLit(kUpcoming, kReminderTick));
    StateStore::app.tools.Edit() = before;
}

// What the battery page says, and the color of it.
void TheBatteryPageSaysWhatItIsDoing() {
    const auto page = [](System::Readings r) {
        r.valid = true;
        return System::View::Describe(r)[System::kBattery];
    };
    const auto same = [](const D2D1_COLOR_F& a, const D2D1_COLOR_F& b) { return a.r == b.r && a.g == b.g && a.b == b.b; };
    const auto use = page({.battery = 76, .batterySecondsLeft = 3 * 3600 + 1200});
    CHECK(use.above == L"On battery" && use.note == L"3h 20m left" && same(use.color, SystemColor::kGreen));
    CHECK(page({.battery = 76, .batterySecondsLeft = 7200}).note == L"2h left");
    CHECK(page({.battery = 76}).note == L"On battery" && page({.battery = 76}).above.empty());   // Windows doesn't know yet
    const auto saver = page({.battery = 18, .saver = true, .batterySecondsLeft = 2400});
    CHECK(saver.above == L"Low power mode" && saver.note == L"40m left" && same(saver.color, SystemColor::kYellow));
    CHECK(same(page({.battery = 18}).color, SystemColor::kRed));
    CHECK(page({.battery = 18, .plugged = true, .charging = true}).note == L"Charging" && same(page({.battery = 18, .plugged = true}).color, SystemColor::kGreen));
    CHECK(page({.battery = 80, .plugged = true}).note == L"Plugged in");   // held at a limit
    CHECK(page({.battery = 100, .plugged = true}).note == L"Charged");
}

// Low power mode often comes on together with the low battery alert. Whichever is first, there is one alert that says both.
void LowPowerModeAndALowBatteryAreOneAlert() {
    using Alerts::StatusKind;
    namespace Battery = Alerts::BatteryWatch;
    const auto at = [&](BYTE percent, bool saver, bool plugged = false) {
        Battery::Look({.ACLineStatus = plugged, .BatteryLifePercent = percent, .SystemStatusFlag = saver}, g_testSettings);
        ApplyEvents();
    };
    const auto start = [&] {
        Battery::known = {};
        at(60, false);
        Send(Alerts::AlertsDismissed{});
    };
    start();
    at(20, false);
    CHECK(StateStore::app.alerts->status.kind == StatusKind::BatteryLow && StateStore::app.alerts->status.title == L"20% Battery");
    const double since = StateStore::app.alerts->status.changedAt;
    at(20, true);                                     // the same alert, turned yellow
    CHECK(StateStore::app.alerts->status.kind == StatusKind::LowPower && StateStore::app.alerts->status.changedAt == since);
    CHECK(StateStore::app.alerts->status.title == L"20% Battery" && StateStore::app.alerts->status.detail == L"Low power mode on");
    start();
    at(20, true);                                     // both at once
    CHECK(StateStore::app.alerts->status.kind == StatusKind::LowPower && StateStore::app.alerts->status.title == L"20% Battery");
    start();
    at(47, true);                                     // turned on by hand
    CHECK(StateStore::app.alerts->status.active && StateStore::app.alerts->status.title == L"47% Battery");
    Send(Alerts::AlertsDismissed{});
    at(46, true);
    CHECK(!StateStore::app.alerts->status.active);    // once
    at(46, false);
    CHECK(!StateStore::app.alerts->status.active);    // turning it off says nothing
    CHECK(StateStore::app.alerts->battery.percent == 46 && !StateStore::app.alerts->battery.saver);
    Battery::known = {};
    at(18, true);                                     // on since before the island was
    CHECK(!StateStore::app.alerts->status.active);
    // A desktop has it too, without a battery.
    Battery::known = {};
    const auto told = [&](DWORD level) {
        struct { POWERBROADCAST_SETTING setting; BYTE rest[4]; } message{};
        message.setting.PowerSetting = Alerts::kEnergySaverStatus;
        message.setting.DataLength = sizeof(level);
        memcpy(message.setting.Data, &level, sizeof(level));
        Battery::Told(message.setting);
        Battery::Look({.ACLineStatus = 1, .BatteryFlag = 128, .BatteryLifePercent = 255}, g_testSettings);
        ApplyEvents();
    };
    Battery::Look({.ACLineStatus = 1, .BatteryFlag = 128, .BatteryLifePercent = 255}, g_testSettings);
    told(1);                                          // looked at before Windows had said that it is on all along
    CHECK(!StateStore::app.alerts->status.active);
    told(0);
    CHECK(!StateStore::app.alerts->status.active);
    told(1);
    CHECK(StateStore::app.alerts->status.active && StateStore::app.alerts->status.title == L"Low power mode" && StateStore::app.alerts->battery.percent == -1);
    Send(Alerts::AlertsDismissed{});
    told(0);
    Battery::known = {};
    ApplyEvents();
}

void TheBatteryShowsOnTheClosedIsland() {
    AppState state;
    Settings& settings = g_testSettings;   // what Draw uses
    const Settings usual = settings;
    float before = 0.0f, room = 0.0f, step = 0.0f;   // the most that the room for the battery changes by in a tenth of a second
    const auto width = [&] {
        for (int i = 0; i < 40; ++i) {
            g_testNow += 1.0 / 60.0;
            Draw(state, ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}), std::nullopt);
            const IdleStripMetrics now = g_testRenderer->idle_.Measure(state, settings, g_testNow);
            before = now.totalWidth;
            step = std::max(step, std::fabs(now.batteryShown - std::exchange(room, now.batteryShown)));
        }
        return before;
    };
    const float without = width();
    settings.batteryInPill = PillBattery::On;
    CHECK(width() == without);   // there is none
    state.alerts.Edit().battery.percent = 100;
    CHECK(width() > without + 40.0f);
    settings.batteryInPill = PillBattery::Charging;
    CHECK(width() == without && !g_testRenderer->idle_.battery_);
    step = 0.0f;
    state.alerts.Edit().battery.plugged = true;
    const float with = width();
    CHECK(with > without + 40.0f && g_testRenderer->idle_.battery_);
    state.alerts.Edit().battery.plugged = false;
    const float after = width();
    CHECK(after == without && step > 0.0f && step < 0.8f);   // the clock makes room, and takes it back, without a jump
    settings = usual;
}

// Turned on, the pill widens first, and then the battery fades in over several frames. Turned off, it is gone before the pill
// closes over it.
void TheBatteryFadesInOnTheClosedIsland() {
    AppState state;
    state.alerts.Edit().battery.percent = 76;
    Settings& settings = g_testSettings;
    const Settings usual = settings;
    settings.batteryInPill = PillBattery::Off;
    IslandSprings springs;
    IdleStrip& idle = g_testRenderer->idle_;
    const auto step = [&] {
        g_testNow += 1.0 / 60.0;
        const Activity pill = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow});
        springs.Aim({pill.width, pill.height}, std::nullopt, SizeScale(settings));
        springs.Step(1.0f / 60.0f);
        g_testRenderer->Render(state, settings, pill, std::nullopt, 0.0f, springs.Size().width, springs.Size().height, false, false, g_testNow);
        return idle.batterySlot_.seen.value;
    };
    for (int i = 0; i < 90; ++i) step();
    for (const bool on : {true, false}) {
        settings.batteryInPill = on ? PillBattery::On : PillBattery::Off;
        float most = 0.0f, before = on ? 0.0f : 1.0f;
        for (int i = 0; i < 90; ++i) {
            const float seen = step();
            most = std::max(most, std::fabs(seen - std::exchange(before, seen)));
        }
        CHECK(before == (on ? 1.0f : 0.0f) && most < 0.1f);
        CHECK(static_cast<bool>(idle.battery_) == on);
    }
    settings = usual;
}

// So does the date, on either side of the clock. From one to the other, it goes and comes, and nothing in the pill jumps.
void TheDateComesAndGoesOnTheClosedIsland() {
    AppState state;
    Settings& settings = g_testSettings;
    const Settings usual = settings;
    settings.batteryInPill = PillBattery::On, settings.pillDateFormat = L"ddd, MMM d";
    state.alerts.Edit().battery.percent = 76;
    IslandSprings springs;
    IdleStrip& idle = g_testRenderer->idle_;
    float width = 0.0f;
    const auto step = [&] {
        g_testNow += 1.0 / 60.0;
        const Activity pill = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow});
        width = pill.width / SizeScale(settings);
        springs.Aim({pill.width, pill.height}, std::nullopt, SizeScale(settings));
        springs.Step(1.0f / 60.0f);
        g_testRenderer->Render(state, settings, pill, std::nullopt, 0.0f, springs.Size().width, springs.Size().height, false, false, g_testNow);
    };
    const auto settle = [&](PillDate where) {
        settings.dateInPill = where;
        float before[2] = {idle.dateSlots_[0].shown, idle.dateSlots_[1].shown}, most = 0.0f;
        for (int i = 0; i < 120; ++i) {
            step();
            for (int side = 0; side < 2; ++side) most = std::max(most, std::fabs(idle.dateSlots_[side].shown - std::exchange(before[side], idle.dateSlots_[side].shown)));
        }
        CHECK(most < 0.4f);   // it is gone in a few frames, but not in one
        CHECK(before[0] == (where == PillDate::Before ? 1.0f : 0.0f) && before[1] == (where == PillDate::After ? 1.0f : 0.0f));
        return width;
    };
    const float without = settle(PillDate::Off), with = settle(PillDate::Before);
    CHECK(with > without + 40.0f && settle(PillDate::After) == with && settle(PillDate::Before) == with);
    settings.batteryInPill = PillBattery::Off;   // with nothing after it
    const float alone = settle(PillDate::Off);
    CHECK(settle(PillDate::Before) > alone && settle(PillDate::After) > alone && settle(PillDate::Off) == alone && settle(PillDate::After) > alone);
    for (int i = 0; i < 4; ++i) settings.dateInPill = PillDate::Before, step();   // and back, halfway
    settle(PillDate::After);
    settings.batteryInPill = PillBattery::On;
    settle(PillDate::Before);
    // Another color fades in, and is turned around halfway.
    float whitest = 0.0f, step1 = 0.0f, last = idle.dateWhite_;
    const auto color = [&](bool white, int frames) {
        settings.pillDateWhite = white;
        for (int i = 0; i < frames; ++i) step(), step1 = std::max(step1, std::fabs(idle.dateWhite_ - std::exchange(last, idle.dateWhite_.value))), whitest = std::max(whitest, last);
    };
    CHECK(last == 0.0f);
    color(true, 8);
    CHECK(last > 0.1f && last < 0.95f);
    color(false, 90);
    CHECK(last == 0.0f && whitest < 1.0f);
    color(true, 90);
    CHECK(last == 1.0f && step1 < 0.2f);
    color(false, 90);
    settings.pillDateFormat = L"M/d";   // another format, while it shows
    CHECK(settle(PillDate::Before) < with - 10.0f && idle.date_.before != idle.date_.text);
    settings.pillDateFormat = L"dddd, MMMM d, yyyy, dddd, MMMM d, yyyy, dddd, MMMM d, yyyy";   // more than there is room for
    settings.dateInPill = PillDate::Before;
    for (int i = 0; i < 120; ++i) step();
    CHECK(idle.dateSlots_[0].shown == 0.0f && width == without);
    settings.pillDateFormat.clear();
    CHECK(settle(PillDate::Before) > without + 40.0f && settle(PillDate::Off) == without);
    // While media plays, it is not on the pill, no more than the weather is.
    state.media.Edit().available = true, state.media.Edit().title = L"Song", state.media.Edit().playing.reported = true;
    const auto music = [&] { return ActivityForKind(IslandKind::Media, {*g_testRenderer, state, settings, g_testNow}).width; };
    const float song = music();
    settings.dateInPill = PillDate::Before;
    CHECK(music() == song);
    settings = usual;
}

// The pill grows for everything at once, also wider than the open island.
void TheClosedIslandHasRoomForEverything() {
    AppState state;
    Settings settings = g_testSettings;
    settings.weather = settings.weatherInPill = settings.weatherRainNote = settings.amPmCollapsed = settings.secondsCollapsed = true;
    settings.batteryInPill = PillBattery::On;
    state.alerts.Edit().battery.percent = 100;
    Weather::Snapshot& w = state.weather.Edit();
    w.hasData = true, w.temperature = {-22.0f}, w.lastUpdated = g_testNow;
    w.hours[0] = {.minutes = Weather::MinutesNow(w.utcOffsetMin) + 60, .chanceSnow = 90};
    w.hourCount = 1;
    IdleStrip& idle = g_testRenderer->idle_;
    for (const wchar_t* format : {L"", L"dddd, MMMM d, yyyy"}) for (const PillDate where : {PillDate::Before, PillDate::After}) {
        settings.pillDateFormat = format, settings.dateInPill = where;
        for (int i = 0; i < 180; ++i) {
            g_testNow += 1.0 / 60.0;
            const Activity pill = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow});
            g_testRenderer->Render(state, settings, pill, std::nullopt, 0.0f, pill.width, pill.height, false, false, g_testNow);
        }
        const IdleStripMetrics m = idle.Measure(state, settings, g_testNow);
        CHECK(idle.dateSlots_[where == PillDate::After].shown == 1.0f && idle.weatherSlot_.shown == 1.0f && idle.rainSlot_.shown == 1.0f && idle.batterySlot_.shown == 1.0f);
        const float all = 2.0f * IdleStripLayout::kPadX + m.clockWidth + IdleStripLayout::kDateGap + m.dateWidth + 3.0f * IdleStripLayout::kGap + m.weatherWidth + m.rainWidth + m.batteryWidth;
        CHECK(m.totalWidth >= all && m.totalWidth < all + 2.1f);
    }
}

// With seconds, only the digits change from one to the next: the clock is as wide and as large, also with a 1 or a 7 in it.
void TickingClocksStayInPlace() {
    Settings settings = g_testSettings;
    settings.clockFollowSystem = settings.use24HourClock = false;
    settings.amPmCollapsed = settings.amPmExpanded = settings.secondsCollapsed = settings.secondsExpanded = true;
    IDWriteTextFormat* pill = g_testRenderer->idleTextFormat_.Get();
    const auto seen = [](const std::wstring& text, float larger) {
        for (const auto& [key, entry] : TextCache::g_layouts) {
            if (key.text != text || key.size < larger || entry.usedAt != TextCache::g_frame) continue;
            DWRITE_TEXT_METRICS m{};
            entry.layout->GetMetrics(&m);
            return std::pair(key.size, m.width);
        }
        return std::pair(0.0f, 0.0f);
    };
    std::pair<float, float> big;
    float small = 0.0f;
    for (WORD second = 0; second < 60; ++second) {
        const SYSTEMTIME at{.wYear = 2026, .wMonth = 7, .wDay = 14, .wHour = 11, .wMinute = 17, .wSecond = second};
        TextCache::g_layouts.clear();
        g_testRenderer->target_->BeginDraw();
        g_testRenderer->clock_.Draw(D2D1::RectF(0.0f, 0.0f, 380.0f, 184.0f), settings, at);
        g_testRenderer->target_->EndDraw();
        const auto now = seen(ExpandedTime(at, settings), 30.0f);
        if (second == 0) big = now;
        CHECK(now.second > 100.0f && now.first == big.first && std::fabs(now.second - big.second) < 0.05f);
        Fonts::TextWidthCache fresh, room;
        const std::wstring text = CollapsedTime(at, settings);
        const float width = g_testRenderer->MeasureTextWidthCached(text, pill, fresh, true);
        if (second == 0) small = width;
        CHECK(width > 30.0f && std::fabs(width - small) < 0.05f);
        CHECK(width <= g_testRenderer->MeasureTextWidthCached(WidestDigitForm(text), pill, room, true) + 0.05f);   // it has the room
    }
}

// The first look at the toggles finds them as they are: nothing slides in as if it had just been turned on.
void TheTogglesAreThereAtOnce() {
    AppState state;
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    GoToTab(Tab::Toggles);
    Devices::View& view = g_testRenderer->toggles_;
    view.read_ = view.brightnessRead_ = false;
    g_testNow += 5.0;
    Draw(state, open, std::nullopt);
    CHECK(view.status_[0].text.empty());   // rather than "Unavailable"
    Devices::State& devices = state.devices.Edit();
    devices.read = devices.brightnessRead = true, devices.wifi.reported = 1, devices.bluetooth.reported = 0, devices.wifiName = L"Home", devices.brightness.reported = 80;
    const auto frame = [&] {
        g_testNow += 1.0 / 60.0;
        g_testRenderer->Render(state, g_testSettings, open, std::nullopt, 0.0f, open.width, open.height, false, false, g_testNow);
    };
    frame();
    CHECK(view.on_[0] == 1.0f && view.status_[0].text == L"Home" && view.status_[0].at < 0.0 && view.status_[1].at < 0.0);
    CHECK(std::fabs(view.brightnessShown_.shown.value - 0.8f) < 0.001f);
    devices.wifi.reported = 0;              // and this is a change
    frame(), frame();
    CHECK(view.on_[0] > 0.5f && view.status_[0].at > 0.0);
    for (int i = 0; i < 60; ++i) frame();
}

// Pulled past an end, the ruler comes back. The time stays at the last minute there is.
void TheDialHasNoMinutesPastItsEnds() {
    using Tools::ToolMs;
    const auto shown = [](int minutes, float at) { return Tools::TimerPage::OnItsWay(ToolMs(minutes * 60000), at, 120.0f).count() / 60000.0; };
    CHECK(shown(120, 122.4f) == 120.0 && shown(120, 118.0f) == 118.0 && shown(1, 0.0f) == 1.0 && shown(15, 40.2f) == 40.0);
    CHECK(Tools::TimerPage::OnItsWay(ToolMs(30000), 0.5f, 120.0f) == ToolMs(30000));   // less than a minute is left
}

// The hours' numbers go on from what was on screen, however fast the modes change, also through one without a number there.
void TheHoursNumbersDoNotJump() {
    AppState state;
    Weather::Snapshot& w = state.weather.Edit();
    w = {.hasData = true, .windKmph = 24, .humidityPct = 61, .visibilityKm = 10, .uvIndex = 4, .pressureHpa = 1013};
    w.hourCount = 6;
    for (int i = 0; i < 6; ++i) w.hours[i] = {.minutes = 720 + 180 * i, .code = 113, .tempC = 13.0, .chanceRain = 10, .chanceSnow = 0, .precipMm = 0.0, .windKmph = 15.0 + i, .gustKmph = 25.0,
                                              .uvIndex = i < 3 ? 5.0 : -1.0, .humidityPct = 80.0, .visibilityKm = 9.0, .pressureHpa = 1013.0};
    Settings settings = g_testSettings;
    settings.weather = true, settings.weatherPages = {0, 1, 2, 3, 4, 5, 6};
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
    GoToTab(Tab::Weather);
    Weather::View& view = g_testRenderer->weather_;
    Weather::HourFigures before;
    float faded = 0.0f, moved = 0.0f;
    const auto frame = [&] {
        g_testNow += 1.0 / 144.0;
        w.lastUpdated = g_testNow;
        g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, open.width, open.height, true, false, g_testNow);
        for (size_t i = 0; i < 6; ++i) {
            const Weather::HourFigure &now = view.wxHours_[i], &was = before[i];
            faded = std::max(faded, std::fabs(now.seen - was.seen));
            const auto value = [](std::wstring s) { std::erase(s, L','); return std::wcstof(s.c_str(), nullptr); };
            if (now.seen > 0.05f && was.seen > 0.05f) moved = std::max(moved, std::fabs(value(now.digits) - value(was.digits)));
        }
        before = view.wxHours_;
    };
    Weather::mode = 6;
    for (int i = 0; i < 90; ++i) frame();
    faded = moved = 0.0f;
    for (const int wait : {4, 9, 17, 30}) {
        for (const int to : {4, 3, 5, 6, 3, 2, 0, 6, 1, 4, 6, 3, 6}) {
            Weather::mode = to;
            for (int i = 0; i < wait; ++i) frame();
        }
    }
    CHECK(faded < 0.2f && moved < 110.0f);   // of 1,013
    Weather::mode = 0;
    for (int i = 0; i < 90; ++i) frame();
}

void UsbDevicesHaveOnePill() {
    CHECK(Alerts::UsbWatch::Say({L"Card Reader"}) == L"Card Reader");
    CHECK(Alerts::UsbWatch::Say({L"Headset", L"Headset"}) == L"Headset");   // several parts, one thing
    CHECK(Alerts::UsbWatch::Say({L"Keyboard", L"Mouse", L"Mouse"}) == L"2 USB devices");
    CHECK(Alerts::UsbWatch::Say({L"", L""}).empty());                       // the hubs inside the PC
}

// The open pill springs past its size on the way. What is on a tab must not move or stretch with that.
void ATabStaysPutWhileTheIslandOpens() {
    AppState state;
    state.media.Edit().available = state.weather.Edit().hasData = true;
    state.media.Edit().title = L"Song";
    state.weather.Edit().lastUpdated = 1e9;
    Settings settings = g_testSettings;
    settings.weather = true;
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Weather);
    for (IslandKind kind : {IslandKind::Media, IslandKind::Idle}) {
        const PillContext c{*g_testRenderer, state, settings, g_testNow};
        const Activity open = ActivityForKind(kind, c, false, true);
        const auto draw = [&](const Activity& main) {
            g_testNow += 0.02;
            g_testRenderer->Render(state, settings, main, std::nullopt, 0.0f, main.width, main.height, false, false, g_testNow);
        };
        draw(ActivityForKind(IslandKind::Idle, c));   // closed first
        draw(open);
        g_testNow += 1.0;   // past the fade from the clock to the player
        std::optional<D2D1_POINT_2F> first;
        for (float width : {300.0f, 350.0f, 378.0f, 382.0f, 390.0f, 380.0f}) {
            g_testNow += 0.02;
            g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, width, 180.0f, false, false, g_testNow);
            const float middle = (g_pillClientRect.left + g_pillClientRect.right) * 0.5f;
            bool found = false;
            for (const HitRegion& r : std::vector<HitRegion>(g_store.hits.regions)) {
                if (r.kind != HitKind::WeatherSegment || r.index != 0) continue;
                const D2D1_POINT_2F at{r.l - middle, r.t - g_pillClientRect.top};
                if (!first) first = at;
                CHECK(std::fabs(at.x - first->x) < 0.1f && std::fabs(at.y - first->y) < 0.1f);
                found = true;
            }
            CHECK(found);
        }
    }
}

// The page dots go after a few seconds without the pointer or the wheel, and come back with them.
void ThePageDotsRest() {
    AppState state;
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    Renderer& r = *g_testRenderer;
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    GoToTab(Tab::Clock);
    Draw(state, ActivityForKind(IslandKind::Idle, {r, state, g_testSettings, g_testNow}), std::nullopt);   // closed
    g_testNow += 1.0;
    Draw(state, open, std::nullopt);
    CHECK(r.tabs_.dotsShown_ > 0.99f && g_drawAgainAt > g_testNow);
    g_testNow += 4.0;   // no frames meanwhile
    CHECK(g_drawAgainAt <= g_testNow);
    for (int i = 0; i < 20; ++i) Draw(state, open, std::nullopt);
    CHECK(r.tabs_.dotsShown_ < 0.01f && g_drawAgainAt > g_testNow);
    const uint64_t changes = g_changes;
    r.tabs_.WakeDots(g_testNow);
    CHECK(g_changes != changes);
    for (int i = 0; i < 10; ++i) Draw(state, open, std::nullopt);
    CHECK(r.tabs_.dotsShown_ > 0.99f);
}
// A tool's page, like the reminders, has no dots: the wheel stays on it and the arrow leads back.
void AToolPageKeepsTheWheel() {
    const std::shared_ptr<const Settings> before = g_publishedSettings;
    Settings settings = g_testSettings;
    settings.controlCenter = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const auto wasOpen = wil::scope_exit([was = std::exchange(g_store.view.open, true)] { g_store.view.open = was; });
    for (const int page : {Tools::ToolPage::kReminders, Tools::ToolPage::kReminderForm, Tools::ToolPage::kTimer}) {
        GoToTab(Tab::Control);
        Tools::g_ui.page = page;
        StepIdleTab(-1);
        CHECK(CurrentTab(settings) == Tab::Control);
    }
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    StepIdleTab(-1);
    CHECK(CurrentTab(settings) != Tab::Control);
    // The small timer pill opened the island there by itself: the wheel goes on.
    GoToTab(Tab::Calendar);
    VisitTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kTimer;
    StepIdleTab(-1);   // sideways, or a flick
    CHECK(CurrentTab(settings) == Tab::Control);
    StepIdleTab(-1, true);
    CHECK(CurrentTab(settings) != Tab::Control);
    // Not once something has been done there: then the user has come to stay.
    GoToTab(Tab::Calendar);
    VisitTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kTimer;
    g_store.hits.regions = {HitRegion{HitKind::Tool, Tools::ToolHit::kBack, 0, 0, 0, 50, 50}};
    Click(Tools::ToolHit::kBack);
    Tools::g_ui.page = Tools::ToolPage::kReminders;
    StepIdleTab(-1, true);
    CHECK(CurrentTab(settings) == Tab::Control);
    SettleClosedTab(settings, 0.0);
    CHECK(CurrentTab(settings) == Tab::Calendar);
    g_store.hits.regions.clear();
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    g_publishedSettings = before;
}
// The weather's numbers count through the thousands, and the sign after them isn't part of it.
void TheWeatherCounts() {
    using Weather::Counted;
    CHECK(Counted(L"10", L"1,024", 0.0f) == L"10");
    CHECK(Counted(L"10", L"1,024", 0.5f) == L"517");
    CHECK(Counted(L"10", L"1,024", 0.99f) == L"1,014");
    CHECK(Counted(L"1,024", L"62%", 0.0f) == L"1,024");
    CHECK(Counted(L"12\u00B0", L"80%", 1.0f) == L"80");
    const auto count = [](std::wstring from, std::wstring to, float t) { FigureUI::CountNumbers(from, to, t); return std::pair{from, to}; };
    CHECK(count(L"H:10\u00B0 L:-5\u00B0", L"H:50\u00B0 L:23\u00B0", 0.5f) == std::pair(std::wstring(L"H:30\u00B0 L:9\u00B0"), std::wstring(L"H:30\u00B0 L:9\u00B0")));
    CHECK(count(L"H:10\u00B0 L:-5\u00B0", L"H:50\u00B0 L:23\u00B0", 1.0f).second == L"H:50\u00B0 L:23\u00B0");
    CHECK(count(L"Gusts 28 km/h", L"Gusts 18 mph", 0.5f) == std::pair(std::wstring(L"Gusts 23 km/h"), std::wstring(L"Gusts 23 mph")));   // each keeps its words
    CHECK(count(L"Sunset", L"12\u00B0", 0.5f) == std::pair(std::wstring(L"Sunset"), std::wstring(L"12\u00B0")) && count(L"H:10\u00B0", L"H:50\u00B0 L:23\u00B0", 0.5f).first == L"H:10\u00B0");
    // From inches of rain to miles an hour, the decimals go one by one, and come back the same way.
    CHECK(Counted(L"0.57", L"9", 0.0f) == L"0.57" && Counted(L"0.57", L"9", 0.5f) == L"5.2" && Counted(L"0.57", L"9", 0.9f) == L"8");
    CHECK(Counted(L"9", L"0.57", 0.1f) == L"8" && Counted(L"9", L"0.57", 0.5f) == L"5.2" && Counted(L"9", L"0.57", 1.0f) == L"0.57");
    CHECK(Counted(L"30.12", L"6", 1.0f) == L"6" && Counted(L"6", L"30.12", 1.0f) == L"30.12" && Counted(L"0.3", L"1,024", 1.0f) == L"1,024");
    double before = 0.0;   // they count up from .00
    bool up = true;
    for (int i = 0; i <= 100; ++i) {
        const double now = std::wcstod(Counted(L"9", L"0.57", static_cast<float>(i) / 100.0f).c_str(), nullptr), part = now - std::floor(now + 1e-9);
        up = up && part >= before - 1e-6, before = part;
    }
    CHECK(up && std::fabs(before - 0.57) < 1e-6);
    CHECK(Counted(L"--", L"5", 0.5f).empty() && Counted(L"", L"5", 0.5f).empty());
}

// A reading's peak keeps its height while the graph moves on, and nothing on it changes when the next reading comes in.
void TheGraphKeepsItsShape() {
    System::Readings st;
    st.valid = true;
    const auto add = [&](double at) { st.past.push_back({at, {0, 0, 0, std::fmod(at, 7.0) == 0.0 ? 90.0f : 5.0f, 0, 0}}); };
    for (double at = 1000.0; at <= 1070.0; at += 1.0) add(at);
    float low = 1e9f, high = 0.0f, moved = 0.0f;
    for (double now = 1070.0; now < 1075.0; now += 0.05) {
        const auto before = g_testRenderer->system_.GraphOf(st, System::kDisk, now).line;
        if (now >= st.past.back().at + 1.0) {
            add(st.past.back().at + 1.0);
            const auto after = g_testRenderer->system_.GraphOf(st, System::kDisk, now).line;
            for (size_t i = 0; i < after.size(); ++i) moved = std::max(moved, std::fabs(after[i] - before[i]));
        }
        const float top = *std::ranges::max_element(before);
        low = std::min(low, top), high = std::max(high, top);
    }
    CHECK(high - low < 0.1f && moved < 0.01f);
    if (high - low >= 0.1f || moved >= 0.01f) std::printf("  the peak goes from %.2f to %.2f, and a new reading moves it by %.2f\n", low, high, moved);
}
// It covers a minute from the first reading on: it lies at 0 up to there, and moves as fast as it does later.
void TheGraphKeepsItsPace() {
    constexpr int kSteps = FigureUI::GraphShape::kSteps;
    for (const double seconds : {5.0, 20.0, 50.0}) {
        System::Readings st;
        st.valid = true;
        for (double at = 1000.0; at <= 1000.0 + seconds; at += 1.0) st.past.push_back({at, {0, 0, 0, 50.0f, 0, 0}});
        // Where it has come halfway up from 0, in seconds before its end.
        const auto rises = [&](double now) {
            const auto graph = g_testRenderer->system_.GraphOf(st, System::kDisk, now);
            const float half = 0.5f * (graph.line.front() + graph.line.back());
            const auto at = std::ranges::find_if(graph.line, [&](float y) { return y > half; }) - graph.line.begin();
            CHECK(graph.line.front() == 1.0f && graph.line.back() > 20.0f);
            CHECK(std::ranges::min(graph.line) > 0.999f && std::is_sorted(graph.line.begin(), graph.line.begin() + at, [](float a, float b) { return a < b - 0.001f; }));
            return (1.0f - FigureUI::PlaceOf(static_cast<size_t>(at), graph.shift)) * 60.0f;
        };
        const float before = rises(1000.0 + seconds), after = rises(1001.0 + seconds);
        CHECK(std::fabs(before - (static_cast<float>(seconds) - 1.8f)) < 60.0f / kSteps + 0.1f);
        CHECK(std::fabs(after - before - 1.0f) < 60.0f / kSteps + 0.01f);
    }
}
// As a bar opens, its color fills it from its level to the end, wherever the level goes on the way.
void TheColorFillsTheOpeningBar() {
    using FigureUI::Unfolding;
    CHECK(std::fabs(Unfolding({0.0f, 0.3f, 0.0f}).ColorEnd(200.0f) - 60.0f) < 0.001f && Unfolding({1.0f, 0.3f, 0.0f}).ColorEnd(200.0f) == 200.0f);
    CHECK(Unfolding({0.0f, 0.0f, 0.0f}).ColorEnd(200.0f) == 0.0f);
    for (const float level : {0.0f, 0.3f, 1.0f}) {
        float last = 0.0f;
        for (float open = 0.0f; open <= 1.0f; open += 0.05f) {
            const float end = Unfolding({open, level, 0.0f}).ColorEnd(200.0f);
            CHECK(end >= last && end <= 200.0f);
            last = end;
        }
    }
}
// There is a line every 15 seconds, a quarter of the width apart, and each moves left as fast as the graph.
void TheTimeLinesMoveWithTheGraph() {
    const auto before = System::View::TimeLinesAt(1070.0), after = System::View::TimeLinesAt(1071.0);
    const float width = System::View::kRight - System::View::kLeft;
    CHECK(before.size() == 4 && after.size() == 4);
    if (before.size() != 4 || after.size() != 4) return;
    for (size_t i = 0; i < 4; ++i) CHECK(std::fabs(before[i] - after[i] - width / 60.0f) < 0.01f);
    CHECK(std::fabs(before[1] - before[0] - width / 4.0f) < 0.01f);
}
// Wherever a time line falls between two pixels, it is as bright, so it doesn't flicker as it moves.
void TheTimeLinesDoNotFlicker() {
    for (const float thick : {0.7f, 0.875f, 1.05f, 1.4f, 2.1f, 3.5f}) {
        float least = 1e9f, most = 0.0f;
        for (int step = 0; step < 100; ++step) {
            const float middle = 200.0f + static_cast<float>(step) / 100.0f;
            const auto line = System::View::SoftLineAt(middle, thick);
            float sum = 0.0f, squares = 0.0f, balance = 0.0f;
            for (int i = 0; i < line.count; ++i) {
                const float strength = line.strength[static_cast<size_t>(i)];
                sum += strength, squares += strength * strength, balance += strength * (static_cast<float>(line.first + i) + 0.5f);
            }
            CHECK(std::fabs(sum / thick - 1.0f) < 0.01f && std::fabs(balance / sum - middle) < 0.15f);
            least = std::min(least, squares), most = std::max(most, squares);
        }
        CHECK(most < least * 1.02f);
    }
}
// Muting dims the volume slider bit by bit, and once dimmed it rests.
void MutingFadesTheVolume() {
    AppState state;
    state.media.Edit().available = true;
    state.media.Edit().title = L"Song";
    state.audio.Edit().level.reported = 0.6f;
    GoToTab(Tab::Media);
    const Activity open = ActivityForKind(IslandKind::Media, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    const auto& fade = g_testRenderer->media_.volumeMuted_;
    for (int i = 0; i < 60; ++i) Draw(state, open, std::nullopt);
    CHECK(fade.value == 0.0f);
    state.audio.Edit().muted.reported = true;
    Draw(state, open, std::nullopt);
    CHECK(fade.value > 0.0f && fade.value < 0.9f);
    for (int i = 0; i < 60; ++i) Draw(state, open, std::nullopt);
    CHECK(fade.value == 1.0f);
}
// Opening the player, the cover lands with the island.
void TheCoverLandsWithTheIsland() {
    AppState state;
    state.media.Edit().available = true;
    state.media.Edit().title = L"Song";
    GoToTab(Tab::Media);
    SpringValue width, height;
    width.Reset(230.0f);
    height.Reset(44.0f);
    Activity island = ActivityForKind(IslandKind::Media, {*g_testRenderer, state, g_testSettings, g_testNow});
    bool passed = false;
    for (int i = 0; i < 90; ++i) {
        width.target = i < 5 ? 230.0f : 380.0f;
        height.target = i < 5 ? 44.0f : 184.0f;
        width.StepSpring(0.01f, 0.44f, 0.74f);
        height.StepSpring(0.01f, 0.44f, 0.74f);
        g_testNow += 0.01;
        g_testRenderer->Render(state, g_testSettings, island, std::nullopt, 0.0f, width.value, height.value, false, false, g_testNow);
        if (height.value < 184.0f || std::exchange(passed, true)) continue;
        CHECK(g_testRenderer->artTrip_.at > 0.8f && g_testRenderer->artTrip_.at < 0.95f);   // still on its way, like the island
    }
    CHECK(passed && std::fabs(g_testRenderer->artTrip_.at - 1.0f) < 0.005f);
}
// Music that was paused for long closes to the clock. Its cover fades on the way there, and isn't on the clock at all.
void TheCoverFadesIntoTheClock() {
    AppState state;
    state.media.Edit().available = true;
    state.media.Edit().title = L"Song";
    GoToTab(Tab::Media);
    Media::g_ui.idle = true;
    const Activity island = ActivityForKind(IslandKind::Media, {*g_testRenderer, state, g_testSettings, g_testNow});
    SpringValue height;
    height.Reset(36.0f);
    float before = -1.0f, drop = 0.0f, last = 1.0f;
    for (int i = 0; i < 320; ++i) {
        height.target = i < 60 || i >= 200 ? 36.0f : 184.0f;
        height.StepSpring(0.01f, 0.44f, 0.86f);
        g_testNow += 0.01;
        g_testRenderer->Render(state, g_testSettings, island, std::nullopt, 0.0f, 380.0f, height.value, false, false, g_testNow);
        if (i < 200) continue;
        last = g_testRenderer->artOuterAlpha_;
        if (before >= 0.0f) drop = std::max(drop, before - last);
        before = last;
    }
    CHECK(last < 0.01f && drop < 0.2f);   // and never from one picture to the next
    Media::g_ui.idle = false;
    for (int i = 0; i < 60; ++i) g_testNow += 0.01, g_testRenderer->Render(state, g_testSettings, island, std::nullopt, 0.0f, 230.0f, 44.0f, false, false, g_testNow);
    CHECK(g_testRenderer->artOuterAlpha_ > 0.99f);   // and it is back with the music
}
// The clock on the music's pill comes and goes with its setting. The pill, the cover and the clock move together, without a jump
// also when it is changed again half way, an alert comes in between or the island opens.
void TheClockComesToTheMusic() {
    Settings settings = g_testSettings;
    settings.mediaPillClock = false;
    AppState state;
    Media::State& song = state.media.Edit();
    song.available = true, song.title = L"A Song", song.artist = L"Someone", song.endTicks = 2000000000;
    song.songStartedAt = 0.0;
    GoToTab(Tab::Media);
    Media::View& view = g_testRenderer->media_;
    IslandSprings springs;
    bool alert = false, open = false;
    float width = 0.0f, cover = 0.0f, widest = 0.0f, furthest = 0.0f, least = 1e9f;   // the largest steps, and the least room beside the cover
    const auto run = [&](int frames) {
        widest = furthest = 0.0f, least = 1e9f;
        for (int i = 0; i < frames; ++i) {
            const PillContext c{*g_testRenderer, state, settings, g_testNow};
            const Activity main = ActivityForKind(alert ? IslandKind::Notification : IslandKind::Media, c, false, open);
            const std::optional<Activity> side = alert ? std::optional(ActivityForKind(IslandKind::Media, c, true)) : std::nullopt;
            springs.Aim({main.width, main.height}, side, SizeScale(settings));
            springs.Step(0.01f);
            g_testNow += 0.01;
            g_animating = Motion::None;
            g_testRenderer->Render(state, settings, main, springs.Beside(), springs.Side(), springs.Size().width, springs.Size().height, false, false, g_testNow);
            const float w = springs.Size().width / SizeScale(settings), at = view.MeasureMediaPill(settings).sectionWidth;
            if (i > 0) widest = std::max(widest, std::fabs(w - width)), furthest = std::max(furthest, std::fabs(at - cover));
            if (!alert && !open) least = std::min(least, w - at);
            width = w, cover = at;
        }
    };
    const auto still = [&] { return g_animating == Motion::None && !springs.Moving(); };
    run(250);
    const float without = width;
    CHECK(cover == 0.0f && still());
    settings.mediaPillClock = true;
    run(1);
    CHECK(cover < 5.0f);   // it doesn't pop up
    // The cover is as far along as the pill is all the way, a small swing past the end included.
    const float whole = view.MeasureMediaPill(settings).fullWidth, wider = whole + MediaPillLayout::kClockedWidth - MediaPillLayout::kBaseWidth;
    float apart = 0.0f, past = 0.0f;
    for (int i = 0; i < 100; ++i) {
        run(1);
        apart = std::max(apart, std::fabs((width - without) / wider - cover / whole)), past = std::max(past, cover / whole);
    }
    CHECK(apart < 0.05f && past > 1.005f && past < 1.06f);
    if (apart >= 0.05f) std::printf("  %.3f apart, %.3f at most\n", apart, past);
    run(100);
    const float with = width, section = cover;
    CHECK(with > without && section > 40.0f && still());
    CHECK(least > MediaPillLayout::kClockedWidth - 2.0f);   // there is always room for the cover and the waveform
    settings.mediaPillClock = false;
    run(200);
    CHECK(std::fabs(width - without) < 0.1f && cover == 0.0f && widest < 4.0f && furthest < 0.07f * section && still());   // the clock is wider at 11:35 than at 9:05
    // Changed again before it is there.
    for (int i = 0; i < 6; ++i) {
        settings.mediaPillClock = !settings.mediaPillClock;
        run(12);
        CHECK(widest < 6.0f && furthest < 0.09f * section);
    }
    // An alert comes while the clock does: the music beside it has none. When it has gone, the clock is there.
    settings.mediaPillClock = true;
    run(10);
    alert = true;
    state.alerts.Edit().notification = {.active = true, .app = L"Mail", .title = L"Hello", .shownAt = g_testNow, .expiresAt = 1e9};
    run(200);
    CHECK(springs.Beside() && std::fabs(springs.Beside()->width - MediaPillLayout::kBaseWidth * SizeScale(settings)) < 0.5f);
    alert = false;
    run(250);
    CHECK(std::fabs(width - with) < 0.1f && cover == section && still());
    // Turned off while an alert is up: nothing is left of it after that.
    alert = true;
    run(100);
    settings.mediaPillClock = false;
    run(100);
    alert = false;
    run(250);
    CHECK(std::fabs(width - without) < 0.1f && cover == 0.0f && still());
    // The island opens half way, and closes on the pill with its clock.
    settings.mediaPillClock = true;
    run(10);
    open = true;
    run(200);
    open = false;
    run(250);
    CHECK(std::fabs(width - with) < 0.1f && cover == section && still());
    // With lyrics on it, the pill has their width all along.
    settings.mediaPillClock = false, settings.collapsedLyrics = true;
    state.lyrics.Edit() = {.hasData = true, .synced = true, .matchedTitle = L"A Song", .matchedArtist = L"Someone",
                           .lines = Lyrics::LyricsLines(std::vector<Lyrics::LyricsLine>{{0, L"These are the words"}})};
    run(250);
    CHECK(std::fabs(width - Media::kCollapsedLyricsWidth) < 0.1f);
    settings.mediaPillClock = true;
    run(200);
    CHECK(std::fabs(width - MediaLayout::kExpandedWidth) < 0.1f && widest < 6.0f && still());
    // Without animations, it is there at once, and gone once it has faded.
    g_reduceMotion = true;
    settings.mediaPillClock = false;
    run(30);
    CHECK(cover == 0.0f);
    settings.mediaPillClock = true;
    run(2);
    CHECK(cover == section);
    g_reduceMotion = false;
}
// A title can be whole on the pill and too long for the player, or the other way round. It changes over on the way, also
// when it has scrolled a good deal by then.
void ALongTitleTravelsWithoutAJump() {
    const auto fly = [](const wchar_t* name, bool clock, int rest) {
        Settings settings = g_testSettings;
        settings.keepPillTitle = true;
        settings.collapsedLyrics = false;
        settings.mediaPillClock = clock;
        AppState state;
        Media::State& song = state.media.Edit();
        song.available = true;
        song.playing.reported = true;
        song.title = name;
        GoToTab(Tab::Media);
        const PillContext c{*g_testRenderer, state, settings, g_testNow};
        const Activity pill = ActivityForKind(IslandKind::Media, c), open = ActivityForKind(IslandKind::Media, c, false, true);
        const MarqueeLayoutCache& title = g_testRenderer->titles_.marqueeTitleCache_;
        SpringValue width, height;
        width.Reset(pill.width);
        height.Reset(pill.height);
        float offset = 0.0f, scrolls = 0.0f, jump = 0.0f, flip = 0.0f;
        bool seen = false;
        const auto to = [&](const Activity& size, int frames) {
            width.target = size.width, height.target = size.height;
            for (int i = 0; i < frames; ++i) {
                width.StepSpring(0.01f, 0.44f, 0.9f);
                height.StepSpring(0.01f, 0.44f, 0.9f);
                g_testNow += 0.01;
                g_testRenderer->Render(state, settings, size, std::nullopt, 0.0f, width.value, height.value, false, false, g_testNow);
                if (title.text != name) continue;
                const float cycle = title.metrics.widthIncludingTrailingWhitespace + ScrollingText::kMarqueeGap;
                const float by = std::fabs(title.offset - offset);
                if (seen) jump = std::max(jump, std::min(by, std::fabs(cycle - by))), flip = std::max(flip, std::fabs(title.scrolls - scrolls));
                offset = title.offset, scrolls = title.scrolls;
                seen = true;
            }
        };
        to(pill, rest);
        to(open, 100);
        const float inPlayer = title.scrolls;
        to(open, rest);
        to(pill, 100);
        CHECK(jump < 12.0f && flip < 0.12f);
        if (jump >= 12.0f || flip >= 0.12f) std::printf("  %ls, clock %d, after %d: jump %.1f, flip %.2f\n", name, clock, rest, jump, flip);
        return inPlayer;
    };
    // Whole on the pill, cut off in the player; with the clock beside it, too long there and whole in the player.
    for (const int rest : {20, 500, 900}) {
        CHECK(fly(L"A title that is only just too long", false, rest) == 1.0f);
        CHECK(fly(L"A title that nearly fills it", true, rest) == 0.0f);
        CHECK(fly(L"A video whose title is a good deal longer than the pill is wide", false, rest) == 1.0f);
    }
}
// Beside the lyrics, the play buttons sit next to the title. The speaker and the lyrics button stay where they were, so
// the same spot leads back.
void TheLyricsHaveTheirOwnControls() {
    AppState state;
    Media::State& song = state.media.Edit();
    song.available = song.shuffleSupported = song.repeatSupported = true;
    song.title = L"Song";
    song.artist = L"Someone";
    song.sourceAppUserModelId = L"player";
    song.endTicks = 2000000000;
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Media);
    const Activity open = ActivityForKind(IslandKind::Media, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    const auto spot = [&](HitKind kind, int index) -> std::optional<D2D1_POINT_2F> {
        for (const HitRegion& r : std::vector<HitRegion>(g_store.hits.regions)) {
            if (r.kind == kind && r.index == index) return D2D1_POINT_2F{(r.l + r.r) * 0.5f, (r.t + r.b) * 0.5f - g_pillClientRect.top};
        }
        return std::nullopt;
    };
    const auto show = [&](bool lyrics) {
        Media::g_ui.lyricsOpen = lyrics;
        for (int i = 0; i < 90; ++i) Draw(state, open, std::nullopt);
    };
    show(false);
    const auto button = spot(HitKind::LyricsButton, 0), speaker = spot(HitKind::Transport, 5), play = spot(HitKind::Transport, 1);
    CHECK(button && speaker && play && spot(HitKind::Transport, 3) && spot(HitKind::Transport, 4));
    show(true);
    CHECK(!spot(HitKind::Transport, 3) && !spot(HitKind::Transport, 4));
    const auto button2 = spot(HitKind::LyricsButton, 0), speaker2 = spot(HitKind::Transport, 5), play2 = spot(HitKind::Transport, 1);
    // The timeline takes the pointer only when the player lets it be moved.
    CHECK(button2 && speaker2 && play2 && !spot(HitKind::Scrubber, 0));
    state.media.Edit().seekSupported = true;
    for (int i = 0; i < 3; ++i) Draw(state, open, std::nullopt);
    CHECK(spot(HitKind::Scrubber, 0));
    if (button2 && speaker2 && play2) {
        CHECK(std::fabs(button2->x - button->x) < 1.0f && std::fabs(button2->y - button->y) < 8.0f);
        CHECK(std::fabs(speaker2->x - speaker->x) < 1.0f && std::fabs(speaker2->y - speaker->y) < 8.0f);
        CHECK(play2->y < play->y - 80.0f);
    }
    show(false);
    // Pressed on one button and let go on another: neither.
    const auto pixel = [&](int index) -> LPARAM {
        for (const HitRegion& r : std::vector<HitRegion>(g_store.hits.regions)) {
            if (r.kind == HitKind::Transport && r.index == index) return MAKELPARAM(static_cast<int>((r.l + r.r) * 0.5f), static_cast<int>((r.t + r.b) * 0.5f));
        }
        return 0;
    };
    Tools::g_ui.holdClosed = false;
    StateStore::app.media = state.media;
    PublishState();
    const bool shuffled = StateStore::app.media->shuffle.Shown();
    OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, pixel(4));
    OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, pixel(3));
    CHECK(StateStore::app.media->shuffle.Shown() == shuffled);
    OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, pixel(3));
    OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, pixel(3));
    CHECK(StateStore::app.media->shuffle.Shown() != shuffled);
}
// The button is there for songs that have lyrics, and the pane never stays open with nothing to show.
void NobodyIsLeftWithoutLyrics() {
    AppState state;
    Media::State& song = state.media.Edit();
    song.available = song.shuffleSupported = true;
    song.artist = L"Someone", song.sourceAppUserModelId = L"player", song.endTicks = 2000000000;
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Media);
    const Settings before = g_testSettings;
    g_testSettings.collapsedLyrics = false;
    const Activity open = ActivityForKind(IslandKind::Media, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    enum Found { Looking, Yes, No };
    const auto play = [&](const wchar_t* title, Found found) {
        state.media.Edit().title = title;
        Lyrics::State& lyrics = state.lyrics.Edit() = {.hasData = found == Yes, .synced = true, .fetching = found == Looking, .matchedTitle = title, .matchedArtist = L"Someone"};
        if (found == Yes) lyrics.lines = Lyrics::LyricsLines(std::vector<Lyrics::LyricsLine>{{0, L"A line"}});
    };
    const auto wait = [&](double seconds) { for (const double until = g_testNow + seconds; g_testNow < until;) Draw(state, open, std::nullopt); };
    const auto button = [&] { return RegionOf(g_store.hits.regions, {HitKind::LyricsButton, 0}) != nullptr; };
    play(L"One", Yes);
    wait(1.0);
    CHECK(button());
    play(L"Two", Looking);                                 // it doesn't come and go with every song
    wait(1.0);
    CHECK(button());
    play(L"Two", No);
    wait(1.0);
    CHECK(!button());
    play(L"Three", Looking);
    wait(1.0);
    CHECK(!button());
    // Opened from the menu meanwhile, they can be closed again.
    Media::g_ui.lyricsOpen = true;
    wait(1.0);
    CHECK(button());
    Media::g_ui.lyricsOpen = false;
    wait(1.0);
    CHECK(!button());
    // It is looked for all the same, or the button would never be back.
    Lyrics::g_lyricsShownAt = 0.0;
    wait(0.1);
    CHECK(Lyrics::g_lyricsShownAt > 0.0);
    play(L"Three", Yes);
    wait(1.0);
    CHECK(button());

    Media::g_ui.lyricsOpen = true;
    wait(1.0);
    CHECK(Media::g_ui.lyricsOpen);
    play(L"Four", Looking);
    wait(2.0);
    CHECK(Media::g_ui.lyricsOpen);                         // they may be about to come
    play(L"Four", No);
    wait(1.0);
    CHECK(!Media::g_ui.lyricsOpen && !button());
    // An answer that doesn't come.
    play(L"Five", Yes);
    Media::g_ui.lyricsOpen = true;
    wait(1.0);
    play(L"Six", Looking);
    wait(8.0);
    CHECK(Media::g_ui.lyricsOpen);
    wait(5.0);
    CHECK(!Media::g_ui.lyricsOpen);
    // Nor is there one to click on for what isn't music.
    play(L"Seven", Yes);
    state.media.Edit().shuffleSupported = false;
    wait(1.0);
    CHECK(!button());
    // Turned off while they are open, they close as they do with the button, and the button fades.
    state.media.Edit().shuffleSupported = true;
    play(L"Eight", Yes);
    Media::g_ui.lyricsOpen = true;
    wait(2.0);
    const auto mix = [] { return g_testRenderer->media_.lyricsPaneMixLin_.value; };
    CHECK(mix() > 0.99f && button());
    g_testSettings.lyricsButton = false;
    float last = mix();
    for (int i = 0; i < 90; ++i) {
        g_testNow += 1.0 / 60.0;
        g_testRenderer->Render(state, g_testSettings, open, std::nullopt, 0.0f, open.width, open.height, false, false, g_testNow);
        CHECK(last - mix() < 0.25f && !button());
        last = mix();
    }
    CHECK(last < 0.01f && !Media::g_ui.lyricsOpen);
    Media::g_ui.lyricsOpen = false;
    g_testSettings = before;
}
// Without weather, the last reading stays, for the pill and the tab to fade out with. Another city or unit begins anew.
void TurningTheWeatherOffKeepsWhatFadesOut() {
    const auto published = g_publishedSettings;
    const auto kept = StateStore::app.weather;
    const auto weatherAfter = [](bool on, const wchar_t* city) {
        Settings was;
        was.weather = true, was.weatherCity = L"Oslo";
        Settings now = was;
        now.weather = on, now.weatherCity = city;
        StateStore::app.weather.Edit().hasData = true;
        TellWhatChanged(was, now);
        ApplyEvents();
        return StateStore::app.weather->hasData;
    };
    CHECK(weatherAfter(false, L"Oslo") && weatherAfter(false, L"Rome"));
    CHECK(!weatherAfter(true, L"Rome"));
    Settings off;
    off.weather = false;
    StateStore::app.weather.Edit().hasData = true;
    TellWhatChanged(off, Settings{});   // on again: what it was may be long ago, or of another city
    ApplyEvents();
    CHECK(!StateStore::app.weather->hasData);
    StateStore::app.weather = kept;
    g_publishedSettings = published;
    PublishState();
}
// Better lyrics for the same song: the old ones fade out, and the new ones are at the line that is sung. The same ones once more
// change nothing.
void BetterLyricsTakeOver() {
    AppState state;
    Media::State& song = state.media.Edit();
    song.available = song.shuffleSupported = true;
    song.title = L"Song", song.artist = L"Someone", song.sourceAppUserModelId = L"player", song.endTicks = 2000000000, song.positionTicks = 450000000;
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Media);
    const Activity open = ActivityForKind(IslandKind::Media, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    const auto found = [&](const std::wstring& words, bool synced) {
        std::vector<Lyrics::LyricsLine> lines;
        for (int i = 0; i < 8; ++i) lines.push_back({.timeMs = synced ? i * 10000 : -1, .text = words});
        state.lyrics.Edit() = {.hasData = true, .synced = synced, .matchedTitle = L"Song", .matchedArtist = L"Someone", .lines = Lyrics::LyricsLines(std::move(lines))};
    };
    const auto frames = [&](int count) { for (int i = 0; i < count; ++i) Draw(state, open, std::nullopt); };
    Media::g_ui.lyricsOpen = true;
    const Lyrics::LyricList& list = g_testRenderer->media_.lyricsPane_;
    const Lyrics::LyricsSwap& swap = g_testRenderer->media_.lyricsPaneSwap_;
    const auto shows = [](const Lyrics::LyricList& which, size_t letters) {
        return !which.layouts.empty() && std::ranges::all_of(which.layouts, [&](const auto& line) { return line.second.length == letters; });
    };
    found(L"Old", false);
    frames(90);
    CHECK(shows(list, 3) && list.highlight == -1);
    found(L"Better", true);
    frames(2);
    CHECK(shows(list, 6) && list.highlight == 4 && list.scrollPos == 4.0f);
    CHECK(swap.prev.what == Lyrics::LyricsShows::List && swap.prev.list.plain && shows(swap.prevList, 3));
    frames(90);
    found(L"Other words", true);
    frames(2);
    CHECK(shows(list, 11) && swap.prev.what == Lyrics::LyricsShows::List && shows(swap.prevList, 6));
    frames(90);
    found(L"Other words", true);
    frames(2);
    CHECK(shows(list, 11) && swap.prev.what == Lyrics::LyricsShows::Nothing);
    Media::g_ui.lyricsOpen = false;
    g_store.tabs.mediaViewActive = false;
}
// Lyrics without times stay at the top, and that is where they fade out from when the song changes: not from where the
// ones before had scrolled to.
void PlainLyricsLeaveFromTheTop() {
    AppState state;
    Media::State& song = state.media.Edit();
    song.available = song.shuffleSupported = true;
    song.title = L"Song", song.artist = L"Someone", song.sourceAppUserModelId = L"player", song.endTicks = 2000000000;
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Media);
    const Activity open = ActivityForKind(IslandKind::Media, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    const auto lyrics = [&](const wchar_t* title, bool synced) {
        song.title = title;
        Lyrics::State& found = state.lyrics.Edit();
        found.matchedTitle = title, found.matchedArtist = L"Someone", found.hasData = true, found.synced = synced;
        std::vector<Lyrics::LyricsLine> lines;
        for (int i = 0; i < 8; ++i) lines.push_back({.timeMs = synced ? i * 10000 : -1, .text = L"A line"});
        found.lines = Lyrics::LyricsLines(std::move(lines));
        for (int i = 0; i < 90; ++i) Draw(state, open, std::nullopt);
    };
    Media::g_ui.lyricsOpen = true;
    song.positionTicks = 450000000;
    lyrics(L"Song", true);
    const Lyrics::LyricList& list = g_testRenderer->media_.lyricsPane_;
    CHECK(list.scrollPos > 3.0f);
    lyrics(L"Plain", false);
    CHECK(list.scrollPos == 0.0f && list.highlight == -1);
    song.positionTicks = 0;
    lyrics(L"Song", true);
    CHECK(list.scrollPos == 0.0f && list.highlight == 0);
    // They have no time to go by, so the wheel scrolls them.
    const auto wasOpen = wil::scope_exit([was = std::exchange(g_store.view.open, true)] { g_store.view.open = was; });
    lyrics(L"Plain", false);
    POINT at = {};
    for (const HitRegion& r : g_store.hits.regions) if (r.kind == HitKind::LyricsList) at = {static_cast<LONG>((r.l + r.r) * 0.5f), static_cast<LONG>((r.t + r.b) * 0.5f)};
    CHECK(at.x > 0 && !CursorOver(at.x, at.y, g_testSettings));
    ClientToScreen(g_testWindow, &at);
    const auto turn = [&](int delta) {
        OverlayWndProc(g_testWindow, WM_MOUSEWHEEL, MAKEWPARAM(0, delta), MAKELPARAM(at.x, at.y));
        for (int i = 0; i < 40; ++i) Draw(state, open, std::nullopt);
    };
    g_store.tabs.wheelAt = NowSeconds();   // it only got there by turning the tabs
    turn(-10);
    CHECK(list.scrollPos == 0.0f);
    g_store.tabs.wheelAt = -10.0, g_store.tabs.wheelFrom.reset();
    Sleep(300);
    turn(-120);
    const float one = list.scrollPos;
    CHECK(one > 20.0f && CurrentTab(g_testSettings) == Tab::Media);
    for (int i = 0; i < 20; ++i) turn(-120);
    const float end = list.scrollPos;
    turn(-120);
    CHECK(end > one && list.scrollPos == end && CurrentTab(g_testSettings) == Tab::Media);
    turn(120);
    CHECK(list.scrollPos < end);
    // The island closes and opens again: they are where they were left.
    const float left = list.scrollPos;
    Draw(state, ActivityForKind(IslandKind::Media, {*g_testRenderer, state, g_testSettings, g_testNow}), std::nullopt);
    g_testNow += 2.0;
    for (int i = 0; i < 40; ++i) Draw(state, open, std::nullopt);
    CHECK(left > 20.0f && list.scrollPos == left);
    lyrics(L"Another", false);
    CHECK(list.scrollPos == 0.0f);
    // Those with times go by the song, and the wheel only looks further: a few seconds later they are back. Over the first or
    // the last, it doesn't turn the tabs either.
    song.positionTicks = 0;
    lyrics(L"Song", true);
    for (int i = 0; i < 2; ++i) OverlayWndProc(g_testWindow, WM_MOUSEWHEEL, MAKEWPARAM(0, -120), MAKELPARAM(at.x, at.y));
    for (int i = 0; i < 20; ++i) Draw(state, open, std::nullopt);   // two seconds
    CHECK(Lyrics::g_browse.on && std::fabs(list.scrollPos - 2.0f) < 0.05f && list.highlight == 0 && CurrentTab(g_testSettings) == Tab::Media);
    turn(120), turn(120), turn(120);
    CHECK(list.scrollPos < 0.05f && CurrentTab(g_testSettings) == Tab::Media);
    g_testNow += 4.0;
    turn(-120), turn(-120);
    g_testNow += 3.0;
    for (int i = 0; i < 40; ++i) Draw(state, open, std::nullopt);
    CHECK(!Lyrics::g_browse.on && list.scrollPos < 0.05f);
    lyrics(L"Plain", false);
    CHECK(!Lyrics::g_browse.By(1.0f));   // nothing of them is left for lyrics without times
    Media::g_ui.lyricsOpen = false;
    Draw(state, open, std::nullopt);
}
// A click that leads to a tab further away goes straight there; the wheel still passes the ones in between.
void AJumpSkipsTheTabsBetween() {
    const std::vector<Tab> tabs{Tab::Clock, Tab::Calendar, Tab::Weather, Tab::Toggles, Tab::Control};
    std::set<Tab> drawn;
    TabStrip strip(*g_testRenderer);
    const auto frames = [&](int to, int count) {
        for (int i = 0; i < count; ++i) {
            g_testNow += 0.016;
            BeginFrame(g_testNow);
            strip.Draw(to, tabs, D2D1::RectF(0, 0, 380, 184), [&](Tab tab) { drawn.insert(tab); });
        }
    };
    g_testRenderer->target_->BeginDraw();
    frames(1, 5);
    drawn.clear();
    frames(4, 100);
    CHECK((drawn == std::set<Tab>{Tab::Calendar, Tab::Control}));
    drawn.clear();
    frames(1, 100);
    CHECK((drawn == std::set<Tab>{Tab::Calendar, Tab::Control}));
    drawn.clear();
    frames(2, 3);
    frames(3, 3);
    frames(4, 100);
    CHECK(drawn.contains(Tab::Weather) && drawn.contains(Tab::Toggles));
    // Turned round on the way: it goes on from there.
    frames(1, 5);
    drawn.clear();
    frames(2, 100);
    CHECK(drawn.contains(Tab::Weather));
    drawn.clear();
    frames(2, 1);
    CHECK(drawn == std::set<Tab>{Tab::Weather});
    g_testRenderer->target_->EndDraw();
}
// The tabs change while the island is open: a player that closes, a tab that is switched off. The page in view stays, or
// leaves like any other.
void ATabComesAndGoesSmoothly() {
    std::vector<Tab> tabs{Tab::Clock, Tab::Media, Tab::Weather, Tab::Control};
    std::set<Tab> drawn;
    TabStrip strip(*g_testRenderer);
    const auto frames = [&](Tab to, int count) {
        for (int i = 0; i < count; ++i) {
            g_testNow += 0.016;
            BeginFrame(g_testNow);
            strip.Draw(FindTab(tabs, to), tabs, D2D1::RectF(0, 0, 380, 184), [&](Tab tab) { drawn.insert(tab); });
        }
    };
    g_testRenderer->target_->BeginDraw();
    frames(Tab::Weather, 5);
    drawn.clear();
    std::erase(tabs, Tab::Media);   // not the one in view: nothing moves
    frames(Tab::Weather, 2);
    CHECK(drawn == std::set<Tab>{Tab::Weather} && !g_testRenderer->tabAnimating_);
    std::erase(tabs, Tab::Weather);   // this one is
    frames(Tab::Clock, 2);
    CHECK((drawn == std::set<Tab>{Tab::Weather, Tab::Clock}) && strip.Leaving(Tab::Weather));
    frames(Tab::Clock, 100);
    CHECK(!strip.Leaving(Tab::Weather));
    drawn.clear();
    tabs.insert(tabs.begin(), Tab::Media);
    frames(Tab::Clock, 2);
    CHECK(drawn == std::set<Tab>{Tab::Clock} && !g_testRenderer->tabAnimating_);
    std::erase(tabs, Tab::Control);   // and one below it
    frames(Tab::Clock, 1);
    CHECK(drawn == std::set<Tab>{Tab::Clock});
    g_testRenderer->target_->EndDraw();
}
// A long list on the reminders page keeps the wheel there, not on the calendar.
void TheWheelLeavesTheCalendar() {
    Tools::g_ui.reminderScroll.Lay(400.0f, 100.0f);
    GoToTab(Tab::Control);
    CHECK(Tools::ListUnder(Tools::ToolHit::kReminderTick) != nullptr);
    GoToTab(Tab::Calendar);
    CHECK(Tools::ListUnder(Tools::ToolHit::kReminderTick) == nullptr);
    Tools::g_ui.reminderScroll = {};
}
// Nothing on screen may keep the island drawing once it has settled, and a change after a long rest still moves.
void AStillIslandStopsDrawing() {
    AppState state;
    state.tools = StateStore::app.tools;   // as Draw() has them
    state.media.Edit().available = true;
    state.media.Edit().title = L"Song";
    state.media.Edit().artist = L"Someone";
    state.media.Edit().sourceAppUserModelId = L"player";
    state.media.Edit().endTicks = 2000000000;
    const PillContext c{*g_testRenderer, state, g_testSettings, g_testNow};
    const Activity open = ActivityForKind(IslandKind::Media, c, false, true);
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    auto settles = [&] {
        for (int i = 0; i < 200; ++i) {
            g_animating = Motion::None;
            Draw(state, open, std::nullopt);
            g_animating = Motion::None;
            g_testNow += 0.02;
            g_testRenderer->Render(state, g_testSettings, open, std::nullopt, 0.0f, open.width, open.height, false, false, g_testNow);
            if (g_animating == Motion::None) return true;
        }
        return false;
    };
    for (Tab tab : {Tab::Media, Tab::Control, Tab::Toggles, Tab::System}) {
        GoToTab(tab);
        CHECK(settles());
    }
    GoToTab(Tab::Toggles);
    CHECK(settles());
    g_testNow += 60.0;   // nobody touched it for a minute
    g_store.pointer.hovered = Spot{HitKind::Toggle, 0};
    g_animating = Motion::None;
    g_testRenderer->Render(state, g_testSettings, open, std::nullopt, 0.0f, open.width, open.height, false, false, g_testNow);
    CHECK(g_animating == Motion::Full);
    g_store.pointer.hovered = Spot{};
}

void TheCollapsedClockCanGoWithoutTheWeather() {
    AppState state;
    Settings with = g_testSettings, without = g_testSettings;
    with.weather = without.weather = true;
    without.weatherInPill = false;
    const auto measure = [&](const Settings& settings, double at) {   // as it is once nothing moves
        g_testRenderer->idle_.weatherSlot_.room.Forget(), g_testRenderer->idle_.rainSlot_.room.Forget();
        SkipFrame(), SkipFrame();
        g_frame.now += 1.0;
        return g_testRenderer->idle_.Measure(state, settings, at);
    };
    const IdleStripMetrics a = measure(with, g_testNow), b = measure(without, g_testNow);
    CHECK(a.weatherShown == 0.0f && a.totalWidth == b.totalWidth);   // nothing to show until it has loaded

    Weather::Snapshot& w = state.weather.Edit();
    w.hasData = true;
    w.lastUpdated = g_testNow;
    const IdleStripMetrics loaded = measure(with, g_testNow);
    CHECK(loaded.weatherShown == 1.0f && loaded.totalWidth > b.totalWidth && measure(without, g_testNow).weatherShown == 0.0f);

    // The note about rain has a switch of its own.
    w.hours[0] = {.minutes = Weather::MinutesNow(w.utcOffsetMin) + 60, .chanceRain = 90};
    w.hourCount = 1;
    CHECK(!g_testRenderer->weather_.RainAlertLabel(w, with, g_testNow).empty());
    CHECK(g_testRenderer->weather_.RainAlertLabel(w, without, g_testNow).empty());
    // It is beside the temperature, which stays where it is, and the pill is as wide at any time.
    const IdleStripMetrics rain = measure(with, g_testNow);
    CHECK(rain.weatherTempWidth == loaded.weatherTempWidth && rain.rainShown == 1.0f && rain.totalWidth > loaded.totalWidth + 60.0f);
    CHECK(measure(with, g_testNow + 7.0).totalWidth == rain.totalWidth);
    with.weatherRainNote = false;
    CHECK(g_testRenderer->weather_.RainAlertLabel(w, with, g_testNow).empty());
    CHECK(measure(with, g_testNow).weatherShown == 1.0f);   // the temperature stays
    // Not updated for an hour, it isn't there.
    w.lastUpdated = g_testNow - 3700.0;
    const IdleStripMetrics old = measure(with, g_testNow);
    CHECK(old.weatherShown == 0.0f && old.totalWidth == b.totalWidth);
}

// It fades in when it has loaded, but is simply there on an island that comes back.
void TheWeatherFadesIntoTheClosedPill() {
    AppState state;
    Settings settings = g_testSettings;
    settings.weather = settings.weatherInPill = true;
    const auto draw = [&](double after) {
        g_testNow += after;
        const Activity pill = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow});
        g_testRenderer->Render(state, settings, pill, std::nullopt, 0.0f, pill.width, pill.height, false, false, g_testNow);
        return g_testRenderer->idle_.weatherSlot_.seen.value;
    };
    for (int i = 0; i < 40; ++i) draw(0.05);   // until the page before it has gone
    CHECK(draw(0.02) == 0.0f);
    state.weather.Edit().hasData = true;
    state.weather.Edit().lastUpdated = g_testNow;
    float most = 0.0f, before = 0.0f;
    for (int i = 0; i < 90; ++i) {
        const float seen = draw(1.0 / 60.0);
        most = std::max(most, seen - std::exchange(before, seen));
    }
    CHECK(most > 0.0f && most < 0.1f);
    CHECK(draw(0.05) == 1.0f);
    CHECK(draw(5.0) == 1.0f);
    // It fades out again when it hasn't been updated for an hour, and comes back with the next reading.
    state.weather.Edit().lastUpdated = g_testNow - 3700.0;
    const float going = draw(0.02);
    CHECK(going > 0.5f && going < 1.0f);
    for (int i = 0; i < 30; ++i) draw(0.05);
    CHECK(draw(0.05) == 0.0f && g_testRenderer->idle_.weatherSlot_.room.value == 0.0f);
    state.weather.Edit().lastUpdated = g_testNow;
    for (int i = 0; i < 30; ++i) draw(0.05);
    CHECK(draw(0.05) == 1.0f);
}

// What leaves the closed pill fades in full, and the pill closes over it halfway through. All of them do so alike.
void WhatLeavesTheClosedPillFadesInFull() {
    enum { DateBefore, DateAfter, TheWeather, AnotherCity, TheRain, TheBattery, ClockBesideMusic, kAll };
    IdleStrip& strip = g_testRenderer->idle_;
    const auto seen = [&](int what) -> float {
        switch (what) {
            case DateBefore: case DateAfter: return strip.dateSlots_[what].shown;
            case TheRain: return strip.rainSlot_.shown;
            case TheBattery: return strip.batterySlot_.shown;
            case ClockBesideMusic: return g_testRenderer->media_.pillClock_.shown;
            default: return strip.weatherSlot_.shown;
        }
    };
    for (int what = 0; what < kAll; ++what) {
        AppState with;
        Settings on = g_testSettings;
        on.weather = true, on.weatherInPill = on.weatherRainNote = on.mediaPillClock = on.collapsedLyrics = false;
        on.dateInPill = PillDate::Off, on.batteryInPill = PillBattery::Off;
        Weather::Snapshot& w = with.weather.Edit();
        w.hasData = true, w.lastUpdated = g_testNow;
        w.hours[0] = {.minutes = Weather::MinutesNow(w.utcOffsetMin) + 60, .chanceRain = 90}, w.hourCount = 1;
        with.alerts.Edit().battery = {.percent = 76};
        Settings off = on;
        if (what == DateBefore || what == DateAfter) on.dateInPill = what == DateBefore ? PillDate::Before : PillDate::After;
        if (what == TheWeather || what == AnotherCity || what == TheRain) on.weatherInPill = true;
        if (what == TheRain) on.weatherRainNote = off.weatherInPill = true;
        if (what == TheBattery) on.batteryInPill = PillBattery::On;
        if (what == ClockBesideMusic) {
            on.mediaPillClock = true;
            Media::State& song = with.media.Edit();
            song.available = true, song.title = L"A Song", song.endTicks = 2000000000, song.songStartedAt = 0.0;
        }
        AppState without = with;
        if (what == AnotherCity) off = on, without.weather.Edit() = {};
        const IslandKind kind = what == ClockBesideMusic ? IslandKind::Media : IslandKind::Idle;
        IslandSprings springs;
        const auto frame = [&](bool there) {
            const Settings& settings = there ? on : off;
            const AppState& state = there ? with : without;
            const Activity pill = ActivityForKind(kind, {*g_testRenderer, state, settings, g_testNow});
            g_testNow += 1.0 / 60.0;
            springs.Aim({pill.width, pill.height}, std::nullopt, SizeScale(settings));
            springs.Step(1.0f / 60.0f);
            g_testRenderer->Render(state, settings, pill, std::nullopt, 0.0f, springs.Size().width, springs.Size().height, false, false, g_testNow);
        };
        for (const bool less : {false, true}) {
            g_reduceMotion = less;
            for (int i = 0; i < 90; ++i) frame(true);
            CHECK(seen(what) == 1.0f);
            g_testNow += 20.0;   // at rest, no frames are drawn, and it leaves no sooner for that
            const float wide = springs.Size().width;
            float before = 1.0f, most = 0.0f;
            int gone = 0, closes = 0;
            for (int i = 1; i <= 60; ++i) {
                frame(false);
                most = std::max(most, before - seen(what)), before = seen(what);
                if (!gone && before <= 0.01f) gone = i;
                if (!closes && springs.Size().width < wide - 0.5f) closes = i;
            }
            const bool faded = most < 0.16f && gone >= 12 && gone <= 15, closed = less ? closes >= gone - 1 && closes <= gone + 3 : closes >= 6 && closes <= 9;
            CHECK(faded && closed);
            if (!faded || !closed) std::printf("  %d, %d: steps of %.2f, gone after %d, closes at %d\n", what, less, most, gone, closes);
        }
        g_reduceMotion = false;
        // Called back and sent off on its way, it only turns round.
        for (int i = 0; i < 90; ++i) frame(true);
        float before = seen(what), most = 0.0f;
        bool there = true;
        for (const int frames : {5, 4, 9, 7, 12, 3, 20, 14, 8, 90}) {
            there = !there;
            for (int i = 0; i < frames; ++i) frame(there), most = std::max(most, std::fabs(seen(what) - std::exchange(before, seen(what))));
        }
        CHECK(there && most < 0.25f && seen(what) == 1.0f);
        if (most >= 0.25f) std::printf("  %d: turning round, steps of %.2f\n", what, most);
    }
}

// Dropped at once, as when there is no battery any more, it takes no room afterward either.
void WhatIsDroppedTakesNoRoom() {
    PillSlot slot;
    for (int i = 0; i < 60; ++i) BeginFrame(g_frame.now + 1.0 / 60.0), slot.Room(true), slot.Seen(1.0f);
    CHECK(slot.shown == 1.0f && slot.Takes() == 1.0f);
    slot.Gone();
    for (int i = 0; i < 5; ++i) {
        CHECK(slot.Room(false) == 0.0f && slot.Takes() == 0.0f);
        BeginFrame(g_frame.now + 1.0 / 60.0);
    }
}
// While the pill closes over the battery, an alert takes its place. What fades out under that goes on from where it was, and nothing of the
// battery is left when the clock is back.
void AnAlertComesWhileThePillCloses() {
    IdleStrip& strip = g_testRenderer->idle_;
    for (const IslandKind alert : {IslandKind::CapsLock, IslandKind::ToolAlert, IslandKind::Notification}) {
        for (const int comes : {3, 8, 10, 14}) {
            AppState state;
            state.alerts.Edit().battery = {.percent = 76};
            state.alerts.Edit().capsLock = {true, true, g_testNow, g_testNow, 1e9};
            state.alerts.Edit().notification = {.active = true, .app = L"Mail", .title = L"Hello", .shownAt = g_testNow, .expiresAt = 1e9};
            state.tools.Edit().alerts = {{false, 1, L"Reminder", L"Call the bank"}};
            Settings settings = g_testSettings;
            settings.weather = false, settings.dateInPill = PillDate::Off, settings.batteryInPill = PillBattery::On;
            IslandSprings springs;
            IslandKind kind = IslandKind::Idle;
            const auto frame = [&] {
                const Activity pill = ActivityForKind(kind, {*g_testRenderer, state, settings, g_testNow});
                g_testNow += 1.0 / 60.0;
                springs.Aim({pill.width, pill.height}, std::nullopt, SizeScale(settings));
                springs.Step(1.0f / 60.0f);
                g_testRenderer->Render(state, settings, pill, std::nullopt, 0.0f, springs.Size().width, springs.Size().height, false, false, g_testNow);
            };
            for (int i = 0; i < 90; ++i) frame();
            settings.batteryInPill = PillBattery::Off;
            float left = strip.left_, shown = strip.batterySlot_.shown, moves = 0.0f, fades = 0.0f;
            for (int i = 0; i < 60; ++i) {
                if (i == comes) kind = alert;
                frame();
                if (strip.clockSeen_.frame != g_frame.number) break;   // the alert covers it by now
                moves = std::max(moves, std::fabs(strip.left_ - std::exchange(left, strip.left_)));
                fades = std::max(fades, std::fabs(strip.batterySlot_.shown - std::exchange(shown, strip.batterySlot_.shown)));
            }
            CHECK(moves < 9.0f && fades < 0.16f);
            for (int i = 0; i < 40; ++i) frame();
            kind = IslandKind::Idle;
            for (int i = 0; i < 90; ++i) frame();
            CHECK(strip.batterySlot_.shown == 0.0f && strip.batterySlot_.room.value == 0.0f && !springs.Moving());
        }
    }
}

// The pill says "12°" and "Rain 3 PM" beside each other. Nothing in it hops as the rain comes, goes, or is due at another hour.
void TheRainOnThePillLeavesQuietly() {
    AppState state;
    Settings settings = g_testSettings;
    settings.weather = settings.weatherInPill = settings.weatherRainNote = true;
    Weather::Snapshot& w = state.weather.Edit();
    w.hasData = true, w.temperature = {12.0f}, w.utcOffsetMin = 0;
    const int nowMin = Weather::TimeThere(0).minutes;
    w.hourCount = 1, w.hours[0] = {.minutes = nowMin + 120, .code = 63, .chanceRain = 90};
    IslandSprings springs;
    IdleStrip& idle = g_testRenderer->idle_;
    const auto step = [&](IslandKind kind) {
        g_testNow += 1.0 / 120.0;
        w.lastUpdated = g_testNow;
        const Activity pill = ActivityForKind(kind, {*g_testRenderer, state, settings, g_testNow});
        springs.Aim({pill.width, pill.height}, std::nullopt, SizeScale(settings));
        springs.Step(1.0f / 120.0f);
        g_testRenderer->Render(state, settings, pill, std::nullopt, 0.0f, springs.Size().width, springs.Size().height, false, false, g_testNow);
        return idle.left_;
    };
    const auto quiet = [&](const char* what, int frames) {   // the furthest that the clock goes in one picture
        float last = step(IslandKind::Idle), most = 0.0f;
        bool seen = false;
        for (int i = 0; i < frames; ++i) {
            const float at = step(IslandKind::Idle);
            if (seen) most = std::max(most, std::fabs(at - last));   // in sight, not from where it was before an alert
            seen = seen || at != last;
            last = at;
        }
        CHECK(most < 5.0f);   // at its fastest the spring goes about 4 with both the weather and the rain
        if (most >= 5.0f) std::printf("  %s: %.1f px in one frame\n", what, most);
    };
    for (int i = 0; i < 240; ++i) step(IslandKind::Idle);
    CHECK(!idle.rain_.text.empty() && idle.weatherSlot_.shown == 1.0f && idle.rainSlot_.shown == 1.0f);
    const float wide = idle.Measure(state, settings, g_testNow).totalWidth;
    // It goes with the words that it had, and comes back.
    const std::wstring words = idle.rain_.text;
    settings.weatherRainNote = false;
    step(IslandKind::Idle);
    CHECK(idle.rain_.text == words && idle.rainSlot_.shown > 0.5f);
    quiet("the rain goes", 200);
    CHECK(idle.rainSlot_.shown == 0.0f && idle.weatherSlot_.shown == 1.0f && idle.Measure(state, settings, g_testNow).totalWidth < wide - 60.0f);
    settings.weatherRainNote = true;
    quiet("the rain comes", 200);
    CHECK(idle.rainSlot_.shown == 1.0f && idle.Measure(state, settings, g_testNow).totalWidth == wide);
    // It went while an alert was up, unseen: the next one still waits for the pill to widen.
    state.alerts.Edit().capsLock = {true, true, 1.0, 1.0, 1e9};
    settings.weatherRainNote = false;
    for (int i = 0; i < 100; ++i) step(IslandKind::CapsLock), idle.Measure(state, settings, g_testNow);
    CHECK(!idle.rainSlot_.here && idle.rainSlot_.shown == 0.0f);
    for (int i = 0; i < 100; ++i) step(IslandKind::Idle);
    settings.weatherRainNote = true;
    for (int i = 0; i < 12; ++i) step(IslandKind::Idle);
    CHECK(idle.rainSlot_.shown == 0.0f && idle.Measure(state, settings, g_testNow).rainShown > 0.0f);
    for (int i = 0; i < 200; ++i) step(IslandKind::Idle);
    CHECK(idle.rainSlot_.shown == 1.0f);
    // Another hour: the one text gives way to the other in its place.
    w.hours[0].minutes += 60;
    step(IslandKind::Idle);
    CHECK(idle.rain_.before == words && idle.rain_.text != words && idle.rain_.at > g_testNow - 0.1);
    quiet("another hour", 200);
    CHECK(idle.rainSlot_.shown == 1.0f);
    // Both go with the weather, and an alert that ends finds them there.
    settings.weatherInPill = false;
    quiet("the weather goes", 200);
    CHECK(idle.rainSlot_.shown == 0.0f && idle.weatherSlot_.shown == 0.0f);
    settings.weatherInPill = true;
    state.alerts.Edit().capsLock = {true, true, 1.0, 1.0, 1e9};
    for (int i = 0; i < 240; ++i) step(IslandKind::CapsLock);
    quiet("after an alert", 200);
    CHECK(idle.weatherSlot_.shown == 1.0f && idle.rainSlot_.shown == 1.0f);
}

// An alert and the closed pill fade into each other, and what is fading out can't be clicked.
void AlertsFadeInAndOut() {
    AppState state;
    ToolsNow().alerts.clear();
    const PillContext c{*g_testRenderer, state, g_testSettings, g_testNow};
    const Activity clock = ActivityForKind(IslandKind::Idle, c), alert = ActivityForKind(IslandKind::ToolAlert, c);
    const auto fading = [] { return g_testNow - g_testRenderer->mainLook_.swapAt < 0.6; };
    for (int i = 0; i < 10; ++i) Draw(state, clock, std::nullopt);
    CHECK(!fading());
    ToolsNow().alerts.push_back({.timer = true, .title = L"Timer", .message = L"Tea"});
    ToolsNow().alertShownAt = g_testNow;
    Draw(state, alert, std::nullopt);
    CHECK(fading());
    for (int i = 0; i < 10; ++i) Draw(state, alert, std::nullopt);
    CHECK(!fading());
    ToolsNow().alerts.clear();
    Draw(state, clock, std::nullopt);
    CHECK(fading() && g_testRenderer->mainLook_.leaving && g_testRenderer->mainLook_.leaving->tools->alerts.size() == 1);   // it still has its words
    CHECK(!Click(Tools::ToolHit::kAlertDismiss));
    for (int i = 0; i < 10; ++i) Draw(state, clock, std::nullopt);
    CHECK(!fading() && !g_testRenderer->mainLook_.leaving);
}

// How much of the closed island's picture changed since the last call. Nothing on it may change all at once.
struct FrameChange {
    std::vector<uint8_t> before;
    float Step() {
        const D2D1_SIZE_U stage = g_testRenderer->backBuffer_->GetPixelSize();
        const D2D1_SIZE_U size{stage.width, std::min(stage.height, 130u)};
        const auto properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, g_testRenderer->backBuffer_->GetPixelFormat());
        ComPtr<ID2D1Bitmap1> copy;
        g_testRenderer->target_->CreateBitmap(size, nullptr, 0, &properties, &copy);
        const D2D1_RECT_U part{0, 0, size.width, size.height};
        copy->CopyFromBitmap(nullptr, g_testRenderer->backBuffer_.Get(), &part);
        D2D1_MAPPED_RECT mapped = {};
        copy->Map(D2D1_MAP_OPTIONS_READ, &mapped);
        std::vector<uint8_t> pixels;
        pixels.reserve(size.width * size.height / 2);
        for (UINT y = 0; y < size.height; y += 2) {
            for (UINT x = 0; x < size.width; x += 2) pixels.push_back(mapped.bits[y * mapped.pitch + x * 4 + 1]), pixels.push_back(mapped.bits[y * mapped.pitch + x * 4 + 3]);
        }
        copy->Unmap();
        int64_t changed = 0;
        if (before.size() == pixels.size()) for (size_t i = 0; i < pixels.size(); ++i) changed += std::abs(int(pixels[i]) - int(before[i]));
        before = std::move(pixels);
        return static_cast<float>(changed / 1000.0);
    }
};
// The timer's pill stays beside an alert. Only the one the pointer is on lifts.
void OnlyThePillUnderThePointerLifts() {
    AppState state;
    Reducer::Apply(state, Alerts::NotificationsArrived{{{.active = true, .app = L"Mail", .title = L"Alex", .body = L"See you at six?"}}}, g_testNow);
    Tools::StartTimer(Tools::ToolMs(60000), L"");
    state.tools = StateStore::app.tools;
    const PillContext c{*g_testRenderer, state, g_testSettings, g_testNow};
    const Activity note = ActivityForKind(IslandKind::Notification, c), timer = ActivityForKind(IslandKind::ToolLive, c, true);
    FrameChange change;
    const auto draw = [&](bool hover, bool beside) {
        g_testRenderer->besidePointed_ = beside;
        for (int i = 0; i < 60; ++i) {
            g_testNow += 0.02;
            g_testRenderer->Render(state, g_testSettings, note, timer, 1.0f, note.width, note.height, hover, false, g_testNow);
        }
    };
    const auto zooms = [&](float main, float side) {
        return std::fabs(g_testRenderer->mainLook_.zoom - main) < 0.002f && std::fabs(g_testRenderer->sideLook_.zoom - side) < 0.002f;
    };
    draw(false, false);
    CHECK(zooms(1.0f, 1.0f));
    draw(true, false);
    CHECK(zooms(1.025f, 1.0f));
    draw(true, true);
    CHECK(zooms(1.0f, 1.025f));
    draw(false, false);
    // The faint border shows on both, and is gone again when it is off.
    change.Step();
    g_testSettings.borderPx = 2;
    draw(false, false);
    CHECK(change.Step() > 1.0f);
    // To another thickness, the one that shows fades out first.
    g_testSettings.borderPx = 1;
    g_testNow += 0.02;
    g_testRenderer->Render(state, g_testSettings, note, timer, 1.0f, note.width, note.height, false, false, g_testNow);
    CHECK(g_testRenderer->borderWidth_ == std::floor(2.0f * ScreenScale()) && g_testRenderer->borderShown_.value < 1.0f);
    draw(false, false);
    CHECK(g_testRenderer->borderWidth_ == std::floor(ScreenScale()) && g_testRenderer->borderShown_.value == 1.0f);
    change.Step();
    g_testSettings.borderPx = 0;
    draw(false, false);
    CHECK(change.Step() > 1.0f && g_testRenderer->borderShown_.value == 0.0f);
    Tools::ResetTimer();
}
// Another message from the same app takes the place of the one that is up. The old words fade out before the new ones come.
void AnotherMessageFadesIn() {
    AppState state;
    Reducer::Apply(state, Alerts::NotificationsArrived{{{.active = true, .app = L"Mail", .title = L"Alex", .body = L"See you at six?"}}}, g_testNow);
    const Activity note = ActivityForKind(IslandKind::Notification, {*g_testRenderer, state, g_testSettings, g_testNow});
    FrameChange change;
    const auto frames = [&](int count, bool hover) {
        float most = 0.0f;
        for (int i = 0; i < count; ++i) {
            g_testNow += 1.0 / 60.0;
            g_testRenderer->Render(state, g_testSettings, note, std::nullopt, 0.0f, note.width, note.height, hover, false, g_testNow);
            most = std::max(most, change.Step());
        }
        return most;
    };
    frames(60, false);
    const std::vector<uint8_t> first = change.before;
    Reducer::Apply(state, Alerts::NotificationsArrived{{{.active = true, .app = L"Mail", .title = L"Kim", .body = L"The report is done"}}}, g_testNow);
    const float most = frames(60, false);
    int64_t all = 0;
    for (size_t i = 0; i < first.size(); ++i) all += std::abs(int(change.before[i]) - int(first[i]));
    if (most >= 0.5f * static_cast<float>(all) / 1000.0f) std::printf("    %.1f of %.1f in one frame\n", most, static_cast<float>(all) / 1000.0f);
    CHECK(all > 10000 && most < 0.5f * static_cast<float>(all) / 1000.0f);
    // With the pointer on it, it is a little larger, from the first frame on and not only once it has settled.
    AppState next = state;
    next.alerts.Edit() = {};
    Reducer::Apply(next, Alerts::NotificationsArrived{{{.active = true, .app = L"Chat", .title = L"Sam", .body = L"Running late"}}}, g_testNow + 1.0);
    frames(60, true);
    state = next;
    frames(30, true);
    CHECK(frames(20, true) < 12.0f);
}
// An alert comes while the island is still closing: what is on it fades out as it is, and doesn't turn into the closed one.
void AnAlertMeetsAHalfOpenIsland() {
    AppState state;
    const PillContext c{*g_testRenderer, state, g_testSettings, g_testNow};
    const Activity open = ActivityForKind(IslandKind::Idle, c, false, true), closed = ActivityForKind(IslandKind::Idle, c), caps = ActivityForKind(IslandKind::CapsLock, c);
    GoToTab(Tab::Clock);
    FrameChange change;
    const auto frame = [&](const Activity& what, float width, float height) {
        g_testNow += 1.0 / 60.0;
        g_testRenderer->Render(state, g_testSettings, what, std::nullopt, 0.0f, width, height, false, false, g_testNow);
        return change.Step();
    };
    for (int i = 0; i < 60; ++i) frame(open, open.width, open.height);
    for (int i = 0; i < 4; ++i) frame(closed, 300.0f, 140.0f);
    Reducer::Apply(state, Alerts::CapsLockPressed{true}, g_testNow);
    CHECK(frame(caps, 300.0f, 140.0f) < 60.0f && g_testRenderer->mainLook_.prevSize.height > 100.0f);
}
// The brightness and the alpha of each pixel of the closed island, from `left` on.
template <typename See>
void SeePixels(UINT left, const See& see) {
    const D2D1_SIZE_U stage = g_testRenderer->backBuffer_->GetPixelSize();
    const D2D1_SIZE_U size{stage.width, std::min(stage.height, 130u)};
    const auto properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, g_testRenderer->backBuffer_->GetPixelFormat());
    ComPtr<ID2D1Bitmap1> copy;
    g_testRenderer->target_->CreateBitmap(size, nullptr, 0, &properties, &copy);
    const D2D1_RECT_U part{0, 0, size.width, size.height};
    copy->CopyFromBitmap(nullptr, g_testRenderer->backBuffer_.Get(), &part);
    D2D1_MAPPED_RECT mapped = {};
    copy->Map(D2D1_MAP_OPTIONS_READ, &mapped);
    for (UINT y = 0; y < size.height; ++y) {
        for (UINT x = left; x < size.width; ++x) {
            const BYTE* p = mapped.bits + y * mapped.pitch + x * 4;
            see(std::max({p[0], p[1], p[2]}), p[3]);
        }
    }
    copy->Unmap();
}
// How many pixels are lit.
int Lit(UINT left = 0) {
    int lit = 0;
    SeePixels(left, [&](BYTE bright, BYTE alpha) { lit += alpha > 250 && bright > 100; });
    return lit;
}
// All of the light together. Unlike the number of lit pixels, it stays the same when text lands between two pixels.
float Light() {
    float light = 0.0f;
    SeePixels(0, [&](BYTE bright, BYTE) { light += static_cast<float>(bright) / 255.0f; });
    return light;
}
// In the right half: the battery, where nothing else is.
int LitOnTheRight() { return Lit(g_testRenderer->backBuffer_->GetPixelSize().width / 2 + 20); }
// The battery stays on the right while its alert comes and goes, also when that turns round on the way.
void TheBatteryStaysForItsAlert() {
    using Alerts::StatusKind;
    Settings settings = g_testSettings;
    settings.batteryInPill = PillBattery::On;
    settings.batteryAlerts = true;
    settings.weather = settings.media = false;
    for (const StatusKind kind : {StatusKind::Charging, StatusKind::BatteryLow, StatusKind::LowPower}) {
        AppState state;
        state.alerts.Edit().battery = {.percent = 20};
        IslandSprings springs;
        FrameChange change;
        int least = 0;
        float most = 0.0f;
        const auto play = [&](bool alert, int frames) {
            least = 1 << 30, most = 0.0f;
            for (int i = 0; i < frames; ++i) {
                g_testNow += 1.0 / 60.0;
                const Activity main = ActivityForKind(alert ? IslandKind::Status : IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow});
                springs.Aim({main.width, main.height}, std::nullopt, 1.0f);
                springs.Step(1.0f / 60.0f);
                g_testRenderer->Render(state, settings, main, std::nullopt, 0.0f, springs.Size().width, springs.Size().height, false, false, g_testNow);
                least = std::min(least, LitOnTheRight());
                most = std::max(most, change.Step());
            }
        };
        play(false, 60);
        play(false, 5);
        CHECK(least > 40);
        const int rest = least;
        state.alerts.Edit().battery = {.percent = 20, .plugged = kind == StatusKind::Charging, .saver = kind == StatusKind::LowPower};
        state.alerts.Edit().status = {true, kind, kind == StatusKind::Charging ? L"Charging" : L"20% Battery", kind == StatusKind::Charging ? L"20%" : L"Low power mode on", 20, g_testNow, 1e9};
        play(true, 60);
        CHECK(least > rest / (kind == StatusKind::Charging ? 2 : 3));   // the large ones say the figure on the left
        CHECK(!g_testRenderer->mainLook_.handover);   // it has arrived
        play(false, 60);
        CHECK(least > rest / (kind == StatusKind::Charging ? 2 : 3));   // the large ones say the figure on the left
        CHECK(!g_testRenderer->mainLook_.handover && !g_testRenderer->mainLook_.leaving);
        play(true, 6);
        play(false, 60);   // answered before it was there
        CHECK(least > rest / (kind == StatusKind::Charging ? 2 : 3));   // the large ones say the figure on the left
        CHECK(!g_testRenderer->mainLook_.handover);
        CHECK(most < 560.0f);
    }
}
// The whole island goes away and comes back, as over a full-screen app. What is on it goes with it.
struct GoingAway {
    Settings settings = g_testSettings;
    AppState state;
    IslandSprings springs;
    explicit GoingAway(bool media) {
        settings.weather = false;
        settings.media = media;
        settings.batteryInPill = PillBattery::On;
        state.alerts.Edit().battery = {.percent = 60};
        if (!media) return;
        Media::State& song = state.media.Edit();
        song.available = song.playing.reported = true;
        song.title = L"Song";
    }
    void Frame(IslandKind kind, bool hidden, bool open = false) {
        g_testNow += 1.0 / 60.0;
        Activity main = ActivityForKind(kind, {*g_testRenderer, state, settings, g_testNow}, false, open);
        if (hidden) main.width = main.height = 0.0f;
        springs.Aim({main.width, main.height}, std::nullopt, 1.0f);
        springs.Step(1.0f / 60.0f);
        g_testRenderer->Render(state, settings, main, std::nullopt, 0.0f, springs.Size().width, springs.Size().height, false, false, g_testNow);
    }
    void Rest(IslandKind kind, bool open = false) {
        for (int i = 0; i < 120; ++i) Frame(kind, false, open);
    }
    float Height() const { return springs.Size().height; }
    const Renderer::PillLook& Look() const { return g_testRenderer->mainLook_; }
};
void WhatIsOnItGoesWithTheIsland() {
    for (const IslandKind kind : {IslandKind::Idle, IslandKind::Media}) {
        GoingAway island(kind == IslandKind::Media);
        island.Rest(kind);
        const float tall = island.Height();
        const int rest = Lit();
        const float light = Light();
        CHECK(rest > 30 && island.Look().vanish.Whole());
        bool faded = false;
        float before = light;
        for (int i = 0; i < 60; ++i) {
            island.Frame(kind, true);
            const float now = Light();
            CHECK(now <= before + 0.02f * light);   // it only gets less
            before = now;
            if (island.Height() > 4.0f && island.Height() < 0.5f * tall) { faded = true; CHECK(Lit() == 0); }
        }
        CHECK(faded && island.springs.Gone());
        bool coming = false;
        for (int i = 0; i < 120; ++i) {
            island.Frame(kind, false);
            if (island.Height() > 4.0f && island.Height() < 0.5f * tall) { coming = true; CHECK(Lit() == 0); }
        }
        CHECK(coming && island.Look().vanish.Whole() && std::abs(Lit() - rest) <= 2);
        // Called back halfway, it goes on from there.
        while (island.Height() > 0.75f * tall) island.Frame(kind, true);
        const float left = island.Look().vanish.Alpha();
        CHECK(left > 0.0f && left < 1.0f);
        for (int i = 0; i < 120; ++i) {
            const float was = island.Look().vanish.Alpha();
            island.Frame(kind, false);
            CHECK(island.Look().vanish.Alpha() >= was && island.Look().vanish.Alpha() < was + 0.35f);
        }
        CHECK(island.Look().vanish.Whole() && std::abs(Lit() - rest) <= 2);
    }
}
// What is on its way out fades on from where it was. When the alert goes as well, nothing comes up behind it.
void AnAlertMeetsAnIslandThatHides() {
    for (const IslandKind alert : {IslandKind::CapsLock, IslandKind::Status}) {   // the second one would take the battery over
        GoingAway island(false);
        island.Rest(IslandKind::Idle);
        const float tall = island.Height();
        while (island.Height() > 0.75f * tall) island.Frame(IslandKind::Idle, true);
        const float left = island.Look().vanish.Alpha();
        island.state.alerts.Edit().capsLock = {true, true, g_testNow, g_testNow, 1e9};
        island.state.alerts.Edit().status = {true, Alerts::StatusKind::Charging, L"Charging", L"60%", 60, g_testNow, 1e9};
        const int before = Lit();
        island.Frame(alert, false);
        CHECK(island.Look().prevAlpha == left && left < 1.0f && island.Look().prevHeld && !island.Look().handover);
        CHECK(Lit() <= before + 2 && island.Look().vanish.Whole());
        island.Rest(alert);
        CHECK(Lit() > 40);
        island.state.alerts.Edit().capsLock = {}, island.state.alerts.Edit().status = {};
        for (int i = 0; i < 60; ++i) {
            const int was = Lit();
            island.Frame(IslandKind::Idle, true);
            CHECK(Lit() <= was + 2);
        }
        CHECK(island.springs.Gone());
    }
}
// The closed island's clock doesn't come up on the way, and the tabs can't be clicked.
void AnOpenIslandHides() {
    GoToTab(Tab::Clock);
    GoingAway island(false);
    island.Rest(IslandKind::Idle, true);
    CHECK(island.Height() > 150.0f);
    bool small = false;
    for (int i = 0; i < 60; ++i) {
        island.Frame(IslandKind::Idle, true);
        CHECK(g_testRenderer->frameHits_.empty());
        if (island.Height() > 4.0f && island.Height() < 80.0f) { small = true; CHECK(Lit() == 0); }
    }
    CHECK(small && island.springs.Gone());
}
// The testing build's battery that isn't there: Windows' answer is made up, and the real alerts follow from it.
void ThePretendBatteryRaisesTheRealAlerts() {
    using Alerts::StatusKind;
    Settings settings = g_testSettings;
    settings.batteryAlerts = true;
    const auto look = [&](double now) {
        SYSTEM_POWER_STATUS s{};
        CHECK(g_pretendBattery.Read(s, now));
        Alerts::BatteryWatch::Look(s, settings);
        ApplyEvents();
    };
    const auto& alerts = [] -> const Alerts::State& { return *StateStore::app.alerts; };
    SYSTEM_POWER_STATUS s{};
    CHECK(!g_pretendBattery.Read(s, 100.0));
    Send(Alerts::AlertsDismissed{});
    PretendTo({.on = true, .charging = true}, 100.0);
    look(100.0);
    CHECK(alerts().status.active && alerts().status.kind == StatusKind::Charging && alerts().battery.percent == 64 && alerts().battery.plugged);
    look(100.0 + 4 * PretendBattery::kEach);
    CHECK(alerts().battery.percent == 68);
    look(100.0 + 50 * PretendBattery::kEach);
    CHECK(alerts().status.kind == StatusKind::Charged && alerts().battery.percent == 100);
    PretendTo({.on = true, .percent = 22}, 500.0);
    look(500.0);
    Send(Alerts::AlertsDismissed{});
    look(500.0 + 2 * PretendBattery::kEach);
    CHECK(alerts().status.active && alerts().status.kind == StatusKind::BatteryLow && alerts().battery.percent == 20 && !alerts().battery.plugged);
    PretendTo({.on = true, .saver = true}, 500.0 + 2 * PretendBattery::kEach);
    look(500.0 + 2 * PretendBattery::kEach);
    CHECK(alerts().status.kind == StatusKind::LowPower && alerts().battery.saver && alerts().battery.percent == 20);
    PretendTo({}, 600.0);
    CHECK(!g_pretendBattery.Read(s, 600.0));
    Send(Alerts::AlertsDismissed{});
    Alerts::BatteryWatch::known = {};
}
// Every alert that comes while a timer or a low battery is up, and a timer that goes off with music and a stopwatch on:
// played as the render loop does it, there and back.
void AlertsHandOverSmoothly(int part) {   // a quarter of them
    using namespace Alerts;
    struct Kind { const char* name; void (*raise)(AppState&); };
    static constexpr auto status = [](AppState& s, StatusKind kind, const wchar_t* title, const wchar_t* detail, int percent) {
        Reducer::Apply(s, StatusRaised{.kind = kind, .title = title, .detail = detail, .percent = percent}, g_testNow);
    };
    static constexpr auto tool = [](AppState& s, bool timer) {
        Reducer::Apply(s, Tools::Happened{Tools::AlertTried{timer}, {Tools::ToolClock::now(), UnixNowSeconds(), g_testNow}}, g_testNow);
    };
    static const Kind kinds[] = {
        {"timer", [](AppState& s) { tool(s, true); }},
        {"reminder", [](AppState& s) { tool(s, false); }},
        {"caps", [](AppState& s) { Reducer::Apply(s, CapsLockPressed{true}, g_testNow); }},
        {"output", [](AppState& s) { Reducer::Apply(s, OutputChanged{L"Living room speakers"}, g_testNow); }},
        {"battery", [](AppState& s) { status(s, StatusKind::BatteryLow, L"Low battery", L"20% left", 20); }},
        {"charging", [](AppState& s) { status(s, StatusKind::Charging, L"Charging", L"64%", 64); }},
        {"bluetooth", [](AppState& s) { status(s, StatusKind::Bluetooth, L"Connected", L"Headphones", 0); }},
        {"airplane", [](AppState& s) { Reducer::Apply(s, StatusRaised{.kind = StatusKind::Airplane, .title = L"Airplane mode", .on = !s.alerts->status.on}, g_testNow); }},
        {"notification", [](AppState& s) { Reducer::Apply(s, NotificationsArrived{{{.active = true, .app = s.alerts->notification.active ? L"Mail" : L"Chat", .title = L"Alex", .body = L"See you at six?"}}}, g_testNow); }},
    };
    int turn = 0;
    const auto run = [&](bool music, bool stopwatch, const Kind* first, const Kind& second) {
        if (turn++ % 4 != part) return;
        AppState state;
        state.media.Edit().available = music;
        state.media.Edit().title = L"Song";
        if (stopwatch) state.tools.Edit().stopwatch = {.running = true, .startedAt = Tools::ToolClock::now()};
        IslandSprings springs;
        FrameChange change;
        const auto play = [&](double seconds, const char* what) {
            float most = 0.0f, start = 0.0f;
            int at = 0, frame = 0;
            for (const double until = g_testNow + seconds; g_testNow < until; ++frame) {
                g_testNow += 1.0 / 60.0;
                Reducer::ExpireAlerts(state, g_testNow);
                const std::vector<IslandKind> show = ChooseActivities(state, g_testSettings, g_testNow);
                const PillContext c{*g_testRenderer, state, g_testSettings, g_testNow};
                const Activity main = ActivityForKind(show[0], c);
                std::optional<Activity> side;
                if (show.size() > 1) side = ActivityForKind(show[1], c, true);
                springs.Aim({main.width, main.height}, side, 1.0f);
                springs.Step(1.0f / 60.0f);
                g_testRenderer->Render(state, g_testSettings, main, springs.Beside(), springs.Side(), springs.Size().width, springs.Size().height, false, false, g_testNow);
                const float now = change.Step();
                if (what && now > most) most = now, at = frame;
                if (what && frame < 2) start = std::max(start, now);
            }
            // The widest one sliding out is 519 in a frame. Swapped at once it would be 1687, in the first two.
            if (most < 560.0f && (!music || start < 180.0f)) return;
            ++g_failures;
            std::printf("  FAILED %.0f in one frame (%d)  %s%s%s, %s %s\n", most, at, music ? "music, " : "", stopwatch ? "stopwatch, " : "", first ? first->name : "", second.name, what);
        };
        play(0.5, nullptr);
        if (first) first->raise(state), play(0.6, nullptr);
        second.raise(state);
        play(0.6, "comes");
        // Whatever is up is answered or has had its time.
        state.alerts.Edit().capsLock.expiresAt = state.alerts.Edit().output.expiresAt = state.alerts.Edit().status.expiresAt = state.alerts.Edit().notification.expiresAt = g_testNow;
        if (!state.tools->alerts.empty() && (&second < &kinds[2])) state.tools.Edit().alerts.pop_front(), state.tools.Edit().alertShownAt = g_testNow;
        play(0.6, "goes");
    };
    for (const bool music : {true, false}) {
        for (const Kind& second : kinds) {
            run(music, false, &kinds[0], second);
            if (&second > &kinds[1]) run(music, false, &kinds[4], second);
        }
        for (const Kind& second : kinds) run(music, true, nullptr, second);
    }
}

// From one weather graph to the next, the line bends, and a click on the way there carries on from where it is.
void TheWeatherGraphBends() {
    AppState state;
    Weather::Snapshot& w = state.weather.Edit();
    w.hasData = true, w.hourCount = 6;
    for (int i = 0; i < 6; ++i) w.hours[i] = {.minutes = Weather::MinutesNow(w.utcOffsetMin) + 60 * (i + 1), .tempC = 12, .windKmph = 10, .gustKmph = 30, .uvIndex = 1, .humidityPct = 95, .visibilityKm = 2, .pressureHpa = 1000.0 + 5 * i};
    Settings settings = g_testSettings;
    settings.weather = true, settings.weatherPages = {0, 1, 2, 3, 4, 5, 6};
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
    const auto middle = [&](double after) {
        g_testNow += after;
        w.lastUpdated = g_testNow;
        g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, open.width, open.height, true, false, g_testNow);
        return g_testRenderer->weather_.wxGraph_.line[Weather::GraphShape::kSteps / 2];
    };
    GoToTab(Tab::Weather);
    Weather::mode = 3;
    for (int i = 0; i < 60; ++i) middle(0.02);
    const float low = middle(0.02);
    Weather::mode = 4;
    float last = low, jump = 0.0f;
    const auto on = [&](int frames) {
        for (int i = 0; i < frames; ++i) {
            const float at = middle(0.016);
            jump = std::max(jump, std::fabs(at - last));
            last = at;
        }
    };
    on(10);
    CHECK(last > low + 3.0f);   // on its way up
    Weather::mode = 5;          // changed your mind
    on(40);
    Weather::mode = 4;
    on(60);
    CHECK(jump < 4.0f && last > low + 15.0f);
    Weather::mode = 0;          // no graph here: it sinks away
    on(60);
    CHECK(jump < 4.0f && g_testRenderer->weather_.wxGraph_.alpha == 0.0f);
}

// The precipitation bars rise on a spring, glide to a new reading, and stay as high as they are while they fade out.
void ThePrecipitationBarsRise() {
    AppState state;
    Weather::Snapshot& w = state.weather.Edit();
    w.hasData = true, w.hourCount = 6;
    const auto rain = [&](double mm) {
        for (int i = 0; i < 6; ++i) w.hours[i] = {.minutes = Weather::MinutesNow(w.utcOffsetMin) + 60 * (i + 1), .tempC = 12, .chanceRain = 90, .precipMm = mm};
    };
    rain(7.6);   // two thirds
    Settings settings = g_testSettings;
    settings.weather = true, settings.weatherPages = {0, 1, 2};
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
    const auto frame = [&] {
        g_testNow += 1.0 / 60.0;
        w.lastUpdated = g_testNow;
        g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, open.width, open.height, true, false, g_testNow);
        return g_testRenderer->weather_.wxHourBars_[0].value;
    };
    // The most it moves in a frame. It never turns back or goes past.
    const auto glide = [&](float from, float to) {
        float last = from, most = 0.0f;
        for (int i = 0; i < 90; ++i) {
            const float at = frame(), step = (at - last) * (to > from ? 1.0f : -1.0f);
            CHECK(step >= -0.0001f);
            most = std::max(most, step), last = at;
        }
        CHECK(std::fabs(last - to) < 0.005f);
        return most;
    };
    GoToTab(Tab::Weather);
    Weather::mode = 0;
    for (int i = 0; i < 90; ++i) frame();
    Weather::mode = 1;
    const float rise = glide(0.0f, 2.0f / 3.0f);
    CHECK(rise > 0.01f && rise < 0.12f);
    rain(2.5);
    CHECK(glide(2.0f / 3.0f, 1.0f / 3.0f) < 0.08f);
    Weather::mode = 2;
    for (int i = 0; i < 30; ++i) CHECK(std::fabs(frame() - 1.0f / 3.0f) < 0.005f);
    Weather::mode = 1;   // and up again from the bottom
    CHECK(frame() == 0.0f);
    glide(0.0f, 1.0f / 3.0f);
    Weather::mode = 0;
    for (int i = 0; i < 60; ++i) frame();
}

// The unit beside a number that counts stays where it is, and comes up only where no digits are.
void AUnitStaysInItsPlace() {
    AppState state;
    Weather::Snapshot& w = state.weather.Edit();
    w = {.hasData = true, .windKmph = 24, .humidityPct = 61, .visibilityKm = 10, .uvIndex = 4, .pressureHpa = 1013};
    Settings settings = g_testSettings;
    settings.weather = true, settings.weatherPages = {0, 1, 2, 3, 4, 5, 6};
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
    GoToTab(Tab::Weather);
    const auto frame = [&] {
        g_testNow += 1.0 / 144.0;
        w.lastUpdated = g_testNow;
        g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, open.width, open.height, true, false, g_testNow);
    };
    Weather::View& view = g_testRenderer->weather_;
    const auto length = [&] {
        const std::wstring figure = view.wxFigure_;
        return IslandUI::WidthOf(g_testRenderer->IslandUiFor(settings, 1.0f), figure.substr(0, FigureUI::NumberEnd(figure)), kFigurePx, DWRITE_FONT_WEIGHT_SEMI_BOLD, true);
    };
    for (const auto& [from, to] : {std::pair{6, 5}, {5, 6}, {6, 2}, {4, 2}, {6, 4}}) {
        Weather::mode = from;
        for (int i = 0; i < 90; ++i) frame();
        const float was = view.wxUnit_.At();
        Weather::mode = to;
        int moved = 0, over = 0, late = 0;
        frame();
        const float place = view.wxUnit_.At();
        for (int i = 1; i < 120; ++i) {
            frame();
            const FigureUI::UnitPlace& unit = view.wxUnit_;
            moved += unit.At() != place || (place < was && unit.Before() != was);
            over += unit.Comes() > 0.02f && place < was && length() > place + 2.0f;
            over += unit.Comes() > 0.02f && place > was && length() < 0.8f * place;   // nor before the number is about there
            late += i > 100 && unit.Comes() < 1.0f;
        }
        CHECK(!moved && !over && !late && std::fabs(place - length()) < 0.1f && view.wxUnit_.Goes() == 0.0f);
        // Another mode before it has come up: what isn't to be seen yet doesn't flash.
        Weather::mode = from;
        for (int i = 0; i < 6; ++i) frame();
        Weather::mode = to;
        frame();
        CHECK(view.wxUnit_.Goes() < 0.2f);
    }
    Weather::mode = 0;
}

// The wheel reaches all of them.
void ManyRemindersScroll() {
    AppState state;
    const std::vector<Tools::Reminder> kept = ToolsNow().reminders;
    ToolsNow().reminders.clear();
    for (int i = 0; i < 12; ++i) ToolsNow().reminders.push_back({i + 1, UnixNowSeconds() + 86400 * (i + 1), L"One"});
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    const auto draw = [&] {
        state.tools = StateStore::app.tools;
        for (int i = 0; i < 60; ++i) g_testNow += 0.02, Draw(state, open, std::nullopt);
    };
    const auto there = [](int row) {
        return std::any_of(g_store.hits.regions.begin(), g_store.hits.regions.end(), [&](const HitRegion& r) { return r.kind == HitKind::Tool && r.index == Tools::ToolHit::kReminderFirst + row && !r.outOfSight; });
    };
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kReminders;
    draw();
    CHECK(there(0) && there(1) && there(2) && !there(11));
    ScrollList* list = Tools::ListUnder(Tools::ToolHit::kReminderFirst);
    CHECK(list != nullptr);
    if (list) list->By(10000.0f);
    draw();
    CHECK(!there(0) && !there(1) && there(11));
    ToolsNow().reminders = kept;
    Tools::g_ui.reminderScroll = {};
    Tools::g_ui.page = Tools::ToolPage::kGrid;
}

// A click on one of the stats opens it, and the first segment of the switch goes back to all of them.
void AStatOpensAndCloses() {
    AppState state;
    state.system.Edit() = {.valid = true, .cpu = 20, .gpu = 40, .mem = 50};
    Settings settings = g_testSettings;
    settings.systemTab = true;
    GoToTab(Tab::System);
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
    const auto click = [&](int index) {
        for (int i = 0; i < 60; ++i) g_testNow += 0.02, g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, open.width, open.height, true, false, g_testNow);
        for (const HitRegion& r : std::vector<HitRegion>(g_store.hits.regions)) {
            if (r.kind != HitKind::Stat || r.index != index) continue;
            const LPARAM at = MAKELPARAM(static_cast<int>((r.l + r.r) * 0.5f), static_cast<int>((r.t + r.b) * 0.5f));
            OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, at);
            OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, at);
            return true;
        }
        return false;
    };
    CHECK(click(12) && System::shown == 3);   // memory
    CHECK(!click(12));                        // nothing to click where it was
    CHECK(!click(6));                         // no battery
    CHECK(click(1) && System::shown == 1);
    CHECK(click(0) && System::shown == 0);
    CHECK(!click(System::kBack));             // there is no way back from all of them
    settings.systemPages = {System::kGpu, System::kMem};
    CHECK(!click(System::kCells) && !click(1) && click(System::kCells + 1) && System::shown == 2 && click(0));
    settings.systemPages = {System::kMem};    // it has the tab to itself: nothing to go to, and no way back
    CHECK(!click(3) && !click(System::kBack) && !click(System::kCells + 2));
    settings.systemPages = {0, 1, 2, 3, 4, 5};
    CHECK(click(System::kCells + 3) && System::shown == 4 && click(System::kBack) && System::shown == 0);
}

void ALiveTimerHasItsOwnMenu() {
    Tools::ResetTimer();
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kTimer;
    const PillClientRect before = std::exchange(g_pillClientRect, {0.0f, 0.0f, 570.0f, 276.0f, true});
    CHECK(Tools::LiveToolAt({}, 10, g_testSettings) == Tools::LiveTool::None);   // nothing to clear
    Tools::StartTimer(Tools::ToolMs(60000), L"");
    CHECK(Tools::LiveToolAt({}, 10, g_testSettings) == Tools::LiveTool::Timer);
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    CHECK(Tools::LiveToolAt({}, 10, g_testSettings) == Tools::LiveTool::None);
    Tools::ResetTimer();
    Tools::ToggleStopwatch();
    Tools::ClearStopwatch();
    CHECK(!ToolsNow().stopwatch.Active());
    g_pillClientRect = before;
}

// One reminder goes from wherever it is listed, all of them from the card that leads there. The circle is only as large as it looks.
void RemindersClearFromTheirMenu() {
    std::shared_ptr<const Settings> before = g_publishedSettings;
    Settings settings = g_testSettings;
    settings.controlCenter = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const PillClientRect was = std::exchange(g_pillClientRect, {0.0f, 0.0f, 570.0f, 276.0f, true});
    const std::vector<Tools::Reminder> kept = ToolsNow().reminders;
    ToolsNow().reminders.clear();
    for (int i = 0; i < 5; ++i) ToolsNow().reminders.push_back({i + 1, UnixNowSeconds() + 86400 * (i + 1), L"One"});
    AppState state;
    const auto on = [&](int id) {   // the menu of what is there
        const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
        for (int i = 0; i < 12; ++i) Draw(state, open, std::nullopt);
        for (const HitRegion& r : g_store.hits.regions) if (r.kind == HitKind::Tool && r.index == id) return ContextMenuItems(MenuUnder(r, 10, settings));
        CHECK(!"there");
        return MenuItems{};
    };
    const auto clear = [&](int id, const wchar_t* label) {
        const MenuItems items = on(id);
        const auto it = std::find_if(items.begin(), items.end(), [&](const MenuItem& item) { return item.label == label; });
        CHECK(it != items.end());
        if (it != items.end()) it->run();
    };
    const auto left = [&](int64_t id) { return std::any_of(ToolsNow().reminders.begin(), ToolsNow().reminders.end(), [&](const Tools::Reminder& r) { return r.id == id && !r.removed; }); };
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kReminders;
    clear(Tools::ToolHit::kReminderFirst + 1, L"Clear reminder");
    CHECK(left(1) && !left(2) && left(3));
    clear(Tools::ToolHit::kReminderFirst + 1, L"Undo");   // it is still there for a moment
    CHECK(left(2));
    clear(Tools::ToolHit::kReminderFirst + 1, L"Clear reminder");
    CHECK(!left(2));
    on(Tools::ToolHit::kReminderFirst);
    CHECK(Click(Tools::ToolHit::kReminderTick + 1) && left(2));   // its circle brings it back as well
    clear(Tools::ToolHit::kReminderFirst + 1, L"Clear reminder");
    clear(Tools::ToolHit::kReminderFirst, L"Clear reminder");
    CHECK(!left(1) && left(3));
    on(Tools::ToolHit::kReminderFirst);
    for (const HitRegion& r : g_store.hits.regions) {
        if (r.kind == HitKind::Tool && r.index >= Tools::ToolHit::kReminderTick) CHECK(r.r - r.l < 50.0f && r.b - r.t < 50.0f);
    }
    std::erase_if(ToolsNow().reminders, [](const Tools::Reminder& r) { return r.removed; });   // some time later
    // Changing one opens its form, wherever the menu was.
    GoToTab(Tab::Calendar);
    clear(Tools::ToolHit::kUpcoming, L"Edit reminder");
    CHECK(CurrentTab(settings) == Tab::Control && Tools::g_ui.page == Tools::ToolPage::kReminderForm && Tools::g_form.reminderId == 3);
    Tools::CloseForm();
    g_store.view.clickExpanded = false, g_store.view.openUntil = 0.0;
    GoToTab(Tab::Calendar);
    clear(Tools::ToolHit::kUpcoming + 1, L"Clear reminder");
    CHECK(left(3) && !left(4) && left(5));
    ToolsNow().reminders.push_back({.id = 9, .dueUnix = UnixNowSeconds() - 1, .message = L"Up now", .firing = true});
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    clear(Tools::ToolHit::kReminders, L"Clear all reminders");
    CHECK(!left(3) && !left(5) && left(9));   // what is up now is answered there
    clear(Tools::ToolHit::kReminders, L"Undo clear");
    CHECK(left(3) && !left(4) && left(5));   // those that went together; the one from before takes another
    CHECK(on(Tools::ToolHit::kReminders)[2].label == L"Undo clear");
    on(Tools::ToolHit::kReminders)[2].run();
    CHECK(left(4));
    clear(Tools::ToolHit::kReminders, L"Clear all reminders");
    ToolsNow().reminders = {ToolsNow().reminders.back()};
    CHECK(Tools::ReminderItemsAt({}, settings).empty());
    ToolsNow().reminders = kept;
    g_pillClientRect = was;
    g_publishedSettings = before;
}

// Dragging the ruler of a running timer changes when it ends, and that must not fade.
void TheEndMovesWithTheRuler() {
    AppState state;
    Tools::StartTimer(Tools::ToolMs(600000), L"");
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kTimer;
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    for (int i = 0; i < 20; ++i) Draw(state, open, std::nullopt);
    auto& note = g_testRenderer->tools_.kit_.swaps_[Tools::kSwapNote];
    const std::wstring first = note.text;
    for (const bool held : {true, true, false}) {
        Tools::g_ui.dial.held = held;
        Tools::AddTimerTime(std::chrono::minutes(7));
        Draw(state, open, std::nullopt);
        CHECK(note.text.starts_with(L"Ends at") && note.text != first && g_testNow - note.at > 0.3);
    }
    Tools::ToggleTimer();
    Draw(state, open, std::nullopt);
    CHECK(note.text == L"Paused" && g_testNow - note.at < 0.3);
    Tools::ResetTimer();
    Tools::g_ui.page = Tools::ToolPage::kGrid;
}

// Show on lists the screens by name, and ticks the one that counts.
void TheScreensAreInTheMenu() {
    const std::shared_ptr<const Settings> before = g_publishedSettings;
    const auto ticked = [](const std::vector<NamedScreen>& screens) {
        const MenuItems items = ContextMenuItems({}, false, screens);
        const auto on = std::ranges::find(items, L"Show on", &MenuItem::label);
        if (on == items.end()) return std::wstring(L"none");
        CHECK(std::ranges::count_if(on->sub, &MenuItem::checked) == 1);
        return on->detail;
    };
    const auto set = [&](int target, const wchar_t* showOn) {
        Settings settings = *before;
        settings.targetMonitor = target, settings.showOn = showOn;
        g_publishedSettings = std::make_shared<Settings>(settings);
    };
    const std::vector<NamedScreen> two = {{L"a", L"DELL U2720Q"}, {L"b", L""}};
    CHECK(ticked({}) == L"none" && ticked({two[0]}) == L"none");   // nothing to choose from
    set(0, L""); CHECK(ticked(two) == L"Primary monitor");
    set(-1, L""); CHECK(ticked(two) == L"Follow the mouse");
    set(1, L""); CHECK(ticked(two) == L"DELL U2720Q");
    set(2, L""); CHECK(ticked(two) == L"Display 2");
    set(4, L""); CHECK(ticked(two) == L"Primary monitor");
    set(-1, L"B"); CHECK(ticked(two) == L"Display 2");
    set(2, L"primary"); CHECK(ticked(two) == L"Primary monitor");
    set(2, L"unplugged"); CHECK(ticked(two) == L"Primary monitor");
    set(0, L"");
    ShowOnItem(two).sub[3].run();
    CHECK(CurrentSettings()->showOn == L"a" && ticked(two) == L"DELL U2720Q" && ShowOnItem(two).sub[3].detail == L"Display 1");
    ShowOnItem(two).sub[1].run();
    CHECK(ShowOn::FollowsPointer(*CurrentSettings()));
    g_publishedSettings = before;
    // Kept until the setting it was picked over is another one.
    CHECK(PickedOver::From(PickedOver::Stored(-1, L"a b"), -1) == L"a b" && PickedOver::From(PickedOver::Stored(-1, L"a"), 0).empty());
    CHECK(PickedOver::From(PickedOver::Stored(1, L"a"), 0).empty() && PickedOver::From(L"", 0).empty());
    // A real screen has an id and a name, and they go together.
    const std::vector<HMONITOR> screens = Screens();
    const auto names = ScreenNames();
    double took = NowSeconds();
    for (int i = 0; i < 100; ++i) ScreenId(screens.front());
    took = NowSeconds() - took;
    CHECK(took < 0.5);   // it is asked in every frame while the island goes
    if (!screens.empty() && !names.empty()) CHECK(names.contains(ToLowerCopy(ScreenId(screens.front()))));
    if (std::getenv("ISLAND_SAY")) for (const auto& [id, name] : names) std::printf("SCREEN %ls = %ls (%.3f ms)\n", id.c_str(), name.c_str(), took * 10.0);
}
// The card of a timer or stopwatch that isn't going starts it.
void IdleCardsStartFromTheirMenu() {
    std::shared_ptr<const Settings> before = g_publishedSettings;
    Settings settings = g_testSettings;
    settings.controlCenter = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const PillClientRect was = std::exchange(g_pillClientRect, {0.0f, 0.0f, 570.0f, 276.0f, true});
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    Tools::ResetTimer();
    Tools::ClearStopwatch();
    const auto first = [&](int id) { return ContextMenuItems(MenuUnder({.kind = HitKind::Tool, .index = id}, 10, settings)).front(); };
    const MenuItem timer = first(Tools::ToolHit::kTimer);
    CHECK(timer.label == L"Start timer" && timer.sub.size() == 4);
    if (timer.sub.size() == 4) timer.sub[1].run();
    CHECK(ToolsNow().timer.phase == Tools::TimerState::Phase::Running && ToolsNow().timer.duration == std::chrono::minutes(15));
    CHECK(first(Tools::ToolHit::kTimer).label == L"Pause timer");
    const MenuItem stopwatch = first(Tools::ToolHit::kStopwatch);
    CHECK(stopwatch.label == L"Start stopwatch");
    stopwatch.run();
    CHECK(ToolsNow().stopwatch.running && first(Tools::ToolHit::kStopwatch).label == L"Pause stopwatch");
    Tools::ResetTimer();
    Tools::ClearStopwatch();
    g_pillClientRect = was;
    g_publishedSettings = before;
}
// Every page has its own items first, then a line, then the ones that are the same everywhere.
void EachPageHasItsOwnMenu() {
    std::shared_ptr<const Settings> before = g_publishedSettings;
    Settings settings = g_testSettings;
    settings.weather = settings.weatherInPill = settings.quickToggles = settings.controlCenter = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const PillClientRect was = std::exchange(g_pillClientRect, {0.0f, 0.0f, 570.0f, 276.0f, true});
    using Names = std::vector<std::wstring>;
    // The items of the page itself; the general ones are checked on the way.
    auto page = [&](const HitRegion& hit = {}) {
        const MenuItems items = ContextMenuItems(MenuUnder(hit, 10, settings));
        Names names;
        for (const MenuItem& item : items) names.push_back(item.label);
        for (const wchar_t* always : {L"Keep expanded", L"Windhawk settings"})
            CHECK(std::count(names.begin(), names.end(), always) == 1);
        const auto general = std::find(names.begin(), names.end(), L"Keep expanded");
        CHECK(general == names.begin() || items[static_cast<size_t>(general - names.begin()) - 1].line);
        names.erase(general, names.end());
        if (!names.empty()) names.pop_back();
        return names;
    };
    GoToTab(Tab::Weather);
    CHECK((page() == Names{L"Refresh", L"", L"Units", L"Show pages"}));
    GoToTab(Tab::System);
    CHECK(page() == Names{L"Show pages"});
    GoToTab(Tab::Toggles);
    CHECK((page() == Names{L"Output", L"Microphone"}));
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Media);
    CHECK((page() == Names{L"Lyrics on collapsed pill", L"", L"Output", L"Media source", L"Lyrics", L"Sleep timer"}));   // nothing is playing
    // A music player has them, unless the song turned out to have none.
    const AppState kept = StateStore::app;
    const auto song = [&](Lyrics::State lyrics) {
        Media::State& media = StateStore::app.media.Edit();
        media.available = media.shuffleSupported = true;
        media.title = L"Song", media.artist = L"Someone";
        StateStore::app.lyrics.Edit() = std::move(lyrics);
        StateStore::published = std::make_shared<AppState>(StateStore::app);
    };
    const std::wstring kFirst = L"Lyrics on collapsed pill";   // always there
    song({});
    CHECK((page() == Names{L"Show lyrics", L"Lyrics on collapsed pill", L"", L"Output", L"Media source", L"Lyrics", L"Sleep timer"}));
    ContextMenuItems(MenuUnder({}, 10, settings))[0].run();
    CHECK(Media::g_ui.lyricsOpen && CurrentTab(settings) == Tab::Media && g_store.view.openUntil > NowSeconds() + 1.0);
    song({.matchedTitle = L"Song", .matchedArtist = L"Someone"});
    CHECK(page().front() == L"Hide lyrics");
    ContextMenuItems(MenuUnder({}, 10, settings))[0].run();
    CHECK(!Media::g_ui.lyricsOpen && page().front() == kFirst);   // none for this song
    song({.fetching = true, .matchedTitle = L"Song", .matchedArtist = L"Someone"});
    CHECK(page().front() == L"Show lyrics");
    song({.matchedTitle = L"The one before", .matchedArtist = L"Someone"});
    CHECK(page().front() == L"Show lyrics");
    // On the closed pill, they are out of sight, also when they are what it opens on.
    Media::g_ui.lyricsOpen = true;
    CHECK(Media::MediaMenuItems(false).front().label == L"Show lyrics" && Media::MediaMenuItems(true).front().label == L"Hide lyrics");
    Media::g_ui.lyricsOpen = false;
    settings.lyricsButton = false;
    g_publishedSettings = std::make_shared<Settings>(settings);
    CHECK(page().front() == L"Lyrics on collapsed pill");   // it isn't about the button
    // Ticked while they are on, and a click turns them round, also from the closed pill.
    const auto onPill = [] {
        const MenuItems items = Media::MediaMenuItems(false);
        return *std::ranges::find(items, L"Lyrics on collapsed pill", &MenuItem::label);
    };
    for (const bool shown : {true, false}) {
        CHECK(CurrentSettings()->collapsedLyrics == shown && onPill().checked == shown);
        onPill().run();
    }
    CHECK(CurrentSettings()->collapsedLyrics);
    // It is always on the player's page, once. The others have it while there is media on the collapsed pill, unless the song is
    // known to have no lyrics that can be followed along.
    const Lyrics::LyricsLines words(std::vector<Lyrics::LyricsLine>{{.text = L"la"}});
    const auto times = [&](const HitRegion& hit = {}) { return std::ranges::count(page(hit), kFirst); };
    const Tab pages[] = {Tab::Clock, Tab::Calendar, Tab::Weather, Tab::System, Tab::Toggles, Tab::Control, Tab::Media};
    const auto others = [&](bool have) {
        for (const Tab tab : pages) {
            GoToTab(tab);
            CHECK(times() == (have || tab == Tab::Media ? 1 : 0));
        }
    };
    song({});   // not looked up yet
    others(true);
    song({.matchedTitle = L"Song", .matchedArtist = L"Someone"});
    others(false);
    song({.matchedTitle = L"Song", .matchedArtist = L"Someone", .lines = words});   // without times
    others(false);
    song({.synced = true, .matchedTitle = L"Song", .matchedArtist = L"Someone", .lines = words});
    others(true);
    GoToTab(Tab::Calendar);
    CHECK((page() == Names{kFirst}));
    Media::g_ui.idle = true;   // paused for long, the pill is the clock's
    others(false);
    Media::g_ui.idle = false;
    settings.blockNetwork = true;   // then there are none to show
    g_publishedSettings = std::make_shared<Settings>(settings);
    CHECK(!Media::CollapsedLyricsItem().enabled);
    settings.blockNetwork = false;
    settings.lyricsButton = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    StateStore::app = kept;
    StateStore::published = std::make_shared<AppState>(StateStore::app);
    g_store.view.openUntil = 0.0;
    g_store.view.clickExpanded = false;
    g_store.tabs.mediaViewActive = false;
    GoToTab(Tab::Calendar);
    CHECK(page().empty());

    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kTimer;
    Tools::ResetTimer();
    CHECK(page() == Names{L"Start timer"});
    Tools::StartTimer(Tools::ToolMs(60000), L"");
    CHECK((page() == Names{L"Pause timer", L"Clear timer"}));
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    CHECK(page().empty());
    CHECK((page({.kind = HitKind::Tool, .index = Tools::ToolHit::kTimer}) == Names{L"Pause timer", L"Clear timer"}));
    CHECK((page({.kind = HitKind::Tool, .index = Tools::ToolHit::kTimerStart}) == Names{L"Pause timer", L"Clear timer"}));   // the button on its card
    Tools::ResetTimer();
    Tools::ToggleStopwatch();
    Tools::g_ui.page = Tools::ToolPage::kStopwatch;
    CHECK((page() == Names{L"Pause stopwatch", L"Lap", L"Clear stopwatch"}));
    Sleep(20);   // stopped at zero it would be a stopwatch that never ran
    Tools::ToggleStopwatch();
    CHECK((page() == Names{L"Resume stopwatch", L"Clear stopwatch"}));
    Tools::ClearStopwatch();
    Tools::g_ui.page = Tools::ToolPage::kGrid;

    // Closed, it is about what the pill shows.
    g_pillClientRect = {0.0f, 0.0f, 200.0f, 44.0f, true};
    CHECK((page() == Names{L"Refresh weather", L"Timer", L"Stopwatch", L"", L"Time format", L"Show seconds", L"Units"}));
    auto publish = [&](bool weatherInPill) {
        settings.weatherInPill = weatherInPill;
        g_publishedSettings = std::make_shared<Settings>(settings);
    };
    publish(false);
    CHECK((page() == Names{L"Timer", L"Stopwatch", L"", L"Time format", L"Show seconds"}));
    // They open the island on their pages, and it waits for the pointer.
    for (const auto& [at, toolPage] : {std::pair{0, Tools::ToolPage::kTimer}, {1, Tools::ToolPage::kStopwatch}}) {
        GoToTab(Tab::Clock);
        ContextMenuItems(MenuUnder({}, 10, settings))[static_cast<size_t>(at)].run();
        CHECK(CurrentTab(settings) == Tab::Control && Tools::g_ui.page == toolPage);
        CHECK(g_store.view.clickExpanded && g_store.view.openUntil > NowSeconds() + 1.0);
    }
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    g_store.view.openUntil = 0.0;
    g_store.view.clickExpanded = false;
    settings.controlCenter = false;   // then there are no pages to open
    publish(false);
    CHECK((page() == Names{L"Time format", L"Show seconds"}));
    settings.controlCenter = true;

    // It stays about the page it was opened on, also when the island closes behind it.
    publish(true);
    g_pillClientRect = {0.0f, 0.0f, 570.0f, 276.0f, true};
    GoToTab(Tab::Toggles);
    const std::function<MenuItems()> opened = MenuUnder({}, 10, settings);
    g_pillClientRect = {0.0f, 0.0f, 200.0f, 44.0f, true};
    CHECK(opened().size() == 2 && opened()[0].label == L"Output");
    g_pillClientRect = was;
    g_publishedSettings = before;
}

// Paused from the menu, which says until when, and resumed from there.
void AlertsArePausedFromTheMenu() {
    const std::shared_ptr<const Settings> before = g_publishedSettings;
    Settings settings = g_testSettings;
    settings.clockFollowSystem = false, settings.use24HourClock = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const auto pick = [](const wchar_t* label) {
        const MenuItems items = Alerts::PauseItem().sub;
        const auto it = std::ranges::find(items, label, &MenuItem::label);
        CHECK(it != items.end());
        if (it != items.end()) it->run();
        ApplyEvents();
        PublishState();
    };
    const auto left = [] { return StateStore::app.alerts->pausedUntil - NowSeconds(); };
    CHECK(Alerts::PauseItem().detail.empty() && Alerts::PauseItem().sub.front().label == L"For 30 minutes");
    pick(L"For 30 minutes");
    CHECK(std::fabs(left() - 1800.0) < 5.0 && Alerts::PauseItem().detail.starts_with(L"until ") && Alerts::PauseItem().sub.front().label == L"Resume alerts");
    pick(L"For 1 hour");   // counted from now, not on top
    CHECK(std::fabs(left() - 3600.0) < 5.0);
    pick(L"Until tomorrow");
    CHECK(left() > 0.0 && left() <= 25.0 * 3600.0 + 1.0 && Alerts::PauseItem().detail == L"until tomorrow");
    pick(L"Resume alerts");
    CHECK(left() <= 0.0 && Alerts::PauseItem().detail.empty());
    CHECK(Alerts::PausedNote(UnixFromLocal({.wYear = 2026, .wMonth = 6, .wDay = 3, .wHour = 15, .wMinute = 30}), settings) == L"until 15:30");
    g_publishedSettings = before;
}

void TheStopwatchHandGoesRoundInAMinute() {
    const auto hand = [](int ms) { return Tools::LiveView::SecondHand(Tools::ToolMs(ms)); };
    const bool was = g_reduceMotion.exchange(false);
    CHECK(hand(0) == 0.0f && std::fabs(hand(15500) - 15.5f / 60.0f) < 1e-5f && std::fabs(hand(90000) - 0.5f) < 1e-5f);
    g_reduceMotion = true;   // from second to second
    CHECK(std::fabs(hand(15500) - 0.25f) < 1e-5f);
    g_reduceMotion = was;
}

// Cleared, the small pill takes a moment to leave, and keeps its last look: the hand doesn't jump back to the top.
void TheHandsStayWhileTheirPillLeaves() {
    AppState state;
    const PillContext c{*g_testRenderer, state, g_testSettings, g_testNow};
    const auto draw = [&] { Draw(state, ActivityForKind(IslandKind::Idle, c), ActivityForKind(IslandKind::ToolLive, c, true)); };
    Tools::LiveView& live = g_testRenderer->tools_.live_;
    const auto points = [&](float at) { return std::fabs(live.BubbleOf(live.bubbleTool_).turn - at) < 0.02f; };
    GoToTab(Tab::Clock);
    Tools::StartTimer(Tools::ToolMs(60000), L"");
    ToolsNow().timer.endsAt = Tools::ToolClock::now() + Tools::ToolMs(20000);
    draw();
    CHECK(points(20.0f / 60.0f));
    Tools::ResetTimer();
    draw();
    CHECK(points(20.0f / 60.0f));
    Tools::ToggleStopwatch();
    ToolsNow().stopwatch.startedAt = Tools::ToolClock::now() - Tools::ToolMs(75000);
    draw();
    CHECK(points(0.25f));
    Tools::ToggleStopwatch();   // paused, it stays where it is
    draw();
    CHECK(points(0.25f));
    Tools::ClearStopwatch();
    draw();
    CHECK(points(0.25f));
}

// The test build's menu: each alert can be tried, and it shows although the pointer is still on the island.
void TestAlertsShowUp() {
    const auto labeled = [](const MenuItems& items, const wchar_t* label) {
        const auto it = std::find_if(items.begin(), items.end(), [&](const MenuItem& i) { return i.label == label; });
        return it == items.end() ? nullptr : &*it;
    };
    std::shared_ptr<const Settings> before = g_publishedSettings;
    Settings settings = g_testSettings;
    settings.capsLock = settings.batteryAlerts = settings.bluetoothAlerts = settings.outputPill = settings.notificationBanners = settings.controlCenter = true;
    settings.toolSound = false;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const MenuItems menu = ContextMenuItems({});
    const MenuItem* tests = labeled(menu, L"Test alerts");
    CHECK(tests && !tests->sub.empty());
    for (const MenuItem& item : tests ? tests->sub : MenuItems{}) {
        if (item.line) continue;
        StateStore::app.alerts.Edit() = {};
        ToolsNow().alerts.clear();
        Tools::g_ui.holdClosed = false;
        CHECK(item.enabled);
        item.run();
        ApplyEvents();
        const IslandKind shown = ChooseActivities(StateStore::app, settings, NowSeconds()).front();
        CHECK(Tools::g_ui.holdClosed && shown != IslandKind::Idle && shown != IslandKind::Media);
    }
    // The pointer has been on the island all along, and still the first click is for the alert.
    StateStore::app.alerts.Edit() = {};
    ToolsNow().alerts.clear();
    Send(Alerts::NotificationsArrived{{{.active = true, .title = L"Hi"}}});
    StateStore::app.alerts.Edit().notification.shownAt -= 1.0;   // a while ago
    PublishState();
    ShowNow(settings);
    Tools::g_ui.holdClosed = true;
    OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, MAKELPARAM(20, 20));
    OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, MAKELPARAM(20, 20));
    CHECK(!StateStore::app.alerts->notification.active && !g_store.view.clickExpanded);
    // The pointer is a hand on the ones that a click does something with.
    const auto hand = [&](Alerts::StatusKind kind) {
        StateStore::app.alerts.Edit() = {};
        Send(Alerts::StatusRaised{kind, L"", L"", 20});
        ShowNow(settings);
        return PillTakesClicks(20, settings);
    };
    CHECK(hand(Alerts::StatusKind::BatteryLow) && !hand(Alerts::StatusKind::Charging));
    StateStore::app.alerts.Edit() = {};
    Send(Alerts::AlertsDismissed{});
    CHECK(!PillTakesClicks(20, settings));
    ShowNow(settings);
    CHECK(!PillTakesClicks(20, settings));
    settings.batteryAlerts = false;
    g_publishedSettings = std::make_shared<Settings>(settings);
    CHECK(!labeled(TestAlertItems(), L"Low battery")->enabled);
    Tools::g_ui.holdClosed = false;
    g_publishedSettings = before;
}

// Looking for the app of a notification and starting it is work for the background, so the click itself changes no window.
void OpeningAnAppIsLeftToTheBackground() {
    const HWND app = CreateWindowExW(0, L"IslandTest", L"App", WS_OVERLAPPEDWINDOW, 0, 0, 200, 100, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    ShowWindow(app, SW_SHOWMINNOACTIVE);
    const std::wstring name = ProgramName(ProgramPath(app));
    CHECK(IsIconic(app) && Alerts::FindNotificationApp(L"", name) == app);
    StateStore::app.alerts.Edit() = {};
    Send(Alerts::NotificationsArrived{{{.active = true, .app = name, .title = L"Hi"}}});
    StateStore::app.alerts.Edit().notification.shownAt -= 1.0;
    PublishState();
    ShowNow(g_testSettings);
    OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, MAKELPARAM(20, 20));
    OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, MAKELPARAM(20, 20));
    for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&m);
    CHECK(!StateStore::app.alerts->notification.active && IsIconic(app));
    DestroyWindow(app);
}

// Two notifications, one after the other. What is pressed is what the click is for: if that has gone by the time the button
// comes up, the one behind it stays, and the island stays closed.
void AClickIsForTheAlertItWasPressedOn() {
    const auto press = [] { OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, MAKELPARAM(20, 20)); };
    const auto release = [] { OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, MAKELPARAM(20, 20)); };
    const auto up = [] { return StateStore::app.alerts->notification.active ? StateStore::app.alerts->notification.app : std::wstring(); };
    const auto arrive = [&](std::initializer_list<const wchar_t*> apps) {
        StateStore::app.alerts.Edit() = {};
        for (const wchar_t* app : apps) Send(Alerts::NotificationsArrived{{{.active = true, .app = app, .title = L"Hi"}}});
        StateStore::app.alerts.Edit().notification.shownAt -= 1.0;   // it has been there for a while
        PublishState();
        ShowNow(g_testSettings);
        g_store.view.clickExpanded = false;
    };
    const auto timeRunsOut = [] {
        StateStore::app.alerts.Edit().notification.expiresAt = 0.0;
        ApplyEvents();
    };
    arrive({L"Mail", L"Chat"});
    press(), release();
    CHECK(up() == L"Chat");              // an ordinary click answers the first one
    press(), release();
    CHECK(up() == L"Chat");              // the second half of a double click isn't for the next
    for (const bool drawn : {true, false}) {
        arrive({L"Mail", L"Chat"});
        press();
        timeRunsOut();
        if (drawn) ShowNow(g_testSettings);
        release();
        CHECK(up() == L"Chat");
    }
    // With "expand on hover" off, a click opens the island, but not this one.
    const auto kept = g_publishedSettings;
    Settings clicks = g_testSettings;
    clicks.expandOnHover = false;
    g_publishedSettings = std::make_shared<Settings>(clicks);
    arrive({L"Mail"});
    press();
    timeRunsOut();
    ShowNow(clicks);
    release();
    CHECK(up().empty() && !g_store.view.clickExpanded);
    press(), release();
    CHECK(g_store.view.clickExpanded);
    g_store.view.clickExpanded = false;
    g_publishedSettings = kept;
}
// The island still shows an alert that has just gone. A click that lands then is for nobody: it doesn't open the island, and
// doesn't answer the next alert.
void AClickAfterItsAlertIsGoneDoesNothing() {
    StateStore::app.alerts.Edit() = {};
    Send(Alerts::NotificationsArrived{{{.active = true, .app = L"Mail", .title = L"Hi"}}});
    ShowNow(g_testSettings);
    CHECK(g_onIsland.kinds.front() == IslandKind::Notification);
    Send(Alerts::AlertsDismissed{});
    g_store.view.clickExpanded = false;
    OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, MAKELPARAM(20, 20));
    OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, MAKELPARAM(20, 20));
    CHECK(!g_store.view.clickExpanded);
    ShowNow(g_testSettings);
}

// There is only something to dismiss while an alert is up, whichever kind it is.
void DismissAlertComesWithAnAlert() {
    auto offered = [] {
        const MenuItems items = ContextMenuItems({}, AnAlertIsUp(g_testSettings));
        return std::any_of(items.begin(), items.end(), [](const MenuItem& i) { return i.label == L"Dismiss alert"; });
    };
    CHECK(!offered());
    Send(Alerts::OutputChanged{L"Headset"});
    CHECK(offered());
    Send(Alerts::AlertsDismissed{});
    CHECK(!offered());
    Send(Alerts::StatusRaised{Alerts::StatusKind::Charging, L"Charging", L"64%", 64});
    CHECK(offered());
    Send(Alerts::AlertsDismissed{});
    CHECK(!offered());
}

// Settings that can be picked from the menu: the choice that counts is ticked and at the right, and a click changes it.
void SettingsCanBePicked() {
    const std::shared_ptr<const Settings> before = g_publishedSettings;
    g_publishedSettings = std::make_shared<Settings>();
    const auto ticked = [](const MenuItem& item) {
        std::wstring all;
        for (const MenuItem& i : item.sub) if (i.checked) all += i.label;
        return all;
    };
    for (const auto item : {SizeItem, PositionItem, TimeFormatItem, ShowSecondsItem, UnitsItem}) {
        for (size_t i = 0; i < item().sub.size(); ++i) {
            const MenuItem choice = item().sub[i];
            CHECK(choice.stays && choice.enabled);
            choice.run();
            CHECK(item().detail == choice.label && ticked(item()) == choice.label);
        }
    }
    CHECK(CurrentSettings()->baseSizeScale == 2.0f && CurrentSettings()->position == Position::BottomRight && CurrentSettings()->use24HourClock);
    CHECK(CurrentSettings()->secondsCollapsed && CurrentSettings()->secondsExpanded && CurrentSettings()->weatherFahrenheit);
    CHECK(CurrentSettings()->own.baseSizeScale == 1.0f && !CurrentSettings()->own.weatherFahrenheit);   // Windhawk's own stay as they are

    // Pages are ticked on and off, down to the last one.
    const auto pages = [] { return ShowPagesItem(kSystemPages, {0, 1, 2, 3, 4}); };   // no battery here
    CHECK(pages().detail == L"5 of 5" && pages().sub.size() == 5);
    for (const size_t i : {0, 1, 3, 4}) pages().sub[i].run();
    CHECK(pages().detail == L"1 of 5" && ticked(pages()) == L"Memory" && !pages().sub[2].enabled && pages().sub[0].enabled);
    CHECK((CurrentSettings()->systemPages == std::vector<int>{2, 5}));   // the battery stays as it was
    pages().sub[0].run();
    CHECK(pages().detail == L"2 of 5" && pages().sub[2].enabled && (CurrentSettings()->systemPages == std::vector<int>{0, 2, 5}));
    g_publishedSettings = before;
}

// To another size, the island and what is on it grow and shrink together, in a window that is large enough all the way.
void TheSizeChangesAsAWhole() {
    AppState state;
    Settings settings = g_testSettings;
    IslandSprings springs;
    float most = 0.0f, last = 0.0f;
    int resized = 0, width = 0;
    bool whole = false;
    const auto step = [&] {
        g_testNow += 1.0 / 60.0;
        const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
        springs.Aim({open.width, open.height}, std::nullopt, SizeScale(settings));
        const bool moves = springs.Step(1.0f / 60.0f);
        const auto [now, room] = springs.Scale();
        g_testRenderer->scaling_ = springs.Scale();
        g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, springs.Size().width, springs.Size().height, false, false, g_testNow);
        CHECK(!whole || std::fabs(springs.Size().width / now - kIslandWidth) < 0.5f);
        CHECK(room >= std::min(now, SizeScale(settings)));
        most = std::max(most, std::fabs(now - std::exchange(last, now)));
        resized += std::exchange(width, g_testRenderer->bitmapWidth_) != g_testRenderer->bitmapWidth_;
        CHECK(static_cast<float>(g_testRenderer->bitmapWidth_) >= springs.Size().width);
        return moves;
    };
    settings.baseSizeScale = 1.0f;
    GoToTab(Tab::Clock);
    step();
    CHECK(springs.Scale().now == SizeScale(settings));   // it has nothing to grow from
    while (step()) {}
    whole = true;
    for (const float size : {2.0f, 0.75f, 1.0f}) {
        settings.baseSizeScale = size;
        most = 0.0f, resized = 0;
        int frames = 0;
        while (step() && frames < 300) ++frames;
        step();
        CHECK(frames > 5 && frames < 200 && most > 0.0f && most < 0.25f);
        CHECK(resized == 1 && springs.Scale().now == SizeScale(settings) && springs.Scale().most == SizeScale(settings));
    }
    g_reduceMotion = true;
    settings.baseSizeScale = 1.5f;
    step();
    CHECK(springs.Scale().now == SizeScale(settings));
    g_reduceMotion = false;
    g_testRenderer->scaling_.reset();
}

// What was picked shows in the open menu: its tick fades in, the text at the right rolls, and what gave way is gone after that.
void TheMenuShowsWhatWasPicked() {
    static int s_picked;
    s_picked = 0;
    const auto build = [] {
        MenuItem item{.label = L"Size", .detail = s_picked ? L"200%" : L"100%"};
        for (int i = 0; i < 2; ++i) item.sub.push_back(MenuChoice(i ? L"200%" : L"100%", s_picked == i, [i] { s_picked = i; }));
        item.sub[0].enabled = s_picked == 0;
        return MenuItems{item};
    };
    MenuWindow menu;
    if (!menu.Prepare(*g_testRenderer, {200, 200}, build, {})) {
        std::printf("menu test skipped: no compositor\n");
        ++g_failures;
        return;
    }
    const HWND window = FindWindowW(L"DynamicIslet.Menu", nullptr);
    const auto click = [&](int level, int row) {
        RECT box = {};
        GetWindowRect(window, &box);
        const D2D1_POINT_2F at = menu.menu_.RowBox(menu.menu_.Panels()[static_cast<size_t>(level)], row).Center();
        const LPARAM there = MAKELPARAM(static_cast<int>(at.x) - box.left, static_cast<int>(at.y) - box.top);
        for (const UINT message : {WM_LBUTTONDOWN, WM_LBUTTONUP}) MenuWindow::Proc(window, message, 0, there);
        menu.Frame(NowSeconds());
    };
    click(0, 0);
    CHECK(menu.views_.size() == 2 && menu.views_[1].rows[0].checked && !menu.views_[1].rows[1].checked && menu.views_[1].rows[1].tick);
    click(1, 1);
    CHECK(menu.Open() && s_picked == 1 && menu.views_[1].rows[1].checked && !menu.views_[1].rows[0].checked && !menu.views_[1].rows[0].enabled);
    CHECK(menu.views_[0].rows[0].detail.text == L"200%" && menu.gone_.size() == 1);
    menu.Frame(NowSeconds() + 1.0);
    CHECK(menu.gone_.empty() && menu.Open());
    menu.CloseNow();
}

// The island goes back on top when another app's window covers it, and its menu has to stay in front of it then.
void TheMenuStaysInFrontOfTheIsland() {
    const HWND before = g_hwnd.exchange(g_testWindow);
    MenuWindow menu;
    if (menu.Prepare(*g_testRenderer, {200, 200}, [] { return ContextMenuItems({}); }, {})) {
        const HWND window = FindWindowW(L"DynamicIslet.Menu", nullptr);
        ShowWindow(window, SW_SHOWNA);
        auto inFront = [&] {
            for (HWND w = GetWindow(g_testWindow, GW_HWNDPREV); w; w = GetWindow(w, GW_HWNDPREV)) if (w == window) return true;
            return false;
        };
        RaiseIsland(g_testWindow);
        CHECK(inFront());
        menu.Close();   // and while it fades
        RaiseIsland(g_testWindow);
        CHECK(inFront());
    } else {
        std::printf("menu test skipped: no compositor\n");
        ++g_failures;
    }
    menu.CloseNow();
    ShowWindow(g_testWindow, SW_HIDE);
    g_hwnd = before;
}

// Windows says when to look again: the front window moved or grew, the monitors changed.
void WindowsTellsWhenToLookAgain() {
    HWND front = CreateWindowExW(0, L"IslandTest", L"", WS_POPUP | WS_VISIBLE, 0, 0, 200, 100, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    const auto told = [](Look what) {
        for (int i = 0; i < 20; ++i) {
            for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&m);
            if (g_lookAgain & what) return true;
            Sleep(10);
        }
        return false;
    };
    WatchFrontWindow(front);
    told(kFrontWindow);
    g_lookAgain = 0;
    SetWindowPos(front, nullptr, 0, 0, 800, 600, SWP_NOZORDER | SWP_NOACTIVATE);
    CHECK(told(kFrontWindow));
    // It also wakes a thread that sleeps, as the island does behind a full-screen app.
    g_lookAgain = 0;
    static HWND s_front;
    s_front = front;
    std::thread later([] { Sleep(200); SetWindowPos(s_front, nullptr, 0, 0, 400, 300, SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS); });
    const ULONGLONG asleep = GetTickCount64();
    while (!(g_lookAgain & kFrontWindow) && GetTickCount64() - asleep < 4000) {
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 5000, QS_ALLINPUT);
        for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&m);
    }
    later.join();
    CHECK(GetTickCount64() - asleep < 1000);
    g_lookAgain = 0;
    SetWindowPos(g_testWindow, nullptr, 10, 10, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);   // another window
    CHECK(!told(kFrontWindow));
    WatchFrontWindow(nullptr);
    SetWindowPos(front, nullptr, 0, 0, 300, 300, SWP_NOZORDER | SWP_NOACTIVATE);
    CHECK(!told(kFrontWindow));
    DestroyWindow(front);
    for (UINT message : {WM_DISPLAYCHANGE, WM_SETTINGCHANGE}) {
        g_lookAgain = 0;
        OverlayWndProc(g_testWindow, message, 0, 0);
        CHECK(g_lookAgain & kMonitors);
    }
    const uint64_t changes = g_changes;
    OverlayWndProc(g_testWindow, WM_TIMECHANGE, 0, 0);
    CHECK(g_changes != changes);
}

void TheTabsAndControls() {
    AnAlertCanBeAnswered(false);
    AnAlertCanBeAnswered(true);
    ThePagesAnswerClicks();
    TheTogglesAnswerClicks();
    ASwipeLetsGoOfWhatItStartedOn();
    APressCanBeTakenBack();
    TheWheelTurnsInSteps();
    TheWheelKeepsItsWay();
    SideSwipesTurnTheTabs();
    TheWheelTurnsTheVolume();
    TheWheelTurnsTheSliders();
    WakingUpCountsOnce();
    TheRoundButtonKeepsItsReminderLit();
    LowPowerModeAndALowBatteryAreOneAlert();
    TheBatteryPageSaysWhatItIsDoing();
    TheBatteryShowsOnTheClosedIsland();
    TheBatteryFadesInOnTheClosedIsland();
    TheDateComesAndGoesOnTheClosedIsland();
    TheClosedIslandHasRoomForEverything();
    TheTogglesAreThereAtOnce();
    TheDialHasNoMinutesPastItsEnds();
    TheHoursNumbersDoNotJump();
    WhatIsOnItGoesWithTheIsland(), AnAlertMeetsAnIslandThatHides(), AnOpenIslandHides();
    TheBatteryStaysForItsAlert();
    ThePretendBatteryRaisesTheRealAlerts();
    UsbDevicesHaveOnePill();
    ATabStaysPutWhileTheIslandOpens();
    TheLyricsHaveTheirOwnControls();
    NobodyIsLeftWithoutLyrics();
    TheWheelLeavesTheCalendar();
    AJumpSkipsTheTabsBetween();
    ATabComesAndGoesSmoothly();
    AStillIslandStopsDrawing();
    ThePageDotsRest();
    AToolPageKeepsTheWheel();
}
// Text that comes to rest never hops: where it is drawn moves with it, and ends on a whole pixel. Several lines on the same
// spring, at places that are no whole pixels.
void TextComesToRestWithoutAHop() {
    for (const float hz : {60.0f, 165.0f}) {
        TextCache::Resting resting;
        const float dt = 1.0f / hz;
        for (const float rest : {40.2f, 71.45f, 71.55f, 100.9f, 120.0f}) {
            SpringFloat spring = 26.0f;
            const int line = 0;
            float before = 0.0f, hop = 0.0f, last = 0.0f, y = 0.0f, drawn = 0.0f;
            int more = 0;
            for (int i = 0; i < static_cast<int>(hz * 1.5f); ++i) {
                spring.Step(0.0f, dt, 0.36f, 0.72f);
                resting.BeginFrame(dt);
                y = rest + spring;
                drawn = y + resting.Aside(&line, y);
                if (i) hop = std::max(hop, std::fabs((drawn - before) - (y - last)));   // over how far it really moved
                before = drawn, last = y;
                more += resting.Settling();
            }
            CHECK(hop < 0.2f);
            CHECK(std::fabs(drawn - std::round(rest)) < 0.001f && !resting.Settling());  // sharp in the end, and then no more pictures are drawn for it
            CHECK(more < static_cast<int>(hz * 1.4f));
        }
        // What appears while nothing moves is sharp at once, also when it is there twice.
        resting.BeginFrame(dt), resting.BeginFrame(dt);
        const int other = 0;
        CHECK(std::fabs(10.3f + resting.Aside(&other, 10.3f) - 10.0f) < 0.001f && std::fabs(20.7f + resting.Aside(&other, 20.7f) - 21.0f) < 0.001f && !resting.Settling());
        // A list that is pulled along is not held back.
        for (int i = 1; i < 20; ++i) resting.BeginFrame(dt), resting.Aside(&other, 10.3f + 4.0f * static_cast<float>(i));
        CHECK(std::fabs(resting.Aside(&other, 200.0f)) <= 0.5f);
    }
}

// The system page has the battery's place before its first numbers are in, if there is a battery.
void TheBatteryHasItsPlaceFromTheStart() {
    for (const int percent : {-1, 60}) {
        AppState state;
        Settings settings = g_testSettings;
        settings.systemTab = true;
        state.alerts.Edit().battery.percent = percent;
        const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
        GoToTab(Tab::System);
        System::shown = 0;
        for (const bool valid : {false, true}) {
            if (valid) state.system.Edit() = {.valid = true, .cpu = 20, .battery = percent};
            for (int i = 0; i < 40; ++i) g_testNow += 0.02, g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, open.width, open.height, false, false, g_testNow);
            CHECK(std::ranges::count_if(g_store.hits.regions, [](const HitRegion& r) { return r.kind == HitKind::Stat && r.index >= System::kCells; }) == (percent < 0 ? 5 : 6));
        }
    }
}
// The same size of letters, however its scale was worked out.
void LettersKeepTheirHeight() {
    for (const float scale : {1.0f, 1.25f, 1.5f, 1.75f, 2.0f}) {
        for (const float place : {0.0f, 133.7f, 811.31f, 1290.049f}) {
            const float worked = ((place + 380.0f * scale) - place) / 380.0f;
            CHECK(TextCache::CleanScale(worked) == scale);
        }
    }
}

void TheRest() {
    LettersKeepTheirHeight();
    TheBatteryHasItsPlaceFromTheStart();
    TextComesToRestWithoutAHop();
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Media);
    MutingFadesTheVolume();
    TheGraphKeepsItsShape();
    TheGraphKeepsItsPace();
    TheColorFillsTheOpeningBar();
    TheTimeLinesMoveWithTheGraph();
    TheTimeLinesDoNotFlicker();
    TheWeatherCounts();
    TheCoverLandsWithTheIsland();
    TheCoverFadesIntoTheClock();
    TheClockComesToTheMusic();
    TheCollapsedClockCanGoWithoutTheWeather();
    TheWeatherFadesIntoTheClosedPill();
    TurningTheWeatherOffKeepsWhatFadesOut();
    WhatLeavesTheClosedPillFadesInFull();
    AnAlertComesWhileThePillCloses();
    WhatIsDroppedTakesNoRoom();
    TickingClocksStayInPlace();
    TheRainOnThePillLeavesQuietly();
    AlertsFadeInAndOut();
    AnotherMessageFadesIn();
    OnlyThePillUnderThePointerLifts();
    AnAlertMeetsAHalfOpenIsland();
}
// The mouse's back button leaves a page the way its arrow does. Elsewhere, and under an alert, it does nothing.
void TheMousesBackButtonLeavesAPage() {
    const auto back = [](int button = XBUTTON1) {
        OverlayWndProc(g_testWindow, WM_XBUTTONDOWN, MAKEWPARAM(0, button), 0);
        OverlayWndProc(g_testWindow, WM_XBUTTONUP, MAKEWPARAM(0, button), 0);
    };
    g_store.view.open = true;
    g_onIsland.kinds = {IslandKind::Idle};
    GoToTab(Tab::Control);
    Tools::OpenReminderForm(0, g_testSettings);
    Tools::OpenDatePicker();
    back(XBUTTON2);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kDatePicker);
    g_onIsland.kinds = {IslandKind::ToolAlert};
    back();
    CHECK(Tools::g_ui.page == Tools::ToolPage::kDatePicker);
    g_onIsland.kinds = {IslandKind::Idle};
    for (const int page : {Tools::ToolPage::kReminderForm, Tools::ToolPage::kReminders, Tools::ToolPage::kGrid, Tools::ToolPage::kGrid}) {
        back();
        CHECK(Tools::g_ui.page == page);
    }
    Tools::g_ui.page = Tools::ToolPage::kTimer;
    GoToTab(Tab::System);
    System::shown = 2;
    back();
    CHECK(System::shown == 0 && Tools::g_ui.page == Tools::ToolPage::kTimer);
    g_store.view.open = false;
    GoToTab(Tab::Control);
    back();
    CHECK(Tools::g_ui.page == Tools::ToolPage::kTimer);   // closed there is no page to leave
    Tools::g_ui.page = Tools::ToolPage::kGrid;
}
// Picture by picture: the light closes in on its button as it comes, and only ever gets smaller as it goes, also when it is
// called back half way or the island has been still for long. With less motion, it keeps its size.
void TheLightComesAndGoes() {
    AppState state;
    Settings settings = g_testSettings;
    settings.quickToggles = settings.systemTab = settings.controlCenter = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
    g_store.view.open = true;
    g_onIsland.kinds = {IslandKind::Idle};
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    IslandKeys::active = g_store.keys.browsing = true;
    const Spot timer{HitKind::Tool, Tools::ToolHit::kTimer};
    const auto shown = [] { return static_cast<float>(g_testRenderer->lightShown_); };
    const auto out = [] { return static_cast<float>(g_testRenderer->lightOut_); };
    const auto frame = [&](double sec = 1.0 / 60.0) {
        g_testNow += sec;
        g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, open.width, open.height, false, false, g_testNow);
    };
    const auto rest = [&] { for (int i = 0; i < 90; ++i) frame(); };
    for (const bool less : {false, true}) {
        g_reduceMotion = less;
        for (const double still : {0.0, 5.0}) {
            g_store.keys.on = Spot{};
            rest();
            g_testNow += still;
            g_store.keys.on = timer;
            bool closesIn = false;
            float before = 3.0f;
            for (int i = 0; i < 90; ++i) {
                frame();
                if (shown() > 0.05f && shown() < 0.95f) {
                    closesIn |= out() > 0.2f;
                    CHECK(less ? out() == 0.0f : out() >= -0.01f && out() <= before + 0.01f);
                }
                before = out();
            }
            CHECK(closesIn == !less && shown() > 0.99f && std::fabs(out()) < 0.05f);
            g_testNow += still;
            g_store.keys.on = Spot{};
            before = out();
            for (int i = 0; i < 90; ++i) {
                frame();
                if (shown() <= 0.01f) break;
                CHECK(less ? out() == 0.0f : out() <= before + 0.01f && out() > before - 1.2f);
                before = out();
            }
            CHECK(shown() <= 0.01f);
        }
    }
    g_reduceMotion = false;
    // Called back half way, and sent off again.
    g_store.keys.on = timer;
    rest();
    for (int turn = 0; turn < 6; ++turn) {
        g_store.keys.on = turn % 2 ? timer : Spot{};
        for (int i = 0; i < 5; ++i) {
            const float before = out();
            frame();
            CHECK(std::fabs(out() - before) < 1.2f && std::fabs(out()) <= 3.01f);
        }
    }
    // On a page inside a tab, the tabs don't turn, so it stays there too.
    Tools::g_ui.page = Tools::ToolPage::kTimer;
    g_store.keys.on = Spot{HitKind::Tool, Tools::ToolHit::kTimerStart};
    rest();
    for (const WPARAM key : {VK_NEXT, VK_PRIOR}) OverlayWndProc(g_testWindow, WM_KEYDOWN, key, 0);
    CHECK((g_store.keys.on == Spot{HitKind::Tool, Tools::ToolHit::kTimerStart}) && CurrentTab(settings) == Tab::Control);
    // At the first tab as at the last.
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    GoToTab(TabList(settings).front());
    g_store.keys.on = timer;
    OverlayWndProc(g_testWindow, WM_KEYDOWN, VK_PRIOR, 0);
    CHECK(g_store.keys.on == timer);
    IslandKeys::active = g_store.keys.browsing = g_store.view.open = false;
    g_store.keys.on = Spot{};
    rest();
    g_publishedSettings = std::make_shared<Settings>(g_testSettings);
}
// A page that gives way to another takes the light along, and it is gone when the page is. Going from tab to tab, and in and out of a page
// inside one.
void TheLightGoesWithItsPage() {
    AppState state;
    Settings settings = g_testSettings;
    settings.quickToggles = settings.systemTab = settings.controlCenter = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
    g_store.view.open = true;
    g_onIsland.kinds = {IslandKind::Idle};
    IslandKeys::active = g_store.keys.browsing = true;
    const Spot timer{HitKind::Tool, Tools::ToolHit::kTimer};
    const auto top = [] { return static_cast<float>(g_testRenderer->light_[1]); };
    const auto shown = [] { return static_cast<float>(g_testRenderer->lightShown_); };
    const auto frame = [&] {
        g_testNow += 1.0 / 60.0;
        g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, open.width, open.height, false, false, g_testNow);
    };
    const auto rest = [&] { for (int i = 0; i < 90; ++i) frame(); };
    const auto startOnTimer = [&] {
        GoToTab(Tab::Control);
        Tools::g_ui.page = Tools::ToolPage::kGrid;
        g_store.keys.on = timer;
        rest();
        CHECK(shown() > 0.99f);
    };
    for (const int way : {1, -1}) {
        startOnTimer();
        const float from = top();
        StepIdleTab(way);
        CHECK(CurrentTab(settings) != Tab::Control);
        bool moved = false;
        for (int i = 0; i < 90; ++i) {
            frame();
            const HitRegion* button = RegionOf(g_store.hits.regions, timer);   // on the page that leaves
            if (!button) continue;
            CHECK(std::fabs(top() - button->outline.top) < 0.5f);
            moved |= static_cast<float>(way) * (from - top()) > 3.0f && shown() > 0.05f;
        }
        CHECK(moved && shown() <= 0.01f);
    }
    // The timer's page sinks again as it is left.
    Tools::g_ui.page = Tools::ToolPage::kTimer;
    GoToTab(Tab::Control);
    g_store.keys.on = Spot{HitKind::Tool, Tools::ToolHit::kDial};
    rest();
    const float from = top();
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    for (int i = 0; i < 5; ++i) frame();
    CHECK(shown() > 0.05f && top() - from > 3.0f);
    // On a page that arrives, the light is on its button all the way.
    startOnTimer();
    StepIdleTab(1);
    rest();
    StepIdleTab(-1);
    frame();
    g_store.keys.on = timer;
    for (int i = 0; i < 60; ++i) {
        frame();
        if (const HitRegion* button = RegionOf(g_store.hits.regions, timer)) CHECK(std::fabs(top() - button->outline.top) < 0.5f);
    }
    CHECK(shown() > 0.99f);
    IslandKeys::active = g_store.keys.browsing = g_store.view.open = false;
    g_store.keys.on = Spot{};
    rest();
    g_publishedSettings = std::make_shared<Settings>(g_testSettings);
}
// After a click on the island, Tab goes through all that can be clicked, row by row, and Enter does what a click does.
void TabGoesThroughTheButtons() {
    AppState state;
    Settings settings = g_testSettings;
    settings.quickToggles = settings.systemTab = settings.controlCenter = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
    const auto draw = [&] { Draw(state, open, std::nullopt); g_testNow += 0.7; Draw(state, open, std::nullopt); };
    const auto key = [](WPARAM k) { OverlayWndProc(g_testWindow, WM_KEYDOWN, k, 0); };
    const auto on = [] { return g_store.keys.on.Value(); };
    g_store.view.open = true;
    g_onIsland.kinds = {IslandKind::Idle};
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    Tools::ResetTimer(), Tools::ClearStopwatch();
    draw();
    key(VK_TAB);
    CHECK(on().kind == HitKind::None);   // the keyboard isn't the island's yet
    IslandKeys::active = true;
    g_store.keys.browsing = true;
    using namespace Tools::ToolHit;
    std::vector<int> seen;
    for (int i = 0; i < 8; ++i) key(VK_TAB), seen.push_back(on().index);
    CHECK((seen == std::vector<int>{kTimer, kTimerStart, kStopwatch, kSwStart, kReminders, kScreenshot, kCalculator, kTimer}));   // and round again
    StepKeyFocus(-1);
    CHECK(on().index == kCalculator);
    key(VK_UP);
    CHECK(on().index == kReminders || on().index == kSwStart || on().index == kStopwatch);   // the nearest above
    // In, and out again. What has gone is not where the keys are.
    StepKeyFocus(1);
    g_store.keys.on = Spot{HitKind::Tool, kTimer};
    draw();
    CHECK(g_testRenderer->lightShown_ > 0.9f && std::fabs((g_testRenderer->light_[2] - g_testRenderer->light_[0]) / (g_testRenderer->light_[3] - g_testRenderer->light_[1]) - 107.0f / 84.0f) < 0.1f);   // around the card
    key(VK_RETURN);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kTimer);
    Draw(state, open, std::nullopt);
    CHECK(g_testRenderer->lightShown_ > 0.05f && g_testRenderer->lightShown_ < 0.95f && g_testRenderer->lightOut_ < 0.0f);   // smaller as it goes
    for (int i = 0; i < 4; ++i) draw();
    CHECK(g_testRenderer->lightShown_ < 0.05f);
    key(VK_TAB);
    CHECK(on().index == kBack);
    const int before = static_cast<int>(Tools::TimerMinutes());
    g_store.keys.on = Spot{HitKind::Tool, kDial};
    key(VK_RIGHT);
    CHECK(static_cast<int>(Tools::TimerMinutes()) == before + 1);
    key(VK_ESCAPE);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kGrid && g_store.keys.browsing);
    // The other tabs, and a slider.
    key(VK_NEXT);
    CHECK(CurrentTab(settings) != Tab::Control && on().kind == HitKind::None);
    GoToTab(Tab::Toggles);
    state.devices.Edit().wifi.reported = 1, state.devices.Edit().bluetooth.reported = -1;   // it has no Bluetooth
    draw();
    seen.clear();
    using namespace Devices::ToggleHit;
    for (int i = 0; i < 3; ++i) key(VK_TAB), seen.push_back(on().index);
    CHECK((seen == std::vector<int>{kWifi, kBrightness, kSound}));
    state.devices.Edit().bluetooth.reported = 1, state.audio.Edit().micMuted = {.reported = 0};
    draw();
    g_store.keys.on = Spot{};
    seen.clear();
    for (int i = 0; i < 7; ++i) key(VK_TAB), seen.push_back(on().index);   // down the one card, and then the other two
    CHECK((seen == std::vector<int>{kWifi, kBluetooth, kMic, kMicMute, kBrightness, kSound, Devices::ToggleHit::kVolume}));
    state.audio.Edit() = {};
    StateStore::app.audio.Edit().level.reported = 0.5f;
    PublishState();
    g_store.keys.on = Spot{HitKind::Toggle, Devices::ToggleHit::kVolume};
    key(VK_UP);
    CHECK(std::fabs(CurrentState()->audio->level.Shown() - 0.55f) < 0.001f);
    g_store.keys.on = Spot{HitKind::Transport, kSpeaker};
    key(VK_DOWN);
    CHECK(std::fabs(CurrentState()->audio->level.Shown() - 0.50f) < 0.001f);
    // A form has an order of its own, and gives the keys back to the page.
    GoToTab(Tab::Control);
    Tools::OpenReminderForm(0, settings);
    key(VK_TAB);
    CHECK(Tools::g_form.focus == kSubmit);
    key(VK_TAB);
    CHECK(Tools::g_form.focus == kFieldHours);
    key(VK_ESCAPE);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kReminders && IslandKeys::active && g_store.keys.browsing);
    key(VK_ESCAPE), key(VK_ESCAPE);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kGrid && !IslandKeys::active && !g_store.keys.browsing);   // the last one hands them back
    // A click is the pointer's turn again.
    IslandKeys::active = g_store.keys.browsing = true;
    draw();
    CHECK(Click(kTimer) && !g_store.keys.browsing && g_store.keys.ready);
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    IslandKeys::Release();
    g_store.view.open = false;
    StateStore::app.audio.Edit() = {};
    PublishState();
    g_publishedSettings = std::make_shared<Settings>(g_testSettings);
}
// With the keys, Enter on the player's speaker opens the slider, which Tab then goes to, and Enter once more mutes. Only going past it
// leaves the buttons in sight, and none of them is skipped after the slider.
void EnterOpensTheVolumeSlider() {
    AppState& app = StateStore::app;
    app.media.Edit() = {.available = true, .title = L"Song", .artist = L"Someone", .endTicks = 2000000000, .positionTicks = 200000000};
    app.media.Edit().shuffleSupported = app.media.Edit().repeatSupported = true;
    app.audio.Edit() = {};
    app.audio.Edit().level.reported = 0.5f;
    PublishState();
    g_store.tabs.mediaViewActive = g_store.view.open = true;
    GoToTab(Tab::Media);
    const Activity open = ActivityForKind(IslandKind::Media, {*g_testRenderer, app, g_testSettings, g_testNow}, false, true);
    const auto draw = [&](int frames) { for (int i = 0; i < frames; ++i) Draw(app, open, std::nullopt); };
    const auto key = [&](WPARAM k) { OverlayWndProc(g_testWindow, WM_KEYDOWN, k, 0), OverlayWndProc(g_testWindow, WM_KEYUP, k, 0), draw(30); };
    const auto on = [](HitKind kind, int index) { return g_store.keys.on == Spot{kind, index}; };
    const auto slider = [] { return RegionOf(g_store.hits.regions, {HitKind::Volume, 0}) != nullptr; };
    const auto muted = [] { return CurrentState()->audio->muted.Shown(); };
    const int first = static_cast<int>(Media::Button::Shuffle), play = static_cast<int>(Media::Button::PlayPause);
    IslandKeys::active = g_store.keys.browsing = true;
    g_store.keys.on = Spot{HitKind::Transport, kSpeaker};
    draw(60);
    CHECK(!slider());
    key(VK_TAB);
    CHECK(on(HitKind::Transport, first) && !slider());
    g_store.keys.on = Spot{HitKind::Transport, kSpeaker};
    key(VK_RETURN);
    CHECK(slider() && !muted());
    draw(200);
    CHECK(slider());                     // for as long as the keys are there
    const HitRegion* under = RegionOf(g_store.hits.regions, {HitKind::Transport, play});
    CHECK(under && under->outOfSight);   // the pointer can't click what the slider covers
    key(VK_RETURN);
    CHECK(slider() && muted());
    key(VK_RETURN);
    CHECK(!muted());
    key(VK_TAB);
    CHECK(on(HitKind::Volume, 0) && slider());
    key(VK_RIGHT);
    CHECK(std::fabs(CurrentState()->audio->level.Shown() - 0.55f) < 0.001f);
    OverlayWndProc(g_testWindow, WM_KEYDOWN, VK_TAB, 0), OverlayWndProc(g_testWindow, WM_KEYUP, VK_TAB, 0);
    draw(20);
    CHECK(on(HitKind::Transport, first) && !slider());
    const HitRegion* back = RegionOf(g_store.hits.regions, {HitKind::Transport, play});
    CHECK(back && !back->outOfSight);
    g_store.keys.on = Spot{HitKind::Transport, kSpeaker};
    draw(30);
    CHECK(!slider());                    // it was closed for good
    IslandKeys::Release();
    g_store.keys.on = Spot{};
    app.media.Edit() = {}, app.audio.Edit() = {};
    PublishState();
    draw(60);
    g_store.tabs.mediaViewActive = g_store.view.open = false;
}
// The timeline of a player that lets it be moved takes a click, a drag, Tab and the arrows. A key that is held goes on at an even
// pace, and the light jumps along.
void TheTimelineCanBeMoved() {
    AppState& app = StateStore::app;
    app.media.Edit() = {.available = true, .title = L"Song", .artist = L"Someone", .endTicks = 2000000000, .positionTicks = 200000000};
    app.media.Edit().seekSupported = app.media.Edit().shuffleSupported = app.media.Edit().repeatSupported = true;
    PublishState();
    g_store.tabs.mediaViewActive = g_store.view.open = true;
    GoToTab(Tab::Media);
    const Activity open = ActivityForKind(IslandKind::Media, {*g_testRenderer, app, g_testSettings, g_testNow}, false, true);
    const auto draw = [&] { for (int i = 0; i < 20; ++i) Draw(app, open, std::nullopt); };
    draw();
    const auto at = [&](float fraction) {
        const HitRegion* bar = RegionOf(g_store.hits.regions, {HitKind::Scrubber, 0});
        CHECK(bar);
        const float x = g_store.hits.scrubL + (g_store.hits.scrubR - g_store.hits.scrubL) * fraction;
        return MAKELPARAM(static_cast<int>(std::lround(x)), bar ? static_cast<int>((bar->t + bar->b) * 0.5f) : 0);
    };
    const auto seconds = [] { return static_cast<double>(CurrentState()->media->positionTicks) / 1e7; };
    OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, at(0.5f)), OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, at(0.5f));
    CHECK(std::fabs(seconds() - 100.0) < 1.5);
    OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, at(0.5f)), OverlayWndProc(g_testWindow, WM_MOUSEMOVE, 0, at(0.75f)), OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, at(0.75f));
    CHECK(std::fabs(seconds() - 150.0) < 1.5);
    draw();
    // Space plays and pauses, also with the keys on the timeline. On a button, it clicks that.
    const auto plays = [] { return CurrentState()->media->playing.Shown(); };
    CHECK(!plays());
    OverlayWndProc(g_testWindow, WM_HOTKEY, ID_SPACE_HOTKEY, 0);
    CHECK(plays());
    IslandKeys::active = g_store.keys.browsing = true;
    g_store.keys.on = Spot{HitKind::Scrubber, 0};
    OverlayWndProc(g_testWindow, WM_KEYDOWN, VK_SPACE, 0);
    CHECK(!plays());
    g_store.keys.on = Spot{HitKind::Transport, static_cast<int>(Media::Button::Shuffle)};
    const bool shuffled = CurrentState()->media->shuffle.Shown();
    OverlayWndProc(g_testWindow, WM_KEYDOWN, VK_SPACE, 0);
    CHECK(!plays() && CurrentState()->media->shuffle.Shown() != shuffled);
    // The wheel still turns the tabs.
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    g_onIsland.kinds = {IslandKind::Media};
    Sleep(250);   // the wheel's last test
    for (int i = 0; i < 2; ++i) TurnWheel(static_cast<int>(g_pillClientRect.left) + 40, static_cast<int>(g_pillClientRect.top) + 20, -WHEEL_DELTA, false, g_testSettings);
    CHECK(CurrentTab(g_testSettings) != Tab::Media && g_store.keys.browsing);
    // Past the last tab there is nowhere to go, so the keys stay where they are.
    GoToTab(TabList(g_testSettings).back());
    const Spot stays{HitKind::Tool, Tools::ToolHit::kTimer};
    g_store.keys.on = stays;
    Sleep(250);
    TurnWheel(static_cast<int>(g_pillClientRect.left) + 40, static_cast<int>(g_pillClientRect.top) + 20, -WHEEL_DELTA, false, g_testSettings);
    CHECK(g_store.keys.on == stays);
    Sleep(250);
    TurnWheel(static_cast<int>(g_pillClientRect.left) + 40, static_cast<int>(g_pillClientRect.top) + 20, WHEEL_DELTA, true, g_testSettings);
    CHECK(g_store.keys.on == stays);
    OverlayWndProc(g_testWindow, WM_KEYDOWN, VK_NEXT, 0);
    CHECK(g_store.keys.on == stays && CurrentTab(g_testSettings) == TabList(g_testSettings).back());
    OverlayWndProc(g_testWindow, WM_KEYDOWN, VK_PRIOR, 0);
    CHECK(g_store.keys.on == Spot{} && CurrentTab(g_testSettings) != TabList(g_testSettings).back());
    OverlayWndProc(g_testWindow, WM_HOTKEY, ID_SPACE_HOTKEY, 0);
    CHECK(!plays());   // only on the player
    GoToTab(Tab::Media);
    draw();
    g_store.keys.on = Spot{};
    const auto key = [](WPARAM k, bool held = false) { OverlayWndProc(g_testWindow, WM_KEYDOWN, k, held ? 1 << 30 : 0); };
    bool reached = false;
    for (int i = 0; i < 12 && !reached; ++i) key(VK_TAB), reached = g_store.keys.on.Value() == Spot{HitKind::Scrubber, 0};
    CHECK(reached);
    const double before = seconds();
    key(VK_LEFT);
    CHECK(seconds() < before - 3.0);
    const Spot from = g_store.keys.on;
    key(VK_TAB);
    const Spot next = g_store.keys.on;
    CHECK(!(next == from));
    key(VK_TAB, true);   // at once: too soon
    CHECK(g_store.keys.on.Value() == next);
    Sleep(130);
    key(VK_TAB, true);
    CHECK(!(g_store.keys.on.Value() == next));
    Draw(app, open, std::nullopt);
    if (const HitRegion* there = RegionOf(g_store.hits.regions, g_store.keys.on)) CHECK(g_testRenderer->lightShown_ < 0.15f || std::fabs(g_testRenderer->light_[0] - there->outline.left) < 0.5f);
    key(VK_TAB);
    CHECK(!g_store.keys.held);
    IslandKeys::active = g_store.keys.browsing = false;
    g_store.keys.on = Spot{};
    g_store.tabs.mediaViewActive = g_store.view.open = false;
    app.media.Edit() = {};
    PublishState();
}
// Every reminder and then its circle, also those that the list has yet to scroll to, and the same again the next time round.
void TabGoesThroughTheReminders() {
    AppState state;
    Settings settings = g_testSettings;
    settings.controlCenter = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const std::vector<Tools::Reminder> kept = ToolsNow().reminders;
    ToolsNow().reminders.clear();
    for (int i = 0; i < 5; ++i) ToolsNow().reminders.push_back({i + 1, UnixNowSeconds() + 86400 * (i + 1), L"One"});
    state.tools = StateStore::app.tools;
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
    const auto draw = [&] { for (int i = 0; i < 40; ++i) g_testNow += 0.02, Draw(state, open, std::nullopt); };
    const auto step = [&](WPARAM k) {
        OverlayWndProc(g_testWindow, WM_KEYDOWN, k, 0);
        draw();
        return g_store.keys.on.Value().index;
    };
    using namespace Tools::ToolHit;
    g_store.view.open = true;
    g_onIsland.kinds = {IslandKind::Idle};
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kReminders;
    Tools::g_ui.reminderScroll = {};
    draw();
    IslandKeys::active = g_store.keys.browsing = true;
    g_store.keys.on = Spot{};
    std::vector<int> all = {kBack, kReminderNew};
    for (int i = 0; i < 5; ++i) all.push_back(kReminderFirst + i), all.push_back(kReminderTick + i);
    for (int round = 0; round < 3; ++round) {
        for (const int id : all) {
            CHECK(step(VK_TAB) == id);
            const HitRegion* at = RegionOf(g_store.hits.regions, g_store.keys.on);
            CHECK(at && !at->outOfSight);
            if (id >= kReminderFirst && id < kReminderTick) CHECK(at && std::fabs((at->b - at->t) / SizeScale(settings) - 36.0f) < 1.5f);   // all of it
        }
    }
    // And back again.
    g_store.keys.on = Spot{HitKind::Tool, kBack};
    StepKeyFocus(-1);
    CHECK(g_store.keys.on.Value().index == kReminderTick + 4);
    // It fills up while they are on the button: that takes no click, and Tab goes past it. With room again, it is back.
    const std::vector<Tools::Reminder> few = ToolsNow().reminders;
    g_store.keys.on = Spot{HitKind::Tool, kReminderNew};
    while (!ToolsNow().Full()) ToolsNow().reminders.push_back({100 + static_cast<int64_t>(ToolsNow().reminders.size()), UnixNowSeconds() + 86400 * 9, L"More"});
    draw();
    CHECK(!RegionOf(g_store.hits.regions, Spot{HitKind::Tool, kReminderNew}));
    step(VK_RETURN);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kReminders);
    g_store.keys.on = Spot{HitKind::Tool, kBack};
    CHECK(step(VK_TAB) == kReminderFirst);
    ToolsNow().reminders = few;
    draw();
    CHECK(RegionOf(g_store.hits.regions, Spot{HitKind::Tool, kReminderNew}));
    // Beside the calendar, it is the same.
    GoToTab(Tab::Calendar);
    draw();
    g_store.keys.on = Spot{};
    for (int i = 0; i < 3; ++i) CHECK(step(VK_TAB) == kUpcoming + i && step(VK_TAB) == kReminderTick + i);
    IslandKeys::active = g_store.keys.browsing = false;
    g_store.keys.on = Spot{};
    g_store.view.open = false;
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    Tools::g_ui.reminderScroll = {};
    ToolsNow().reminders = kept;
    g_publishedSettings = std::make_shared<Settings>(g_testSettings);
}
// A timer goes off over a form that is being typed in. The letters still go there, but nothing that is out of sight is
// saved or closed.
void TypingGoesOnUnderAnAlert() {
    Tools::OpenReminderForm(0, g_testSettings);
    IslandKeys::active = true;
    const auto key = [](UINT msg, WPARAM k) { OverlayWndProc(g_testWindow, msg, k, 0); };
    for (const wchar_t c : {L'C', L'a'}) key(WM_CHAR, c);
    g_onIsland.kinds = {IslandKind::ToolAlert};
    const size_t reminders = ToolsNow().reminders.size();
    for (const wchar_t c : {L'l', L'l', L'x'}) key(WM_CHAR, c);
    for (const WPARAM k : {VK_BACK, VK_RETURN, VK_ESCAPE, VK_TAB}) key(WM_KEYDOWN, k);
    CHECK(Tools::g_form.message.text == L"Call" && Tools::g_ui.page == Tools::ToolPage::kReminderForm && ToolsNow().reminders.size() == reminders);
    CHECK(Tools::g_form.focus == Tools::ToolHit::kFieldMessage);
    key(WM_SYSKEYDOWN, VK_F4);
    Tools::FocusField(Tools::ToolHit::kFieldHours);
    const int64_t due = Tools::g_form.Due();
    for (int i = 0; i < 3; ++i) OverlayWndProc(g_testWindow, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), 0);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kReminderForm && Tools::g_form.Due() == due);
    g_onIsland.kinds = {IslandKind::Idle};
    key(WM_KEYDOWN, VK_ESCAPE);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kReminders);
    IslandKeys::active = false;
}

void TheMenusAndTheWindow() {
    TheWeatherGraphBends();
    ThePrecipitationBarsRise();
    AUnitStaysInItsPlace();
    ManyRemindersScroll();
    AStatOpensAndCloses();
    ALiveTimerHasItsOwnMenu();
    EachPageHasItsOwnMenu();
    TheScreensAreInTheMenu();
    SettingsCanBePicked();
    RemindersClearFromTheirMenu();
    IdleCardsStartFromTheirMenu();
    TheEndMovesWithTheRuler();
    DismissAlertComesWithAnAlert();
    AlertsArePausedFromTheMenu();
    TheStopwatchHandGoesRoundInAMinute();
    TheHandsStayWhileTheirPillLeaves();
    TestAlertsShowUp();
    OpeningAnAppIsLeftToTheBackground();
    AClickAfterItsAlertIsGoneDoesNothing();
    AClickIsForTheAlertItWasPressedOn();
    AnAlertIsFlickedAway();
    TheMenuStaysInFrontOfTheIsland();
    TheMenuShowsWhatWasPicked();
    TheSizeChangesAsAWhole();
    TypingGoesOnUnderAnAlert();
    TheMousesBackButtonLeavesAPage();
    TheLightComesAndGoes(), TheLightGoesWithItsPage(), TabGoesThroughTheButtons();
    EnterOpensTheVolumeSlider();
    TheTimelineCanBeMoved();
    WindowsTellsWhenToLookAgain();
}

int main() {
    BYTE noKeys[256] = {};
    SetKeyboardState(noKeys);   // Ctrl or Shift may be held in another app while the tests run
    HDESK desk = CreateDesktopW(L"IslandTest", nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desk || !SetThreadDesktop(desk)) {
        std::printf("click tests skipped: no desktop to run them on\n");
        return 2;
    }
    Tasks::stopping = true;   // no click here may reach this PC's sound, radios, screen or apps
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.lpszClassName = L"IslandTest";
    wc.hInstance = GetModuleHandleW(nullptr);
    RegisterClassW(&wc);
    g_testWindow = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOREDIRECTIONBITMAP | WS_EX_NOACTIVATE, wc.lpszClassName, L"", WS_POPUP,
                                   0, 0, 520, 140, nullptr, nullptr, wc.hInstance, nullptr);
    g_testSettings.weather = g_testSettings.toolSound = false;
    g_publishedSettings = std::make_shared<Settings>(g_testSettings);
    Tools::g_ui.loaded = true;
    GpuSurface::refreshes = 0;
    // In parts, which run at the same time (PARTS in build/build.py).
    const wchar_t* part = wcsstr(GetCommandLineW(), L"--part=");
    const int only = part ? _wtoi(part + 7) : -1;
    if (only > 0) RenderCore::driver = D3D_DRIVER_TYPE_WARP;   // they would wait for each other at the graphics card. The first part draws with it
    Renderer renderer;
    g_testRenderer = &renderer;
    if (!renderer.Initialize(g_testWindow)) {
        std::printf("click tests skipped: no graphics device\n");
        return 2;
    }
    for (int i = 0; i < 4; ++i) if (only < 0 || only == i + 1) AlertsHandOverSmoothly(i);
    if (only > 0 && only < 5) return g_failures ? 1 : 0;
    if (only <= 0) TheTabsAndControls();
    if (only < 0 || only == 5) TheRest();
    if (only < 0 || only == 6) TheMenusAndTheWindow();
    if (only < 0 || only == 7) PlainLyricsLeaveFromTheTop(), BetterLyricsTakeOver();
    if (only < 0 || only == 8) g_store.tabs.mediaViewActive = true, ALongTitleTravelsWithoutAJump();
    if (only < 0 || only == 9) TabGoesThroughTheReminders();
    std::printf(g_failures ? "%d check(s) failed\n" : "all click tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
