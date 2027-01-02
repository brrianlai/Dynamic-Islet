// Alerts: answering them, flicking them away, and how one hands over to the next.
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
// The timer's page, where it is ready to start again, or the reminder in its list.
void AClickBesideTheButtonsOpensThePage() {
    const Tools::State before = *StateStore::app.tools;
    const auto kept = g_publishedSettings;
    for (const bool tab : {false, true}) {
        Settings settings = g_testSettings;
        settings.controlCenter = tab;
        g_publishedSettings = std::make_shared<Settings>(settings);
        for (const bool timer : {false, true}) {
            ToolsNow() = {};
            ToolsNow().reminders = {{.id = 7, .dueUnix = UnixNowSeconds() - 1, .message = L"Call the bank", .firing = true}};
            ToolsNow().alerts = {{.timer = timer, .reminderId = timer ? 0 : 7, .title = L"Up", .message = L"Call the bank", .id = 1, .length = Tools::ToolMs(60000), .endedAt = Tools::ToolClock::now()}};
            PublishState(), ShowNow(settings);
            g_store.hits.regions.clear();
            GoToTab(Tab::Clock);
            g_store.view.clickExpanded = false;
            for (const UINT what : {WM_LBUTTONDOWN, WM_LBUTTONUP}) OverlayWndProc(g_testWindow, what, 0, MAKELPARAM(100, 60));
            CHECK(ToolsNow().alerts.empty() == tab && g_store.view.clickExpanded == tab);
            if (!tab) continue;
            CHECK(CurrentTab(settings) == Tab::Control && Tools::g_ui.page == (timer ? Tools::ToolPage::kTimer : Tools::ToolPage::kReminders));
            CHECK(ToolsNow().reminders.size() == 1 && ToolsNow().reminders[0].firing == timer);
            LeavePage(settings);
        }
    }
    g_store.view.clickExpanded = false;
    g_store.view.openUntil = 0.0;
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    Tools::g_ui.found = {};
    g_store.tabs.backTo = -1;
    StateStore::app.tools.Edit() = before;
    g_publishedSettings = kept;
    PublishState(), ShowNow(*g_publishedSettings);
}
// A button answers the alert it was pressed on. Another one can take its place while it is held, for however long, and
// a double click isn't for the next one.
void AnAlertsButtonAnswersThatAlert() {
    AppState state;
    const PillContext c{*g_testRenderer, state, g_testSettings, g_testNow};
    const auto draw = [&] {   // until it has faded in
        state.tools = StateStore::app.tools;
        for (int i = 0; i < 10; ++i) Draw(state, ActivityForKind(IslandKind::ToolAlert, c), std::nullopt);
    };
    const auto left = [] { return ToolsNow().alerts.size(); };
    const Tools::State before = *StateStore::app.tools;
    for (const int button : {Tools::ToolHit::kAlertSnooze, Tools::ToolHit::kAlertDismiss}) {
        for (const double wait : {10.0, 0.0}) {   // let go of right after the other one came, and later
            ToolsNow() = {};
            ToolsNow().reminders = {{.id = 1, .dueUnix = UnixNowSeconds() - 1, .message = L"Call the bank"}};
            CHECK(Tools::PollTools(g_testSettings));
            draw();
            const HitRegion* at = RegionOf(g_store.hits.regions, Spot{HitKind::Tool, button});
            CHECK(at);
            if (!at) continue;
            const LPARAM where = MAKELPARAM(static_cast<int>((at->l + at->r) * 0.5f), static_cast<int>((at->t + at->b) * 0.5f));
            OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, where);
            Tools::StartTimer(Tools::ToolMs(0), L"");
            CHECK(Tools::PollTools(g_testSettings) && ToolsNow().alerts.front().timer);
            draw();
            ToolsNow().answerableAt = NowSeconds() + wait;
            OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, where);
            CHECK(left() == 2);
            ToolsNow().answerableAt = 0.0;
            CHECK(Click(button) && left() == 1);
            CHECK(ToolsNow().answerableAt > NowSeconds());
            draw();
            ToolsNow().answerableAt = NowSeconds() + 10.0;
            CHECK(Click(button) && left() == 1);
            ToolsNow().answerableAt = 0.0;
            CHECK(Click(button) && left() == 0);
        }
    }
    StateStore::app.tools.Edit() = before;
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
        Send(Alerts::BatteryAlertRaised{.kind = Alerts::BatteryAlertKind::BatteryLow, .title = L"9% Battery", .percent = 9});
        StateStore::app.alerts.Edit().batteryAlert.changedAt -= 1.0, PublishState(), ShowNow(settings);
        CHECK(g_onIsland.kinds.front() == IslandKind::Battery);
        drag(0, away);
        CHECK(!StateStore::app.alerts->batteryAlert.active);
        Send(Alerts::LockKeyPressed{true});
        ShowNow(settings);
        drag(0, away);
        CHECK(!StateStore::app.alerts->lockKey.active);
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

