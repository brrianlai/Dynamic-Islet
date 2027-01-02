// Clicks, presses, swipes, the wheel, and the mouse's back button.
void ThePagesAnswerClicks() {
    AppState state;
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    auto tap = [&](int id) {
        Draw(state, open, std::nullopt);
        g_testNow += 0.6;   // until the page has turned
        Draw(state, open, std::nullopt);
        CHECK(Click(id));
    };
    Tools::ResetTimer(), Tools::SetTimer(std::chrono::minutes(5), L"");
    GoToTab(Tab::Control);
    tap(Tools::ToolHit::kTimer);
    CHECK(ToolsNow().timer.duration == std::chrono::minutes(5));
    tap(Tools::ToolHit::kMoreFirst + 1);
    CHECK(ToolsNow().timer.phase == Tools::TimerState::Phase::Idle && ToolsNow().timer.duration == std::chrono::minutes(6));
    tap(Tools::ToolHit::kLessFirst + 1);
    CHECK(ToolsNow().timer.duration == std::chrono::minutes(5) && !IslandKeys::active);
    tap(Tools::ToolHit::kTimerStart);
    CHECK(ToolsNow().timer.phase == Tools::TimerState::Phase::Running);
    tap(Tools::ToolHit::kAddFirst);
    CHECK(ToolsNow().timer.total == std::chrono::minutes(6));
    tap(Tools::ToolHit::kTimerReset);
    // A number is pulled along, and lights up no button on the way.
    g_testNow += 1.0;
    Draw(state, open, std::nullopt);
    const HitRegion* tile = RegionOf(g_store.hits.regions, {HitKind::Tool, Tools::ToolHit::kFieldMinutes});
    CHECK(tile);
    if (tile) {
        const HitRegion r = *tile;   // each click may draw new ones
        const int x = static_cast<int>((r.l + r.r) * 0.5f);
        const float step = (r.b - r.t) * Tools::LengthWheel::kStep / Tools::kLengthTileH;
        const auto at = [&](float numbers) { return MAKELPARAM(x, static_cast<int>(std::lround(r.t + 0.42f * (r.b - r.t) + step * numbers))); };
        OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, at(0.0f));
        OverlayWndProc(g_testWindow, WM_MOUSEMOVE, 0, at(-3.0f));
        CHECK(Tools::g_ui.wheel.dragged && g_pointerInput.Dragging());
        Sleep(80);
        OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, at(-3.0f));
        CHECK(Tools::g_ui.wheel.id == 0 && ToolsNow().timer.duration == std::chrono::minutes(8) && !IslandKeys::active);
        CHECK(ToolsNow().timer.phase == Tools::TimerState::Phase::Idle);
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
    tap(Tools::ToolHit::kFieldName);
    CHECK(Tools::g_form.focus == Tools::ToolHit::kFieldName);
    Tools::FormChar(L'A');
    Tools::OpenWhen(false);   // from the pull-down
    tap(Tools::ToolHit::kMonthNext);
    tap(Tools::ToolHit::kDayFirst + 15);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kWhen && Tools::g_form.day->wDay == 15 && !Tools::g_form.timed);
    tap(Tools::ToolHit::kTimeSwitch);
    CHECK(Tools::g_form.timed);
    tap(Tools::ToolHit::kFieldHours);
    CHECK(Tools::g_form.focus == Tools::ToolHit::kFieldHours);
    tap(Tools::ToolHit::kSubmit);
    CHECK(Tools::OnEditor() && Tools::g_editor.day && Tools::g_editor.day->wDay == 15 && Tools::g_editor.minute);
    tap(Tools::ToolHit::kSubmit);
    CHECK(ToolsNow().reminders.size() == 1 && ToolsNow().reminders[0].message == L"A" && !Tools::OnEditor());
    tap(Tools::ToolHit::kReminderFirst);
    CHECK(Tools::OnEditor() && Tools::g_editor.id == ToolsNow().reminders[0].id);
    tap(Tools::ToolHit::kSubmit);   // it has a name, so the cross has made way for the check mark
    CHECK(!Tools::OnEditor());
    tap(Tools::ToolHit::kReminderTick);
    CHECK(ToolsNow().reminders[0].tickedAt > 0.0);
}

