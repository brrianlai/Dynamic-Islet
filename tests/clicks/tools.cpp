// Timers, the stopwatch, reminders, and the calendar.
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

// A row is its reminder, also when the list has changed since it was drawn or pressed.
void ARowIsTheReminderItShowed() {
    using namespace Tools::ToolHit;
    AppState state;
    const Tools::State before = *StateStore::app.tools;
    const auto kept = g_publishedSettings;
    Settings settings = g_testSettings;
    settings.controlCenter = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const auto was = g_store.hits.page;
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
    const auto draw = [&] { for (int i = 0; i < 12; ++i) Draw(state, open, std::nullopt); };
    const auto show = [&](Tab tab) {
        ToolsNow().reminders.clear();
        for (int i = 1; i <= 3; ++i) ToolsNow().reminders.push_back({.id = i, .dueUnix = UnixNowSeconds() + 86400 * i, .message = L"One"});
        GoToTab(tab);
        Tools::g_ui.page = tab == Tab::Control ? Tools::ToolPage::kReminders : Tools::ToolPage::kGrid;
        Tools::g_ui.found = {};
        draw();
    };
    const auto firstGoes = [] { std::erase_if(ToolsNow().reminders, [](const Tools::Reminder& r) { return r.id == 1; }); };
    const auto ticked = [] { return std::ranges::count_if(ToolsNow().reminders, [](const Tools::Reminder& r) { return r.tickedAt > 0.0; }); };
    const auto region = [](int id) {
        const HitRegion* at = RegionOf(g_store.hits.regions, Spot{HitKind::Tool, id});
        CHECK(at);
        return at ? *at : HitRegion{};
    };
    const auto where = [](const HitRegion& r) { return MAKELPARAM(static_cast<int>((r.l + r.r) * 0.5f), static_cast<int>((r.t + r.b) * 0.5f)); };
    for (const Tab tab : {Tab::Control, Tab::Calendar}) {
        const int row = tab == Tab::Control ? kReminderFirst : kUpcoming;
        for (const int id : {row + 1, kReminderTick + 1}) {
            // Pressed, and another one is there by the release.
            show(tab);
            const LPARAM at = where(region(id));
            OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, at);
            firstGoes();
            draw();
            OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, at);
            CHECK(ticked() == 0 && CurrentTab(settings) == tab && Tools::g_ui.page != Tools::ToolPage::kReminderForm);
            // Released over the one that was pressed, on its way up to the row before: it is still that one's click.
            show(tab);
            HitRegion pressed = region(id);
            OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, where(pressed));
            firstGoes();
            Draw(state, open, std::nullopt);
            pressed = region(id - 1);
            CHECK(pressed.item == 2);
            OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, where(pressed));
            CHECK(id == kReminderTick + 1 ? ticked() == 1 : tab == Tab::Control ? Tools::g_form.reminderId == 2 : Tools::g_ui.found.id == 2);
            if (Tools::g_ui.page == Tools::ToolPage::kReminderForm) Tools::CloseForm();
            // Not drawn again yet: it is the one that still shows there.
            show(tab);
            firstGoes();
            CHECK(Click(id));
            if (id == kReminderTick + 1) CHECK(ToolsNow().reminders[0].tickedAt > 0.0 && ToolsNow().reminders[1].tickedAt == 0.0);
            else if (tab == Tab::Control) CHECK(Tools::g_ui.page == Tools::ToolPage::kReminderForm && Tools::g_form.reminderId == 2);
            else CHECK(Tools::g_ui.found.id == 2);
            if (Tools::g_ui.page == Tools::ToolPage::kReminderForm) Tools::CloseForm();
            // The same for the menu.
            show(tab);
            const HitRegion on = region(id);
            firstGoes();
            const MenuItems items = ContextMenuItems(*CurrentSettings(), MenuUnder(on, 10, settings));
            const auto clear = std::ranges::find(items, L"Clear reminder", &MenuItem::label);
            CHECK(clear != items.end());
            if (clear != items.end()) clear->run();
            CHECK(ToolsNow().reminders[0].removed && !ToolsNow().reminders[1].removed);
        }
    }
    // One that is gone does nothing.
    show(Tab::Control);
    firstGoes();
    CHECK(Click(kReminderFirst) && Click(kReminderTick) && ticked() == 0 && Tools::g_ui.page == Tools::ToolPage::kReminders);
    // Nor does its menu offer to clear the others.
    for (const int id : {kReminderFirst, kReminderTick}) CHECK(Tools::ToolItems(Tools::ToolAt(region(id), 10), settings).empty());
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    Tools::g_ui.found = {};
    StateStore::app.tools.Edit() = before;
    g_store.view.clickExpanded = false, g_store.view.openUntil = 0.0;
    g_store.hits.page = was;
    g_publishedSettings = kept;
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
    for (int i = 0; i < 6; ++i) w.hours[i] = {.minutes = 720 + 180 * i, .code = 113, .temp = {13.0f}, .chanceRain = 10, .chanceSnow = 0, .precipMm = 0.0, .windKmph = 15.0 + i, .gustKmph = 25.0,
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
// A long list on the reminders page keeps the wheel there, not on the calendar.
void TheWheelLeavesTheCalendar() {
    Tools::g_ui.reminderScroll.Lay(400.0f, 100.0f);
    GoToTab(Tab::Control);
    CHECK(Tools::ListUnder(Tools::ToolHit::kReminderTick) != nullptr);
    GoToTab(Tab::Calendar);
    CHECK(Tools::ListUnder(Tools::ToolHit::kReminderTick) == nullptr);
    Tools::g_ui.reminderScroll = {};
}

// A reminder beside the calendar leads to their page, and Back returns from there.
void BackReturnsToTheCalendar() {
    GoToTab(Tab::Calendar);
    Tools::RunToolHit(Tools::ToolHit::kUpcoming, *CurrentSettings());
    CHECK(g_store.tabs.current == static_cast<int>(Tab::Control) && Tools::g_ui.page == Tools::ToolPage::kReminders);
    Tools::GoBack();
    CHECK(g_store.tabs.current == static_cast<int>(Tab::Calendar));
    Tools::SettleLeftPage();
    CHECK(Tools::g_ui.page == Tools::ToolPage::kGrid);
    // Also after changing one there, or a new one.
    for (const int id : {0, 1}) {
        const std::vector<Tools::Reminder> kept = std::exchange(ToolsNow().reminders, {{1, UnixNowSeconds() + 86400, L"One"}});
        Tools::RunToolHit(Tools::ToolHit::kUpcoming, *CurrentSettings());
        const bool opened = std::exchange(g_store.view.open, true);
        const MenuItems items = Tools::ToolItems({id ? Tools::ToolHere::What::Reminder : Tools::ToolHere::What::Reminders, id}, *CurrentSettings());
        CHECK(!items.empty() && items[0].label == (id ? L"Edit reminder" : L"New reminder"));
        if (!items.empty()) items[0].run();
        CHECK(Tools::g_ui.page == Tools::ToolPage::kReminderForm);
        Tools::CloseForm();
        CHECK(Tools::g_ui.page == Tools::ToolPage::kReminders);
        Tools::GoBack();
        CHECK(g_store.tabs.current == static_cast<int>(Tab::Calendar));
        Tools::SettleLeftPage();
        g_store.view.open = opened;
        g_store.view.clickExpanded = false, g_store.view.openUntil = 0.0;
        GoToTab(Tab::Calendar);
        Tools::g_ui.page = Tools::ToolPage::kGrid;
        ToolsNow().reminders = kept;
    }
    // Gone elsewhere meanwhile, Back only leaves the page.
    Tools::RunToolHit(Tools::ToolHit::kUpcoming, *CurrentSettings());
    GoToTab(Tab::Control);
    Tools::GoBack();
    CHECK(g_store.tabs.current == static_cast<int>(Tab::Control) && Tools::g_ui.page == Tools::ToolPage::kGrid);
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

// What arrives rises into place, and what leaves drops. Down is positive.
void TextRollsUpInAndDownOut() {
    const TextTurn turn = TextTurn::At(0.1f, 12.0f);
    CHECK(g_reduceMotion || (turn.goneDy > 0.0f && turn.dy > 0.0f));
}

// A new timer's end rolls in by itself: not after "Paused", which the last one was cancelled on.
void ANewTimersEndRollsIn() {
    AppState state;
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kTimer;
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    const auto draw = [&] {
        for (int i = 0; i < 60; ++i) g_testNow += 0.02, Draw(state, open, std::nullopt);
    };
    for (int time = 0; time < 2; ++time) {
        draw();
        Tools::StartTimer(Tools::ToolMs(600000), L"");
        g_testNow += 0.02, Draw(state, open, std::nullopt);
        const auto from = g_testRenderer->tools_.timer_.EndRollingFrom();
        CHECK(from && from->empty());
        draw();
        Tools::ToggleTimer();
        draw();
        Tools::ResetTimer();
    }
    Tools::g_ui.page = Tools::ToolPage::kGrid;
}

// Ticking a reminder off rolls its "in 5 min" out, and undoing that rolls it back in.
void ATickedRemindersWaitRollsOut() {
    AppState state;
    const auto kept = ToolsNow().reminders;
    ToolsNow().reminders = {{1, UnixNowSeconds() + 300, L"One"}};
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kReminders;
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    const auto draw = [&](int frames) {
        state.tools = StateStore::app.tools;
        for (int i = 0; i < frames; ++i) g_testNow += 0.02, Draw(state, open, std::nullopt);
    };
    draw(60);
    for (const bool ticked : {true, false}) {
        ToolsNow().reminders[0].tickedAt = ticked ? g_testNow : 0.0;
        draw(1);
        const auto from = g_testRenderer->tools_.reminders_.WaitRollingFrom(1);
        CHECK(from && from->empty() != ticked);
        draw(60);
    }
    ToolsNow().reminders = kept;
    Tools::g_ui.page = Tools::ToolPage::kGrid;
}

// The reminder that was clicked beside the calendar is lit on its page for a moment, and then no more.
void AReminderFoundFromTheCalendarLightsUp() {
    AppState state;
    const auto kept = ToolsNow().reminders;
    ToolsNow().reminders = {{1, UnixNowSeconds() + 3000, L"One"}};
    state.tools = StateStore::app.tools;
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kReminders;
    Tools::g_ui.found = {1};
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    g_testNow += 0.02, Draw(state, open, std::nullopt);
    CHECK(Tools::g_ui.found.id == 1 && Tools::g_ui.found.since >= 0.0);
    for (int i = 0; i < 120; ++i) g_testNow += 0.02, Draw(state, open, std::nullopt);
    CHECK(Tools::g_ui.found.id == 0);
    ToolsNow().reminders = kept;
    Tools::g_ui.page = Tools::ToolPage::kGrid;
}

// The end time is added up from two clocks: their jitter must not move it, but more time must.
void TheEndHoldsStill() {
    CHECK(Tools::TimerPage::SteadyEnd(60000, 59984) == 60000 && Tools::TimerPage::SteadyEnd(60000, 60016) == 60000);
    CHECK(Tools::TimerPage::SteadyEnd(60000, 120000) == 120000 && Tools::TimerPage::SteadyEnd(120000, 60000) == 60000);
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
        CHECK(note.text != L"Paused" && note.text != first && g_testNow - note.at > 0.3);
    }
    Tools::ToggleTimer();
    Draw(state, open, std::nullopt);
    CHECK(note.text == L"Paused" && g_testNow - note.at > 0.3);   // it rolls over, and does not fade
    Tools::ResetTimer();
    Tools::g_ui.page = Tools::ToolPage::kGrid;
}

void TheStopwatchHandGoesRoundInAMinute() {
    const auto hand = [](int ms) { return Tools::LiveView::SecondHand(Tools::ToolMs(ms)); };
    const bool was = g_reduceMotion.exchange(false);
    CHECK(hand(0) == 0.0f && std::fabs(hand(15500) - 15.5f / 60.0f) < 1e-5f && std::fabs(hand(90000) - 0.5f) < 1e-5f);
    g_reduceMotion = true;   // from second to second
    CHECK(std::fabs(hand(15500) - 0.25f) < 1e-5f);
    g_reduceMotion = was;
}
// Another window has the clipboard open. Nothing is written to it here, since it is this PC's own.
void CutKeepsWhatTheClipboardDoesNotTake() {
    using namespace Tools;
    const HWND before = g_hwnd;
    g_hwnd = g_testWindow;
    const HWND other = CreateWindowExW(0, L"IslandTest", L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    bool held = false;
    for (int i = 0; i < 100 && !held; ++i) if (!(held = OpenClipboard(other) != FALSE)) Sleep(20);
    CHECK(held);
    if (held) {
        OpenReminderForm(0, *CurrentSettings());
        g_form.message.Set(L"Call the bank");
        g_form.message.SelectAll();
        FormKeyDown('X', true, false);
        CHECK(g_form.message.text == L"Call the bank" && g_form.message.HasSelection());
        FocusField(ToolHit::kFieldHours);
        g_form.hours.Set(L"7");
        FormKeyDown('X', true, false);
        CHECK(g_form.hours.text == L"7");
        CloseClipboard();
        ResetForm(ToolPage::kGrid);
    }
    DestroyWindow(other);
    g_hwnd = before;
}
// Windhawk may not be able to keep them right now. The newest list is saved once it can.
void RemindersAreSavedInTheEnd() {
    const auto fails = [](bool on) { std::lock_guard lock(g_storedMutex); g_storageFails = on; };
    const auto saved = [] { std::lock_guard lock(g_storedMutex); return g_stored[L"Reminders"]; };
    const auto save = [](const wchar_t* message) { RunEffect(Tools::SaveReminders{{{.id = 1, .dueUnix = 1767225600, .message = message}}}); };
    const auto refuse = wil::scope_exit([was = std::exchange(Tasks::refuseWork, false)] { Tasks::refuseWork = was; });
    save(L"first");
    CHECK(saved().contains(L"first"));
    fails(true);
    save(L"second"), save(L"third");
    CHECK(saved().contains(L"first"));
    fails(false);
    for (int i = 0; i < 400 && !saved().contains(L"third"); ++i) Sleep(10);
    CHECK(saved().contains(L"third"));
    RunEffect(Tools::SaveReminders{});
    CHECK(saved().empty());
}