// Low power mode often comes on together with the low battery alert. Whichever is first, there is one alert that says both.
void LowPowerModeAndALowBatteryAreOneAlert() {
    using Alerts::BatteryAlertKind;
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
    CHECK(StateStore::app.alerts->batteryAlert.kind == BatteryAlertKind::BatteryLow && StateStore::app.alerts->batteryAlert.title == L"20% Battery");
    const double since = StateStore::app.alerts->batteryAlert.changedAt;
    at(20, true);                                     // the same alert, turned yellow
    CHECK(StateStore::app.alerts->batteryAlert.kind == BatteryAlertKind::LowPower && StateStore::app.alerts->batteryAlert.changedAt == since);
    CHECK(StateStore::app.alerts->batteryAlert.title == L"20% Battery" && StateStore::app.alerts->batteryAlert.detail == L"Low power mode on");
    start();
    at(20, true);                                     // both at once
    CHECK(StateStore::app.alerts->batteryAlert.kind == BatteryAlertKind::LowPower && StateStore::app.alerts->batteryAlert.title == L"20% Battery");
    start();
    at(47, true);                                     // turned on by hand
    CHECK(StateStore::app.alerts->batteryAlert.active && StateStore::app.alerts->batteryAlert.title == L"47% Battery");
    Send(Alerts::AlertsDismissed{});
    at(46, true);
    CHECK(!StateStore::app.alerts->batteryAlert.active);    // once
    at(46, false);
    CHECK(!StateStore::app.alerts->batteryAlert.active);    // turning it off says nothing
    CHECK(StateStore::app.alerts->battery.percent == 46 && !StateStore::app.alerts->battery.saver);
    Battery::known = {};
    at(18, true);                                     // on since before the island was
    CHECK(!StateStore::app.alerts->batteryAlert.active);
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
    CHECK(!StateStore::app.alerts->batteryAlert.active);
    told(0);
    CHECK(!StateStore::app.alerts->batteryAlert.active);
    told(1);
    CHECK(StateStore::app.alerts->batteryAlert.active && StateStore::app.alerts->batteryAlert.title == L"Low power mode" && StateStore::app.alerts->battery.percent == -1);
    Send(Alerts::AlertsDismissed{});
    told(0);
    Battery::known = {};
    ApplyEvents();
}