// The toggles' sliders fill from the left. The round microphone and the speaker mute, and the rest of their rows has a menu.
void TheTogglesAnswerClicks() {
    AppState state;
    std::vector<AudioOutput>& outputs = StateStore::app.audio.Edit().outputs.list;
    outputs = {{L"a", L"Speakers"}, {L"b", L"Headset"}, {L"c", L"Monitor"}, {L"d", L"TV"}, {L"e", L"Dock"}};
    StateStore::app.audio.Edit().outputs.inUse = {.reported = L"a"};
    StateStore::app.audio.Edit().levelOf = L"a";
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
    // Another output comes into use while the slider, or the speaker on it, is in hand: it keeps its own volume, and stays muted.
    const AudioState before = audio();
    for (const int from : {kVolume, kMute}) {
        for (const bool released : {false, true}) {
            send(WM_LBUTTONDOWN, from == kMute ? find(kMute) : volume, 0.5f);
            send(WM_MOUSEMOVE, volume, 0.70f);
            CHECK(audio().dragging);
            StateStore::app.audio.Edit().outputs.inUse = {.reported = L"b"};
            Send(VolumeReported{L"b", 0.3f, true});
            CHECK(!audio().dragging);
            send(WM_MOUSEMOVE, volume, 0.90f);
            if (released) send(WM_LBUTTONUP, volume, 0.90f);
            else OverlayWndProc(g_testWindow, WM_CAPTURECHANGED, 0, 0);
            CHECK(audio().level.Shown() == 0.3f && audio().muted.Shown() && !audio().dragging);
            StateStore::app.audio.Edit() = before;
            PublishState();
        }
    }
    const auto items = [](bool input) {
        StateStore::published = std::make_shared<AppState>(StateStore::app);
        return Devices::SoundItems(input);
    };
    MenuItems menu = items(false);
    CHECK(menu.size() == 7 && menu[0].checked && !menu[1].checked && menu[5].line && menu[6].label == L"Mute");
    CHECK(Devices::DeviceItems(false).size() == 5 && Devices::DeviceItems(false)[0].checked);   // the speaker button's
    menu[1].run();
    CHECK(audio().outputs.Name() == L"Headset" && items(false)[1].checked && !items(false)[0].checked);
    StateStore::app.audio.Edit().outputs.inUse = {.reported = L"b"};
    StateStore::app.audio.Edit().levelOf = L"b";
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
// The mouse's back button leaves a page the way its arrow does. Elsewhere, and under an alert, it does nothing.
void TheMousesBackButtonLeavesAPage() {
    const auto back = [](int button = XBUTTON1) {
        OverlayWndProc(g_testWindow, WM_XBUTTONDOWN, MAKEWPARAM(0, button), 0);
        OverlayWndProc(g_testWindow, WM_XBUTTONUP, MAKEWPARAM(0, button), 0);
    };
    g_store.view.open = true;
    g_onIsland.kinds = {IslandKind::Idle};
    GoToTab(Tab::Control);
    Tools::OpenEditor(0);
    Tools::OpenWhen(false);
    back(XBUTTON2);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kWhen);
    g_onIsland.kinds = {IslandKind::ToolAlert};
    back();
    CHECK(Tools::g_ui.page == Tools::ToolPage::kWhen);
    g_onIsland.kinds = {IslandKind::Idle};
    for (const int page : {Tools::ToolPage::kReminders, Tools::ToolPage::kGrid, Tools::ToolPage::kGrid}) {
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
    OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, at(0.25f));
    ++app.media.Edit().run, app.media.Edit().positionTicks = 0, PublishState();   // it begins while the timeline is in hand
    OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, at(0.25f));
    CHECK(seconds() == 0.0);
    // The same with only one report of it so far, which still has to be confirmed and changes nothing that shows.
    const auto report = [&](int64_t position, int64_t stamp) {
        Media::Polled poll{.media = *app.media, .hasTimeline = true, .rawPosition = position, .stamp = stamp, .tick = static_cast<int64_t>(GetTickCount64())};
        poll.media.playing.reported = true, poll.media.positionTicks = position;
        ApplyAll({std::move(poll)});
    };
    report(1990000000, 1);
    OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, at(0.25f));
    report(5000000, 2);
    CHECK(app.report.pendingSeek >= 0 && CurrentState()->report.pendingSeek < 0);
    OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, at(0.25f));
    CHECK(seconds() == 199.0);
    app.report.pendingSeek = -1;
    app.media.Edit().playing = {}, app.media.Edit().positionTicks = 1500000000, PublishState();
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