// With Windows' animations off, a lock key's icon still fills and empties, but stays where it is.
void ALockKeyStaysPutWithAnimationsOff() {
    for (const bool reduced : {false, true}) {
        g_reduceMotion = reduced;
        AppState state;
        const PillContext c{*g_testRenderer, state, g_testSettings, g_testNow};
        state.alerts.Edit().lockKey = {true, false, g_testNow, 1e9, Alerts::LockKey::Num};
        Draw(state, ActivityForKind(IslandKind::LockKey, c), {});
        state.alerts.Edit().lockKey.on = true;
        Draw(state, ActivityForKind(IslandKind::LockKey, c), {});
        CHECK((g_testRenderer->alerts_.lockKeys_[1].hop == 0.0f) == reduced);
    }
    g_reduceMotion = false;
}
void UsbDevicesHaveOnePill() {
    CHECK(Alerts::UsbWatch::Say({L"Card Reader"}) == L"Card Reader");
    CHECK(Alerts::UsbWatch::Say({L"Headset", L"Headset"}) == L"Headset");   // several parts, one thing
    CHECK(Alerts::UsbWatch::Say({L"Keyboard", L"Mouse", L"Mouse"}) == L"2 USB devices");
    CHECK(Alerts::UsbWatch::Say({L"", L""}).empty());                       // the hubs inside the PC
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
// Another message from the same app takes the place of the one that is up. The old words fade out before the new ones come.
void AnotherMessageFadesIn() {
    AppState state;
    Reducer::Apply(state, Alerts::NotificationsArrived{{{.active = true, .app = L"Mail", .aumid = L"Mail.App", .title = L"Alex", .body = L"See you at six?"}}}, g_testNow);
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
    Reducer::Apply(state, Alerts::NotificationsArrived{{{.active = true, .app = L"Mail", .aumid = L"Mail.App", .title = L"Kim", .body = L"The report is done"}}}, g_testNow);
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
    const Activity open = ActivityForKind(IslandKind::Idle, c, false, true), closed = ActivityForKind(IslandKind::Idle, c), caps = ActivityForKind(IslandKind::LockKey, c);
    GoToTab(Tab::Clock);
    FrameChange change;
    const auto frame = [&](const Activity& what, float width, float height) {
        g_testNow += 1.0 / 60.0;
        g_testRenderer->Render(state, g_testSettings, what, std::nullopt, 0.0f, width, height, false, false, g_testNow);
        return change.Step();
    };
    for (int i = 0; i < 60; ++i) frame(open, open.width, open.height);
    for (int i = 0; i < 4; ++i) frame(closed, 300.0f, 140.0f);
    Reducer::Apply(state, Alerts::LockKeyPressed{true}, g_testNow);
    CHECK(frame(caps, 300.0f, 140.0f) < 60.0f && g_testRenderer->mainLook_.prevSize.height > 100.0f);
}
// With music that was paused for long, the island opens from an alert to the clock and, a frame later, to the player, which
// looks the same. The alert goes on fading out all the while, whether it was pointed at or dismissed.
void AnAlertFadesOutBeforeAnIdlePlayer() {
    GoToTab(Tab::Clock);
    Media::g_ui.idle = true;
    for (const bool dismissed : {false, true}) {
        const IslandKind alert = dismissed ? IslandKind::Notification : IslandKind::LockKey;
        AppState state;
        state.media.Edit().available = true, state.media.Edit().title = L"Song";
        const auto show = [&](IslandKind kind) {
            const Activity main = ActivityForKind(kind, {*g_testRenderer, state, g_testSettings, g_testNow += 1.0 / 60.0});
            g_testRenderer->Render(state, g_testSettings, main, std::nullopt, 0.0f, main.width, main.height, false, false, g_testNow);
        };
        const auto& look = g_testRenderer->mainLook_;
        for (int i = 0; i < 120; ++i) show(i < 60 ? IslandKind::Media : IslandKind::Idle);   // the clock has taken over
        if (dismissed) Reducer::Apply(state, Alerts::NotificationsArrived{{{.active = true, .app = L"Mail", .aumid = L"Mail.App", .title = L"Alex", .body = L"See you at six?"}}}, g_testNow);
        else Reducer::Apply(state, Alerts::LockKeyPressed{true}, g_testNow);
        for (int i = 0; i < 60; ++i) show(alert);
        const D2D1_SIZE_F size = look.size;
        const auto opens = [&](IslandKind kind, float grown) {
            const PillContext c{*g_testRenderer, state, g_testSettings, g_testNow += 1.0 / 60.0};
            g_testRenderer->Render(state, g_testSettings, ActivityForKind(kind, c, false, true), std::nullopt, 0.0f, size.width + grown, size.height + grown, false, false, g_testNow);
        };
        FrameChange change;
        change.Step();
        if (dismissed) Reducer::Apply(state, Alerts::AlertsDismissed{}, g_testNow);
        opens(IslandKind::Idle, 0.0f);
        const double from = look.swapAt;
        const float alpha = look.prevAlpha;
        CHECK(from == g_testNow && look.prevKind == alert && look.leaving);
        change.Step();
        opens(IslandKind::Media, 0.0f);
        CHECK(look.kind == IslandKind::Media && look.swapAt == from && look.prevKind == alert && look.prevAlpha == alpha && look.leaving);
        float most = change.Step();
        for (int i = 0; i < 2; ++i) opens(IslandKind::Media, 0.0f), most = std::max(most, change.Step());
        if (most >= 20.0f) std::printf("    %.1f in one frame\n", most);
        CHECK(most < 20.0f);
        // Once it is over, nothing of it stays, and the same change back begins no other.
        for (int i = 0; i < 60; ++i) opens(IslandKind::Media, 3.0f * i);
        CHECK(!look.leaving);
        opens(IslandKind::Idle, 177.0f);
        CHECK(look.swapAt == from && !look.leaving);
    }
    Media::g_ui.idle = false;
}
// Opened from an alert and closed again soon after, with the alert still fading out or gone, the page fades into the closed
// island as always. Also from a charging alert, whose battery goes back to the closed island.
void ClosingSoonAfterAnAlertDoesNotHop() {
    GoToTab(Tab::Clock);
    Settings settings = g_testSettings;
    settings.batteryInPill = PillBattery::On, settings.batteryAlerts = true;
    for (const IslandKind alert : {IslandKind::LockKey, IslandKind::Battery}) {
        for (const IslandKind kind : {IslandKind::Idle, IslandKind::Media}) {
            Media::g_ui.idle = kind == IslandKind::Media;
            for (const int openFor : {15, 60}) {
                AppState state;
                state.alerts.Edit().battery = {.percent = 20, .plugged = true};
                state.media.Edit().available = Media::g_ui.idle, state.media.Edit().title = L"Song";
                FrameChange change;
                // Returns the most that changed from one frame to the next.
                const auto show = [&](IslandKind what, bool open, int frames, float width, float height) {
                    float most = 0.0f;
                    for (int i = 0; i < frames; ++i) {
                        const Activity main = ActivityForKind(what, {*g_testRenderer, state, settings, g_testNow += 1.0 / 60.0}, false, open);
                        g_testRenderer->Render(state, settings, main, std::nullopt, 0.0f, width, height, false, false, g_testNow);
                        most = std::max(most, change.Step());
                    }
                    return most;
                };
                show(kind, false, 90, 250.0f, 36.0f);
                Reducer::Apply(state, Alerts::LockKeyPressed{true}, g_testNow);
                state.alerts.Edit().batteryAlert = {true, Alerts::BatteryAlertKind::Charging, L"Charging", L"20%", 20, g_testNow, 1e9};
                show(alert, false, 60, 250.0f, 44.0f);
                show(kind, true, openFor, 380.0f, 184.0f);
                const float most = show(kind, false, 4, 380.0f, 184.0f);   // it is still as large
                if (most >= 60.0f) std::printf("    %.1f in one frame, open for %d\n", most, openFor);
                CHECK(most < 60.0f);
            }
        }
    }
    Media::g_ui.idle = false;
}
// The battery stays on the right while its alert comes and goes, also when that turns round on the way.
void TheBatteryStaysForItsAlert() {
    using Alerts::BatteryAlertKind;
    Settings settings = g_testSettings;
    settings.batteryInPill = PillBattery::On;
    settings.batteryAlerts = true;
    settings.weather = settings.media = false;
    for (const BatteryAlertKind kind : {BatteryAlertKind::Charging, BatteryAlertKind::BatteryLow, BatteryAlertKind::LowPower}) {
        AppState state;
        state.alerts.Edit().battery = {.percent = 20};
        IslandSprings springs;
        FrameChange change;
        int least = 0;
		const auto play = [&](const char* what, bool alert, int frames) {
			least = 1 << 30;
			float most = 0.0f;
            for (int i = 0; i < frames; ++i) {
                g_testNow += 1.0 / 60.0;
                const Activity main = ActivityForKind(alert ? IslandKind::Battery : IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow});
                springs.Aim({main.width, main.height}, std::nullopt, 1.0f);
                springs.Step(1.0f / 60.0f);
                g_testRenderer->Render(state, settings, main, std::nullopt, 0.0f, springs.Size().width, springs.Size().height, false, false, g_testNow);
                least = std::min(least, LitOnTheRight());
                most = std::max(most, change.Step());
            }
			if (most >= 560.0f) ++g_failures, std::printf("  FAILED the battery's alert %d %s: %.0f in one frame\n", static_cast<int>(kind), what, most);
        };
		play("before it", false, 60);
		play("at rest", false, 5);
        CHECK(least > 40);
        const int rest = least;
        state.alerts.Edit().battery = {.percent = 20, .plugged = kind == BatteryAlertKind::Charging, .saver = kind == BatteryAlertKind::LowPower};
        state.alerts.Edit().batteryAlert = {true, kind, kind == BatteryAlertKind::Charging ? L"Charging" : L"20% Battery", kind == BatteryAlertKind::Charging ? L"20%" : L"Low power mode on", 20, g_testNow, 1e9};
		play("comes", true, 60);
        CHECK(least > rest / (kind == BatteryAlertKind::Charging ? 2 : 3));   // the large ones say the figure on the left
        CHECK(!g_testRenderer->mainLook_.handover);   // it has arrived
		play("goes", false, 60);
        CHECK(least > rest / (kind == BatteryAlertKind::Charging ? 2 : 3));   // the large ones say the figure on the left
        CHECK(!g_testRenderer->mainLook_.handover && !g_testRenderer->mainLook_.leaving);
		play("comes again", true, 6);
		play("goes half way there", false, 60);   // answered before it was there
        CHECK(least > rest / (kind == BatteryAlertKind::Charging ? 2 : 3));   // the large ones say the figure on the left
        CHECK(!g_testRenderer->mainLook_.handover);
    }
}
// The testing build's battery that isn't there: Windows' answer is made up, and the real alerts follow from it.
void ThePretendBatteryRaisesTheRealAlerts() {
    using Alerts::BatteryAlertKind;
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
    CHECK(alerts().batteryAlert.active && alerts().batteryAlert.kind == BatteryAlertKind::Charging && alerts().battery.percent == 64 && alerts().battery.plugged);
    look(100.0 + 4 * PretendBattery::kEach);
    CHECK(alerts().battery.percent == 68);
    look(100.0 + 50 * PretendBattery::kEach);
    CHECK(alerts().batteryAlert.kind == BatteryAlertKind::Charged && alerts().battery.percent == 100);
    PretendTo({.on = true, .percent = 22}, 500.0);
    look(500.0);
    Send(Alerts::AlertsDismissed{});
    look(500.0 + 2 * PretendBattery::kEach);
    CHECK(alerts().batteryAlert.active && alerts().batteryAlert.kind == BatteryAlertKind::BatteryLow && alerts().battery.percent == 20 && !alerts().battery.plugged);
    PretendTo({.on = true, .saver = true}, 500.0 + 2 * PretendBattery::kEach);
    look(500.0 + 2 * PretendBattery::kEach);
    CHECK(alerts().batteryAlert.kind == BatteryAlertKind::LowPower && alerts().battery.saver && alerts().battery.percent == 20);
    // The test menu's own low power alert stays through the next readings, also with a pretend battery that had it off.
    PretendTo({.on = true, .percent = 64}, 520.0);
    look(520.0);
    Send(Alerts::AlertsDismissed{});
    TryLowPower(520.0);
    look(520.0);
    look(520.0 + PretendBattery::kEach);
    CHECK(alerts().batteryAlert.active && alerts().batteryAlert.kind == BatteryAlertKind::LowPower && alerts().battery.percent == 63);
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
    static constexpr auto battery = [](AppState& s, BatteryAlertKind kind, const wchar_t* title, const wchar_t* detail, int percent) {
        Reducer::Apply(s, BatteryAlertRaised{kind, title, detail, percent}, g_testNow);
    };
    static constexpr auto tool = [](AppState& s, bool timer) {
        Reducer::Apply(s, Tools::Happened{Tools::AlertTried{timer}, {Tools::ToolClock::now(), UnixNowSeconds(), g_testNow}}, g_testNow);
    };
    static const Kind kinds[] = {
        {"timer", [](AppState& s) { tool(s, true); }},
        {"reminder", [](AppState& s) { tool(s, false); }},
        {"caps", [](AppState& s) { Reducer::Apply(s, LockKeyPressed{true}, g_testNow); }},
        {"output", [](AppState& s) { Reducer::Apply(s, OutputChanged{L"Living room speakers"}, g_testNow); }},
        {"battery", [](AppState& s) { battery(s, BatteryAlertKind::BatteryLow, L"Low battery", L"20% left", 20); }},
        {"charging", [](AppState& s) { battery(s, BatteryAlertKind::Charging, L"Charging", L"64%", 64); }},
        {"bluetooth", [](AppState& s) { Reducer::Apply(s, StatusRaised{StatusKind::Bluetooth, L"Connected", L"Headphones"}, g_testNow); }},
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
            // The widest one sliding out is 519 in a frame, and a two-line alert fades out with 194 in its second. Swapped at once it would be 1687, in the first two.
            if (most < 560.0f && (!music || start < 240.0f)) return;
            ++g_failures;
            std::printf("  FAILED %.0f in one frame (%d)  %s%s%s, %s %s\n", most, at, music ? "music, " : "", stopwatch ? "stopwatch, " : "", first ? first->name : "", second.name, what);
        };
        play(0.5, nullptr);
        if (first) first->raise(state), play(0.6, nullptr);
        second.raise(state);
        play(0.6, "comes");
        // Whatever is up is answered or has had its time.
        state.alerts.Edit().lockKey.expiresAt = state.alerts.Edit().output.expiresAt = state.alerts.Edit().status.expiresAt = state.alerts.Edit().notification.expiresAt = g_testNow;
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

// A device's alert has its name over what happened, and is as wide as the longer of the two, within reason. The modes stay on one line.
void DeviceAlertsHaveTwoLines() {
    using namespace Alerts;
    AppState state;
    const auto size = [&](IslandKind kind) {
        const Activity alert = ActivityForKind(kind, {*g_testRenderer, state, g_testSettings, g_testNow});
        return D2D1::SizeF(alert.width, alert.height);
    };
    const auto device = [&](StatusKind kind, const wchar_t* what, const wchar_t* name) {
        state.alerts.Edit().status = {.active = true, .kind = kind, .title = what, .detail = name};
        return size(IslandKind::Status);
    };
    const wchar_t* longName = L"Somebody's Wireless Noise Canceling Headphones";
    const auto output = [&](const wchar_t* name) {
        state.alerts.Edit().output = {.active = true, .name = name};
        return size(IslandKind::Output);
    };
    for (const D2D1_SIZE_F shortest : {device(StatusKind::Bluetooth, L"Connected", L"T7"), device(StatusKind::Usb, L"Connected", L"T7"), output(L"T7")}) {
        CHECK(shortest.height == Banner::kHeight && shortest.width == DeviceWords::kLeastWidth);
    }
    const float middling = output(L"Living room speakers (USB)").width;
    CHECK(middling > DeviceWords::kLeastWidth && middling < Banner::kMostWidth);
    CHECK(output(longName).width == Banner::kMostWidth && device(StatusKind::Bluetooth, L"Connected", longName).width == Banner::kMostWidth);
    CHECK(device(StatusKind::Usb, longName, L"T7").width == Banner::kMostWidth);   // the second line counts as well
    CHECK(device(StatusKind::Airplane, L"Airplane mode", L"").height == kPillHeight);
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
    const MenuItems menu = ContextMenuItems(*CurrentSettings(), {});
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
    const auto hand = [&](Alerts::BatteryAlertKind kind) {
        StateStore::app.alerts.Edit() = {};
        Send(Alerts::BatteryAlertRaised{kind, L"", L"", 20});
        ShowNow(settings);
        return PillTakesClicks(20, settings);
    };
    CHECK(hand(Alerts::BatteryAlertKind::BatteryLow) && !hand(Alerts::BatteryAlertKind::Charging));
    StateStore::app.alerts.Edit() = {};
    Send(Alerts::AlertsDismissed{});
    CHECK(!PillTakesClicks(20, settings));
    ShowNow(settings);
    CHECK(!PillTakesClicks(20, settings));
    settings.batteryAlerts = false;
    g_publishedSettings = std::make_shared<Settings>(settings);
    CHECK(!labeled(TestAlertItems(*CurrentSettings()), L"Low battery")->enabled);
    Tools::g_ui.holdClosed = false;
    g_publishedSettings = before;
}

// Looking for the app of a notification and starting it is work for the background, so the click itself changes no window.
void OpeningAnAppIsLeftToTheBackground() {
    const HWND app = CreateWindowExW(0, L"IslandTest", L"App", WS_OVERLAPPEDWINDOW, 0, 0, 200, 100, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    ShowWindow(app, SW_SHOWMINNOACTIVE);
    const std::wstring name = ProgramName(ProgramPath(app));
    CHECK(IsIconic(app) && Alerts::FindNotificationApp(L"", name).hwnd == app);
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
    CHECK(!BringToFront(app));   // so its notification would stay in Windows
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
    const auto action = [] {
        const MenuItems items = ContextMenuItems(*CurrentSettings(), {}, g_onIsland.alert);
        const auto row = std::ranges::find(items, L"Dismiss alert", &MenuItem::label);
        return row == items.end() ? std::function<void()>{} : row->run;
    };
    Send(Alerts::AlertsDismissed{});
    ShowNow(g_testSettings);
    CHECK(!action());
    Send(Alerts::OutputChanged{L"Headset"});
    ShowNow(g_testSettings);
    const auto oldMenu = action();
    CHECK(oldMenu);
    Send(Alerts::AlertsDismissed{});
    ShowNow(g_testSettings);
    CHECK(!action());
    Send(Alerts::NotificationsArrived{{{.active = true, .app = L"Mail", .windowsIds = {{17}}}}});
    if (oldMenu) oldMenu();
    ApplyEvents();
    CHECK(CurrentState()->alerts->notification.active);
    for (auto kind : {Alerts::BatteryAlertKind::BatteryLow, Alerts::BatteryAlertKind::LowPower}) {
        Send(Alerts::BatteryAlertRaised{.kind = kind, .percent = 10});
        ShowNow(g_testSettings);
        CHECK(g_onIsland.kinds.front() == IslandKind::Battery);
        if (const auto dismiss = action()) dismiss();
        ApplyEvents();
        CHECK(!CurrentState()->alerts->batteryAlert.active);
        CHECK((CurrentState()->alerts->notification.windowsIds == std::vector<Alerts::WindowsId>{{17}}));
    }
    Send(Alerts::AlertsDismissed{});
    ShowNow(g_testSettings);
    CHECK(!action());
}
// Following Do Not Disturb can be turned on while it is on: what shows and waits goes then as well.
void QuietStartsWithTheSettingToo() {
    const auto cleared = [](bool respects, bool dnd) {
        Settings now = g_testSettings, before = now;
        before.notificationRespectDnD = false, now.notificationRespectDnD = respects, now.notificationBanners = true;
        g_isDnDActive = dnd;
        TakePosted();
        TellWhatChanged(before, now);
        return std::ranges::any_of(TakePosted(), [](const StateEvent& event) { return std::holds_alternative<Alerts::NotificationsCleared>(event); });
    };
    CHECK(cleared(true, true) && !cleared(true, false) && !cleared(false, true));
    g_isDnDActive = false;
}
