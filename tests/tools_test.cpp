// Tests for the timer and reminder forms, the tab memory, the pill pair and the sound volume (see build/build.py --test).
void OpenMenu(POINT, const Settings&, MenuBuild, std::function<void()>) {}   // the window it opens isn't in this test
// The timer, stopwatch and reminders are in the state the clicks change.
Tools::State& ToolsNow() { return StateStore::app.tools.Edit(); }

void Type(const wchar_t* text) { for (; *text; ++text) Tools::FormChar(*text); }

// The light is on the name only when Tab went there. What the pointer rests on doesn't light up as the keys leave it.
void TabLightsTheName() {
    using namespace Tools;
    OpenReminderForm(0, *CurrentSettings());
    CHECK(g_form.focus == ToolHit::kFieldMessage && !g_form.tabbed);
    g_store.pointer.hovered = Spot{HitKind::Tool, ToolHit::kFieldMessage};
    FocusNextField(1);
    CHECK(g_form.focus != ToolHit::kFieldMessage && g_store.pointer.hovered.Value() == Spot{});
    FocusNextField(-1);
    CHECK(g_form.focus == ToolHit::kFieldMessage && g_form.tabbed);
    FocusField(ToolHit::kFieldMessage);   // clicked
    CHECK(!g_form.tabbed);
    ResetForm(), g_ui.page = ToolPage::kGrid;
}
// Its length can still be changed before it starts. Only one from the menu is another timer.
void ATimerKeepsItsName() {
    using namespace Tools;
    ResetTimer();
    SetTimer(std::chrono::minutes(5), L"");
    OpenTimer(true);
    FocusField(ToolHit::kFieldMessage);
    Type(L"Pasta");
    NudgeNumber(ToolHit::kFieldMinutes, 1);
    CHECK(Latest().timer.message == L"Pasta" && Latest().timer.duration == std::chrono::minutes(6));
    ToggleTimer();
    ResetTimer();
    CHECK(Latest().timer.message == L"Pasta");
    StartTimer(std::chrono::minutes(5), L"");
    CHECK(Latest().timer.message.empty());
    ResetTimer();
    FollowTimer();
    CHECK(g_form.message.text.empty() && g_form.minutes.Value() == 5);   // the page shows what the menu changed
    CloseForm();
}
void ATimerIsTyped() {
    Tools::ResetTimer();
    Tools::SetTimer(std::chrono::minutes(5), L"");
    Tools::OpenTimer(true);
    CHECK(Tools::g_form.focus == Tools::ToolHit::kFieldMinutes);
    Type(L"25");   // moves on to the seconds
    CHECK(Tools::g_form.focus == Tools::ToolHit::kFieldSeconds && Tools::g_form.minutes.text == L"25");
    Type(L"30");
    CHECK(Tools::g_form.focus == Tools::ToolHit::kFieldSeconds && Tools::g_form.Length() == Tools::ToolMs((25 * 60 + 30) * 1000));
    Tools::FocusField(Tools::ToolHit::kFieldMinutes);
    Type(L"9");    // no minute starts with a 9, so that is all of it
    CHECK(Tools::g_form.focus == Tools::ToolHit::kFieldSeconds && Tools::g_form.minutes.Value() == 9);
    Tools::FocusField(Tools::ToolHit::kFieldMessage);
    Type(L"tea");
    CHECK(ToolsNow().timer.duration == Tools::ToolMs((9 * 60 + 30) * 1000) && ToolsNow().timer.message == L"tea");   // at once
    CHECK(ToolsNow().timer.phase == Tools::TimerState::Phase::Idle);   // it waits for Start
    Tools::CloseForm();
    CHECK(Tools::g_ui.page == Tools::ToolPage::kGrid);
    Tools::OpenTimer(true);
    CHECK(Tools::g_form.message.text == L"tea" && Tools::g_form.minutes.Value() == 9);   // as it was left
    // Enter starts it and gives the keyboard back. Going through the buttons, the keys go on to what pauses it.
    for (const bool browsing : {false, true}) {
        Tools::ResetTimer();
        Tools::OpenTimer(true);
        IslandKeys::active = true;
        g_store.keys.browsing = browsing;
        Tools::FormKeyDown(VK_RETURN, false, false);
        CHECK(ToolsNow().timer.phase == Tools::TimerState::Phase::Running && Tools::g_ui.page == Tools::ToolPage::kTimer && !Tools::OnToolForm());
        CHECK(IslandKeys::active == browsing);
        if (browsing) CHECK((g_store.keys.on == Spot{HitKind::Tool, Tools::ToolHit::kTimerStart}));
    }
    IslandKeys::Release();
    Tools::ResetTimer();
    Tools::OpenTimer(true);
    for (Tools::NumberField* f : {&Tools::g_form.hours, &Tools::g_form.minutes, &Tools::g_form.seconds}) f->Set(L"");
    CHECK(!Tools::g_form.Ready());
    Tools::SubmitForm();
    CHECK(ToolsNow().timer.phase == Tools::TimerState::Phase::Idle && NowSeconds() - Tools::g_form.refusedAt < 1.0);   // nothing to start yet
    Tools::CloseForm();
}
void TheTwelveHourClock() {
    Settings s;
    s.clockFollowSystem = false;
    s.use24HourClock = false;
    Tools::OpenReminderForm(0, s);
    CHECK(Tools::g_form.use12);
    for (int h = 0; h < 24; ++h) {
        Tools::g_form.SetTimeOfDay(h, 5);
        CHECK(Tools::g_form.HourOfDay() == h);
    }
    Tools::g_form.hours.Set(L"15");   // typed the 24-hour way
    Tools::g_form.Tidy();
    CHECK(Tools::g_form.hours.text == L"3" && Tools::g_form.pm);
    Tools::g_form.focus = Tools::ToolHit::kFieldHours;
    Type(L"a");
    CHECK(!Tools::g_form.pm && Tools::g_form.HourOfDay() == 3);
    CHECK(Tools::g_form.focus == Tools::ToolHit::kAmPm);
    Tools::FocusField(Tools::ToolHit::kFieldHours);
    Tools::g_form.SetTimeOfDay(23, 0);
    Tools::g_form.Nudge(1);
    CHECK(Tools::g_form.HourOfDay() == 0);
    Tools::CloseForm();
}
// A time typed without AM or PM is the next one that the clock shows, and a chosen half stays.
void ATypedTimeTakesTheSoonerHalf() {
    Settings s;
    s.clockFollowSystem = false;
    s.use24HourClock = false;
    for (const int ahead : {1, 13 * 60}) {   // in a minute, and after the clock has been round once
        Tools::OpenReminderForm(0, s);
        const SYSTEMTIME at = LocalFromUnix(UnixNowSeconds() + ahead * 60);
        Tools::FocusField(Tools::ToolHit::kFieldHours);
        Type(std::format(L"{:02}{:02}", at.wHour % 12 == 0 ? 12 : at.wHour % 12, at.wMinute).c_str());
        Tools::g_form.typedAt = -10.0;
        Tools::g_form.Tidy();
        const int64_t wait = Tools::g_form.Due() - UnixNowSeconds();
        CHECK(wait > 0 && wait <= (ahead % 720) * 60);
        Tools::SwapHalf();
        Tools::g_form.typedAt = -10.0;
        Tools::g_form.Tidy();
        CHECK(Tools::g_form.Due() - UnixNowSeconds() > 11 * 3600);
        Tools::CloseForm();
    }
}
// The half that was picked, or that a saved reminder has, stays for whatever time comes next without one of its own.
void APickedHalfStays() {
    using namespace Tools;
    Settings s;
    s.clockFollowSystem = false;
    s.use24HourClock = false;
    const auto rested = [] { g_form.typedAt = -10.0, g_form.Settle(); return g_form.HourOfDay() * 100 + g_form.minutes.Value(); };
    for (const bool afternoon : {false, true}) {
        OpenReminderForm(0, s);
        FocusField(ToolHit::kFieldHours);
        Type(afternoon ? L"p" : L"a");
        PasteTime(L"3:30");
        CHECK(rested() == (afternoon ? 1530 : 330));
        FocusField(ToolHit::kFieldHours);
        Type(L"0445");
        CHECK(rested() == (afternoon ? 1645 : 445));
        PasteTime(afternoon ? L"3:30 am" : L"3:30 PM");   // what the text says goes first
        CHECK(rested() == (afternoon ? 330 : 1530));
        PasteTime(L"17:05");                              // and then a 24-hour time
        CHECK(rested() == 1705);
        PasteTime(L"12:00 am");
        CHECK(rested() == 0);
        PasteTime(L"12:00 pm");
        CHECK(rested() == 1200);
        CloseForm();
    }
    // Only its minutes are changed. The other half would come sooner.
    const int64_t due = UnixNowSeconds() + 20 * 3600;
    ToolsNow().reminders = {{.id = 78, .dueUnix = due}};
    OpenReminderForm(78, s);
    g_form.dayPicked = false;   // as for one that is due today
    const int hour = g_form.HourOfDay();
    FocusField(ToolHit::kFieldMinutes);
    Type(L"17");
    CHECK(rested() == hour * 100 + 17);
    ToolsNow().reminders.clear();
    CloseForm();
}
// 00 is midnight also on a 12-hour clock, pasted or typed, whatever time of day it is now.
void MidnightIsNotNoon() {
    Settings s;
    s.clockFollowSystem = false;
    s.use24HourClock = false;
    for (const bool pasted : {true, false}) {
        Tools::OpenReminderForm(0, s);
        if (pasted) {
            Tools::PasteTime(L"00:30");
        } else {
            Tools::FocusField(Tools::ToolHit::kFieldHours);
            Type(L"0030");
        }
        Tools::g_form.typedAt = -10.0;
        Tools::g_form.Tidy();
        const SYSTEMTIME due = LocalFromUnix(Tools::g_form.Due());
        CHECK(due.wHour == 0 && due.wMinute == 30 && Tools::g_form.Due() > UnixNowSeconds());
        Tools::CloseForm();
    }
}
int64_t FirstReminder() {
    const std::vector<Tools::Reminder> list = Tools::UpcomingReminders(ToolsNow());
    return list.empty() ? 0 : list[0].id;
}
void AReminderIsSavedChangedAndDeleted() {
    Settings s;
    Tools::g_ui.loaded = true;
    ToolsNow().reminders.clear();
    Tools::OpenReminderForm(0, s);
    Type(L"stretch");
    Tools::PickSoon(1);
    const int64_t due = Tools::g_form.Due(), wait = due - UnixNowSeconds();
    CHECK(wait > 3540 && wait <= 3600);   // the minute an hour from now, as on the clock
    Tools::SubmitForm();
    CHECK(ToolsNow().reminders.size() == 1 && ToolsNow().reminders[0].message == L"stretch" && ToolsNow().reminders[0].dueUnix == due);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kReminders);
    Tools::OpenReminderForm(FirstReminder(), s);
    CHECK(Tools::g_form.message.text == L"stretch" && Tools::g_form.Due() == due);
    Tools::PickDay(AddDays(Tools::g_form.day, 1));
    Tools::SubmitForm();
    CHECK(ToolsNow().reminders.size() == 1 && ToolsNow().reminders[0].dueUnix > due + 80000);
    Tools::OpenReminderForm(FirstReminder(), s);
    Tools::g_form.day = AddDays(LocalFromUnix(UnixNowSeconds()), -1), Tools::g_form.dayPicked = true;
    CHECK(!Tools::g_form.Ready());
    Tools::DeleteFormReminder();
    CHECK(Tools::g_ui.page == Tools::ToolPage::kReminders && ToolsNow().reminders.size() == 1 && ToolsNow().reminders[0].removed);   // for a moment
}
// With no room for one more, no new one can be started. One that is there can still be changed.
void AFullListTakesNoMore() {
    Settings s;
    Tools::g_ui.loaded = true;
    const int64_t later = UnixNowSeconds() + 9000;
    ToolsNow().reminders.clear();
    for (size_t i = 0; i < Tools::kMaxReminders; ++i) Tools::Do(Tools::ReminderSaved{0, later, L"a"});
    Tools::g_ui.page = Tools::ToolPage::kReminders;
    Tools::RunToolHit(Tools::ToolHit::kReminderNew, s);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kReminders);
    Tools::RunToolHit(Tools::ToolHit::kReminderFirst, s, FirstReminder());
    CHECK(Tools::g_ui.page == Tools::ToolPage::kReminderForm && Tools::g_form.Ready());
    Type(L"b");
    Tools::SubmitForm();
    CHECK(ToolsNow().Full() && std::ranges::count(ToolsNow().reminders, L"ab", &Tools::Reminder::message) == 1);
    ToolsNow().reminders.pop_back();
    Tools::RunToolHit(Tools::ToolHit::kReminderNew, s);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kReminderForm);
    Tools::CloseForm();
    ToolsNow().reminders.clear();
}

void TheIslandOpensWhereItWasLeft() {
    Settings s;
    NoteIslandOpen();
    auto& t = g_store.tabs;
    t.mediaViewActive = true;
    GoToTab(Tab::Calendar);
    SettleClosedTab(s, 0.0);
    CHECK(CurrentTab(s) == Tab::Calendar);
    VisitTab(Tab::Control);   // pointing at the timer
    CHECK(CurrentTab(s) == Tab::Control);
    SettleClosedTab(s, 0.0);
    CHECK(CurrentTab(s) == Tab::Calendar);
    VisitTab(Tab::Control);
    g_store.view.open = true;
    StepIdleTab(-1, true);    // going on from there counts as going there
    g_store.view.open = false;
    const Tab went = CurrentTab(s);
    SettleClosedTab(s, 0.0);
    CHECK(CurrentTab(s) == went);
}
void TheClockStandsInForAPausedPlayer() {
    Settings s;
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Media);
    Media::g_ui.idle = true;
    SettleClosedTab(s, 0.0);
    CHECK(CurrentTab(s) == Tab::Clock);
    Media::g_ui.idle = false;
    SettleClosedTab(s, 0.0);
    CHECK(CurrentTab(s) == Tab::Media);
    g_store.tabs.mediaViewActive = false;   // the music app closed
    CHECK(CurrentTab(s) == Tab::Clock);
    g_store.tabs.mediaViewActive = true;
    CHECK(CurrentTab(s) == Tab::Media);
}

// Paused for long, the clock is where the island opens. Going to the player from there is the user's choice, so it is
// remembered like any other tab, until music plays again.
void APausedPlayerGoneToIsRemembered() {
    Settings s;
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Media);
    Media::g_ui.idle = true;
    SettleClosedTab(s, 0.0);
    CHECK(CurrentTab(s) == Tab::Clock);
    NoteIslandOpen();
    g_store.view.open = true;
    for (int i = 0; i < kTabCount && CurrentTab(s) != Tab::Media; ++i) StepIdleTab(-1);
    for (int i = 0; i < kTabCount && CurrentTab(s) != Tab::Media; ++i) StepIdleTab(1);
    g_store.view.open = false;
    CHECK(CurrentTab(s) == Tab::Media);
    SettleClosedTab(s, 1.0);
    SettleClosedTab(s, 2.0);
    CHECK(CurrentTab(s) == Tab::Media);
    Media::g_ui.idle = false;   // played, and left paused again: the clock's turn
    SettleClosedTab(s, 3.0);
    Media::g_ui.idle = true;
    SettleClosedTab(s, 4.0);
    CHECK(CurrentTab(s) == Tab::Clock);
    NoteIslandOpen();
    ShowPlayerTab();            // a song started, the island goes there by itself
    SettleClosedTab(s, 5.0);
    CHECK(CurrentTab(s) == Tab::Clock);
    Media::g_ui.idle = false;
}
// A song that starts, a video on some page maybe, never takes away what the island is open on. The player is next.
void MusicWaitsUntilTheIslandHasClosed() {
    Settings s;
    s.controlCenter = true;
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Control);
    NoteIslandOpen();
    g_store.view.open = true;
    ShowPlayerTab();
    CHECK(CurrentTab(s) == Tab::Control);
    g_store.view.open = false;
    SettleClosedTab(s, 0.0);
    CHECK(CurrentTab(s) == Tab::Media);
    GoToTab(Tab::Control);      // closed, it goes there at once
    ShowPlayerTab();
    CHECK(CurrentTab(s) == Tab::Media);
    // Opened on the clock because there was no player: that is what is being looked at.
    g_store.tabs.mediaViewActive = false;
    SettleClosedTab(s, 1.0);
    g_store.view.open = true;
    NoteIslandOpen();
    CHECK(CurrentTab(s) == Tab::Clock);
    g_store.tabs.mediaViewActive = true;
    ShowPlayerTab();
    CHECK(CurrentTab(s) == Tab::Clock);
    g_store.view.open = false;
    SettleClosedTab(s, 2.0);
    CHECK(CurrentTab(s) == Tab::Media);
    // A player that is gone for a moment while it is open comes back.
    g_store.view.open = true;
    NoteIslandOpen();
    g_store.tabs.mediaViewActive = false;
    NoteIslandOpen();
    g_store.tabs.mediaViewActive = true;
    CHECK(CurrentTab(s) == Tab::Media);
    g_store.view.open = false;
}

void DueDaysHaveNames() {
    Settings s;
    const SYSTEMTIME today = Tools::Today();
    SYSTEMTIME noon = AddDays(today, 1);
    CHECK(Tools::DescribeDueShort(UnixFromLocal(noon), s).starts_with(L"Tomorrow, "));
    CHECK(Tools::DescribeDue(UnixNowSeconds(), s).starts_with(L"Today, "));
    noon = AddDays(today, 5);
    CHECK(Tools::DescribeDueShort(UnixFromLocal(noon), s) == Tools::DescribeDay(noon));
}

void TheTabIsForgottenAfterAWhile() {
    Settings s;
    s.rememberTabMin = 5;
    g_store.tabs.mediaViewActive = true;
    Media::g_ui.idle = false;
    GoToTab(Tab::Weather);
    NoteIslandOpen();
    CHECK(!SettleClosedTab(s, 1000.0));
    CHECK(!SettleClosedTab(s, 1299.0));
    CHECK(CurrentTab(s) == Tab::Weather);
    NoteIslandOpen();   // opened again: the wait starts over
    CHECK(!SettleClosedTab(s, 1301.0));
    CHECK(!SettleClosedTab(s, 1600.0));
    CHECK(CurrentTab(s) == Tab::Weather);
    CHECK(SettleClosedTab(s, 1601.0));
    CHECK(CurrentTab(s) == Tab::Media);
    CHECK(!SettleClosedTab(s, 1602.0));   // once
    g_store.tabs.mediaViewActive = false;
    CHECK(CurrentTab(s) == Tab::Clock);
    s.rememberTabMin = -1;
    GoToTab(Tab::Weather);
    NoteIslandOpen();
    CHECK(!SettleClosedTab(s, 0.0) && !SettleClosedTab(s, 1e9));
    CHECK(CurrentTab(s) == Tab::Weather);
}

void TheTwoTimesTickTogether() {
    TrackTimes was = ShownTrackTimes(0.0, 215.73);
    int ticks = 0;
    for (double t = 0.0; t < 216.5; t += 0.01) {
        const TrackTimes now = ShownTrackTimes(t, 215.73);
        CHECK(now.elapsed + now.left == 215);
        CHECK((now.elapsed != was.elapsed) == (now.left != was.left));
        ticks += now.elapsed != was.elapsed;
        was = now;
    }
    CHECK(ticks == 215 && was.left == 0);
    CHECK(ShownTrackTimes(5.0, 0.0).left == 0);
}

void MoreTimeForATimer() {
    Tools::AddTimerTime(std::chrono::minutes(1));   // nothing is running
    CHECK(ToolsNow().timer.phase == Tools::TimerState::Phase::Idle);
    Tools::StartTimer(std::chrono::minutes(5), L"");
    Tools::AddTimerTime(std::chrono::minutes(10));
    const auto left = ToolsNow().timer.Remaining(Tools::ToolClock::now());
    CHECK(left > std::chrono::minutes(14) && left <= std::chrono::minutes(15));
    CHECK(ToolsNow().timer.total == std::chrono::minutes(15));
    Tools::ToggleTimer();
    Tools::AddTimerTime(std::chrono::minutes(1));
    CHECK(ToolsNow().timer.left > std::chrono::minutes(15));
    Tools::ResetTimer();
    CHECK(ToolsNow().timer.Remaining(Tools::ToolClock::now()) == std::chrono::minutes(5));   // the length picked, not the longer one
}
void APausedTimerLeavesThePill() {
    Tools::StartTimer(std::chrono::minutes(5), L"");
    Tools::ToggleTimer();
    CHECK(Tools::LiveToolNow(ToolsNow()) == Tools::LiveTool::Timer);
    ToolsNow().timer.pausedAt -= std::chrono::minutes(4);
    CHECK(Tools::LiveToolNow(ToolsNow()) == Tools::LiveTool::Timer);
    ToolsNow().timer.pausedAt -= std::chrono::minutes(2);
    CHECK(Tools::LiveToolNow(ToolsNow()) == Tools::LiveTool::None && ToolsNow().timer.phase == Tools::TimerState::Phase::Paused);
    Tools::ToggleStopwatch();
    CHECK(Tools::LiveToolNow(ToolsNow()) == Tools::LiveTool::Stopwatch);   // the paused timer makes way for it
    Tools::ToggleTimer();
    CHECK(Tools::LiveToolNow(ToolsNow()) == Tools::LiveTool::Timer);
    Tools::ToggleTimer();
    CHECK(Tools::LiveToolNow(ToolsNow()) == Tools::LiveTool::Stopwatch);   // at once, as it runs
    Tools::ToggleStopwatch();
    CHECK(Tools::LiveToolNow(ToolsNow()) == Tools::LiveTool::Timer);       // both are paused
    Tools::ResetTimer();
    ToolsNow().stopwatch = Tools::StopwatchState{};
}
void SnoozingAndDismissing() {
    Settings s;
    s.toolSound = false;
    Tools::StartTimer(std::chrono::minutes(5), L"tea");
    ToolsNow().timer.endsAt = Tools::ToolClock::now();
    CHECK(Tools::PollTools(s) && ToolsNow().alerts.size() == 1);
    Tools::AnswerToolAlert(ToolsNow().alerts.front().id, Tools::Answer::Again, s);
    CHECK(ToolsNow().alerts.empty() && ToolsNow().timer.phase == Tools::TimerState::Phase::Running);
    ToolsNow().timer.endsAt = Tools::ToolClock::now();
    CHECK(Tools::PollTools(s));
    Tools::AnswerToolAlert(ToolsNow().alerts.front().id, Tools::Answer::Done, s);
    CHECK(ToolsNow().alerts.empty() && ToolsNow().timer.phase == Tools::TimerState::Phase::Idle);
}

void PickingADay() {
    Settings s;
    Tools::OpenReminderForm(0, s);
    const SYSTEMTIME today = Tools::Today();
    Tools::PickDay(AddDays(Tools::Today(), 1));
    CHECK(SameDay(Tools::g_form.day, AddDays(today, 1)));
    Tools::g_form.SetTimeOfDay(0, 0);
    Tools::PickDay(AddDays(Tools::Today(), 0));   // today, but midnight has gone: it says so, and stays as it was picked
    CHECK(!Tools::g_form.Ready() && Tools::g_form.Passed() && Tools::g_form.HourOfDay() == 0 && SameDay(Tools::g_form.day, today));
    Tools::PickDay(AddDays(today, -1));
    CHECK(!EarlierDay(Tools::g_form.day, today));

    Tools::OpenDatePicker();
    CHECK(Tools::OnToolForm() && Tools::PickerAtFirstMonth());
    Tools::MovePicker(-3);
    CHECK(SameDay(Tools::g_form.picking, today));
    Tools::FormKeyDown(VK_DOWN, false, false);
    CHECK(SameDay(Tools::g_form.picking, AddDays(today, 7)));
    Tools::g_form.picking.wYear = 2028; Tools::g_form.picking.wMonth = 1; Tools::g_form.picking.wDay = 31;
    Tools::MovePickerMonth(1);
    CHECK(Tools::g_form.picking.wMonth == 2 && Tools::g_form.picking.wDay == 29);
    Tools::MovePickerMonth(-2);
    CHECK(Tools::g_form.picking.wYear == 2027 && Tools::g_form.picking.wMonth == 12);
    Tools::RunToolHit(Tools::ToolHit::kDayFirst + 24, s);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kDatePicker && Tools::g_form.day.wYear == 2027 && Tools::g_form.day.wDay == 24);   // the month stays
    CHECK(SameDay(Tools::g_form.picking, Tools::g_form.day));
    Tools::FormKeyDown(VK_RIGHT, false, false);
    CHECK(Tools::g_form.pickingByKeys && Tools::g_form.day.wDay == 24);
    Tools::FormKeyDown(VK_RETURN, false, false);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kDatePicker && Tools::g_form.day.wDay == 25);
    Tools::RunToolHit(Tools::ToolHit::kBack, s);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kReminderForm && Tools::g_form.day.wDay == 25);
    Tools::OpenDatePicker();
    CHECK(!Tools::g_form.pickingByKeys);   // no light on a day until the keys are used
    Tools::MovePickerMonth(1);
    CHECK(!Tools::g_form.pickingByKeys);
    Tools::FormKeyDown(VK_ESCAPE, false, false);   // one page at a time
    CHECK(Tools::g_ui.page == Tools::ToolPage::kReminderForm);
    Tools::FormKeyDown(VK_ESCAPE, false, false);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kReminders);
    Tools::GoBack();
    CHECK(Tools::g_ui.page == Tools::ToolPage::kGrid);
}
void TabReachesTheButtons() {
    Settings s;
    ToolsNow().reminders.clear();
    Tools::OpenReminderForm(0, s);
    std::set<int> seen;
    std::vector<int> days;   // each of them, from left to right, and then the calendar
    for (int i = 0; i < 24; ++i) {
        if (const int id = Tools::g_form.focus; seen.insert(id).second && (id == Tools::ToolHit::kDayLabel || (id >= Tools::ToolHit::kDayRow && id < Tools::ToolHit::kDayRow + Tools::ToolHit::kDayCount))) days.push_back(id);
        Tools::FocusNextField(1);
    }
    CHECK((days == std::vector<int>{150, 151, 152, 153, 154, Tools::ToolHit::kDayLabel}));
    for (int id : {Tools::ToolHit::kFieldMessage, Tools::ToolHit::kDayLabel, Tools::ToolHit::kFieldHours, Tools::ToolHit::kSoonFirst + 1, Tools::ToolHit::kSubmit}) {
        CHECK(seen.count(id) == 1);
    }
    Tools::g_form.focus = Tools::ToolHit::kSoonFirst + 1;
    Tools::FormKeyDown(VK_SPACE, false, false);
    CHECK(std::llabs(Tools::g_form.Due() - UnixNowSeconds() - 3600) <= 60);
    Tools::g_form.focus = Tools::ToolHit::kDayLabel;
    // The arrows pick the day beside it. Past the last one they go on in the calendar's place.
    const SYSTEMTIME today = Tools::Today();
    Tools::FormKeyDown(VK_LEFT, false, false);
    CHECK(Tools::g_form.focus == Tools::ToolHit::kDayRow + 4 && SameDay(Tools::g_form.day, AddDays(today, 4)));
    Tools::FormKeyDown(VK_LEFT, false, false);
    CHECK(Tools::g_form.focus == Tools::ToolHit::kDayRow + 3 && SameDay(Tools::g_form.day, AddDays(today, 3)));
    Tools::FormKeyDown(VK_RIGHT, false, false), Tools::FormKeyDown(VK_RIGHT, false, false);
    CHECK(Tools::g_form.focus == Tools::ToolHit::kDayLabel && SameDay(Tools::g_form.day, AddDays(today, 5)));
    Tools::FormKeyDown(VK_RIGHT, false, false);
    CHECK(Tools::g_form.focus == Tools::ToolHit::kDayLabel && SameDay(Tools::g_form.day, AddDays(today, 6)));
    Tools::g_form.focus = Tools::ToolHit::kDayRow;
    Tools::FormKeyDown(VK_LEFT, false, false);
    CHECK(Tools::g_form.focus == Tools::ToolHit::kDayRow);
    Tools::g_form.focus = Tools::ToolHit::kDayRow + 1;
    Tools::FormKeyDown(VK_SPACE, false, false);
    CHECK(SameDay(Tools::g_form.day, AddDays(today, 1)));
    Tools::g_form.focus = Tools::ToolHit::kSubmit;
    Tools::FormKeyDown(VK_RETURN, false, false);
    CHECK(ToolsNow().reminders.size() == 1);
    Tools::OpenReminderForm(0, s);
    Tools::g_form.day = AddDays(Tools::Today(), -1), Tools::g_form.dayPicked = true;
    Tools::g_form.refusedAt = -10.0;
    Tools::FormKeyDown(VK_RETURN, false, false);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kReminderForm && Tools::g_form.refusedAt > 0.0);
    Tools::CloseForm();
}
// In the month, Tab goes through what is along the top, and the arrows through the days.
void TabReachesTheMonthsButtons() {
    using namespace Tools::ToolHit;
    Settings s;
    ToolsNow().reminders.clear();
    Tools::OpenReminderForm(0, s);
	Tools::g_form.day = Tools::Today(), Tools::g_form.dayPicked = true;   // what it offers can be next month already
    Tools::OpenDatePicker();
    const auto press = [](WPARAM key, bool shift = false) { Tools::FormKeyDown(key, false, shift); return Tools::g_form.KeysOn(); };
    CHECK(Tools::g_form.KeysOn() == kDayFirst);
    for (const int id : {kBack, kMonthNext, kMonthToday, kDayFirst}) CHECK(press(VK_TAB) == id);   // this month there is none before
    CHECK(press(VK_TAB, true) == kMonthToday && press(VK_TAB, true) == kMonthNext);
    const int month = Tools::g_form.picking.wMonth;
    press(VK_RETURN);
    CHECK(Tools::g_form.picking.wMonth == month % 12 + 1 && Tools::g_form.KeysOn() == kMonthNext);
    CHECK(press(VK_TAB, true) == kMonthBack);
    CHECK(press(VK_SPACE) == kMonthNext && Tools::g_form.picking.wMonth == month);   // it can't go further back
    // The arrows go along the buttons, and leave the day alone until the keys are on the days again.
    const int day = Tools::g_form.picking.wDay;
    CHECK(press(VK_RIGHT) == kMonthNext && press(VK_LEFT) == kBack && press(VK_LEFT) == kBack && press(VK_UP) == kBack);
    // Today is under them, beside the days.
    CHECK(press(VK_TAB) == kMonthNext && press(VK_TAB) == kMonthToday && press(VK_LEFT) == kMonthToday && press(VK_UP) == kBack);
    CHECK(press(VK_TAB) == kMonthNext && press(VK_TAB) == kMonthToday && press(VK_RIGHT) == kDayFirst && press(VK_TAB) == kBack);
    CHECK(press(VK_DOWN) == kDayFirst && Tools::g_form.picking.wDay == day);
    press(VK_TAB);
    press(VK_RETURN);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kReminderForm && Tools::g_form.focus == kDayLabel);
    Tools::CloseForm();
}
// The timer's page is gone through as it is read, from wherever the keys begin.
void TabGoesThroughTheTimersPage() {
    using namespace Tools::ToolHit;
    Tools::OpenTimer(true);
    CHECK(Tools::g_form.focus == kFieldMinutes);
    for (const int id : {kFieldSeconds, kBack, kFieldMessage, kTimerStart, kFieldHours, kFieldMinutes}) {
        Tools::FormKeyDown(VK_TAB, false, false);
        CHECK(Tools::g_form.focus == id);
    }
    Tools::CloseForm();
}
// Several zones in every frame: each is looked up once, and is still right.
void ManyZonesAreCheap() {
    SYSTEMTIME utc, there{};
    CHECK(!TimeInZone(L"Nowhere Standard Time", &there));
    for (const wchar_t* zone : {L"Tokyo Standard Time", L"India Standard Time", L"UTC"}) CHECK(TimeInZone(zone, &there));
    const auto from = std::chrono::steady_clock::now();
    for (int i = 0; i < 300; ++i) for (const wchar_t* zone : {L"Tokyo Standard Time", L"India Standard Time", L"UTC"}) TimeInZone(zone, &there);
    CHECK(std::chrono::steady_clock::now() - from < std::chrono::milliseconds(60));   // 300 frames
	for (const auto& [zone, ahead] : {std::pair{L"Tokyo Standard Time", 540}, {L"India Standard Time", 330}, {L"UTC", 0}}) {
		GetSystemTime(&utc);
		TimeInZone(zone, &there);
		const int minutes = (there.wHour * 60 + there.wMinute - utc.wHour * 60 - utc.wMinute + 1440) % 1440;
		CHECK(minutes == ahead || minutes == ahead + 1);   // the minute may change in between
	}
}
void TickingOffAReminder() {
    Settings s;
    s.toolSound = false;
    Tools::g_ui.loaded = true;
    ToolsNow().reminders = {{1, UnixNowSeconds() + 500, L"a"}, {2, UnixNowSeconds() + 100, L"b"}};
    CHECK(FirstReminder() == 2);   // the soonest one
    Tools::RunToolHit(Tools::ToolHit::kReminderTick, s, 2);
    CHECK(ToolsNow().reminders[1].tickedAt > 0.0 && ToolsNow().reminders[0].tickedAt == 0.0);
    Tools::RunToolHit(Tools::ToolHit::kReminderTick, s, 2);
    CHECK(ToolsNow().reminders[1].tickedAt == 0.0);
    Tools::RunToolHit(Tools::ToolHit::kReminderTick, s, 2);
    Tools::PollTools(s);
    CHECK(ToolsNow().reminders.size() == 2);    // still there for a moment
    Sleep(static_cast<DWORD>(Tools::kTickSec * 1000.0) + 50);
    Tools::PollTools(s);
    CHECK(ToolsNow().reminders.size() == 1 && ToolsNow().reminders[0].id == 1);
    CHECK(Tools::DescribeWait(UnixNowSeconds() + 700) == L"In 12 min" && Tools::DescribeWait(UnixNowSeconds() - 5) == L"Now" && Tools::DescribeWait(UnixNowSeconds() + 3700).empty());
    CHECK(Tools::DescribeWait(UnixNowSeconds() + 3590) == L"In 1 hour" && Tools::DescribeDueShort(UnixNowSeconds() + 3590, s) == L"In 1 hour" && !Tools::DescribeDue(UnixNowSeconds() + 700, s).starts_with(L"In"));
}
// "In 15 min" says so in the list as well.
void SoonIsWhatItSays() {
    Settings s;
    ToolsNow().reminders.clear();
    for (const int which : {0, 1}) {
        Tools::OpenReminderForm(0, s);
        Tools::PickSoon(which);
        const std::wstring due = Tools::DescribeWait(Tools::g_form.Due());
        CHECK(due == (which == 0 ? L"In 15 min" : L"In 1 hour") || LocalFromUnix(UnixNowSeconds()).wSecond == 0);
        Tools::CloseForm();
    }
}
// The pointer passing over the timer's pill leads to its page this once. What was open before is there the next time.
void AVisitToTheTimerLeavesThePageAlone() {
    using namespace Tools;
    Settings s;
    g_publishedSettings = std::make_shared<Settings>(s);
    GoToTab(Tab::Control);
    StartTimer(ToolMs(600000), L"");
    for (const int before : {static_cast<int>(ToolPage::kGrid), static_cast<int>(ToolPage::kReminders)}) {
        g_ui.page = before;
        VisitTool({ToolHere::What::Timer}, s), VisitTool({ToolHere::What::Timer}, s);   // on it, off and on it again
        CHECK(g_ui.page == ToolPage::kTimer);
        SettleClosedPage();
        CHECK(g_ui.page == before);
    }
    VisitTool({ToolHere::What::Timer}, s);
    g_ui.page = ToolPage::kGrid;            // the user went on from there
    SettleClosedPage();
    CHECK(g_ui.page == ToolPage::kGrid);
    ResetTimer();
}
// What was being written is there again after the island went somewhere else by itself. Closing the form drops it.
void AnUnfinishedReminderIsKept() {
    using namespace Tools;
    Settings s;
    g_publishedSettings = std::make_shared<Settings>(s);
    ToolsNow().reminders = {{.id = 5, .dueUnix = UnixNowSeconds() + 90000, .message = L"Old"}};
    GoToTab(Tab::Control);
    OpenReminderForm(0, s);
    Type(L"Milk");
    StartTimer(ToolMs(600000), L"");
    VisitTool({ToolHere::What::Timer}, s);   // the pointer comes to the timer beside the island
    CHECK(g_ui.page == ToolPage::kTimer);
    SettleClosedTab(s, 0.0);
    SettleClosedPage();
    CHECK(g_ui.page == ToolPage::kReminderForm && g_form.message.text == L"Milk" && g_form.ForReminder());
    VisitTool({ToolHere::What::Timer}, s);
    g_ui.page = ToolPage::kReminders;   // on from there by the user
    SettleClosedPage();
    CHECK(g_ui.page == ToolPage::kReminders);
    OpenReminderForm(5, s);             // another one meanwhile
    CHECK(g_form.message.text == L"Old");
    CloseForm();
    VisitTool({ToolHere::What::Timer}, s);   // on the way to the draft again, and that timer is canceled there
    g_ui.pageBehind = ToolPage::kReminderForm;
    ResetTimer();
    OpenTimer();
    SettleClosedPage();
    CHECK(g_ui.page == ToolPage::kReminders);
    OpenTimer(true);
    CloseForm();
    OpenReminderForm(0, s);
    CHECK(g_form.message.text == L"Milk" && g_form.reminderId == 0 && g_form.focus == ToolHit::kFieldMessage);
    g_form.SetDue(UnixNowSeconds() + 7200);
    const int hour = g_form.HourOfDay(), minute = g_form.minutes.Value();
    g_ui.page = ToolPage::kGrid;        // forgotten, after a while
    OpenReminderForm(0, s);
    CHECK(g_form.message.text == L"Milk" && g_form.HourOfDay() == hour && g_form.minutes.Value() == minute);
    CloseForm();
    OpenReminderForm(0, s);
    CHECK(g_form.message.text.empty());
    // A time that was only offered is offered anew.
    Type(L"Eggs");
    g_form.SetTimeOfDay(3, 0);
    g_form.offered = 180;
    g_ui.page = ToolPage::kGrid;
    OpenReminderForm(0, s);
    CHECK(g_form.message.text == L"Eggs" && g_form.offered == g_form.HourOfDay() * 60 + g_form.minutes.Value());
	const int64_t wait = g_form.Due() - UnixNowSeconds();
	CHECK(wait > 0 && wait <= 1800);
    CloseForm();
    ResetTimer();
    ToolsNow().reminders.clear();
}
// "End of song" is about the end: not about a song that was skipped, and not about tomorrow's.
void TheMusicStopsWithTheSong() {
    constexpr int64_t kSec = 10000000;
    struct Player {
        Media::State m;
        Media::SongEnd end;
        int64_t tick = 1000000;
        Player() { Play(L"One", 0); end.Set(m, tick); }
        void Play(const wchar_t* title, int at, bool playing = true) {
            m.available = true, m.title = title, m.endTicks = 200 * kSec, m.positionTicks = at * kSec, m.lastUpdatedTicks = tick, m.playing.reported = playing;
        }
        bool After(int seconds) { tick += seconds * 1000; return end.Step(m, tick); }
    };
    {   // a moment before its end, so nothing of the next one is heard. The loop knows when to look
        Player p;
        CHECK(!p.After(150) && p.end.NextLook(p.m, p.tick) > 48.0 && p.end.NextLook(p.m, p.tick) < 50.0);
        p.tick += 49500;
        CHECK(p.end.Step(p.m, p.tick) && !p.end.On());
    }
    {   // Spotify may tell of the next one's times before its title
        Player p;
        CHECK(!p.After(198));
        p.Play(L"One", 0);
        p.m.endTicks = 240 * kSec;
        const bool now = p.After(1);
        p.Play(L"Two", 1);
        CHECK(now || p.After(0));
    }
    {   // skipped on the island, and then to the end of that one
        Player p;
        p.After(60);
        p.m.skips.at += 5.0;
        CHECK(!p.After(1));
        p.Play(L"Two", 0);
        CHECK(!p.After(1) && p.end.On() && !p.After(190));
        p.tick += 9000;
        CHECK(p.end.Step(p.m, p.tick));
    }
    {   // into the next one
        Player p;
        CHECK(!p.After(199));
        p.Play(L"Two", 0);
        CHECK(p.After(1) && !p.end.On());
    }
    {   // crossfading
        Player p;
        p.After(189);
        p.Play(L"Two", 0);
        CHECK(p.After(0));
    }
    {   // skipped, in the player or, near the end, on the island: then it is about the next one
        Player p;
        p.After(60);
        p.Play(L"Two", 0);
        CHECK(!p.After(1) && p.end.On());
        p.After(195);
        p.m.skips.at += 5.0;
        CHECK(!p.After(0));
        p.Play(L"Three", 0);
        CHECK(!p.After(1) && p.end.On());
        p.After(198);
        p.Play(L"Four", 0);
        CHECK(p.After(1));
    }
    {   // the last one on the list: nothing plays, and what is started later is left alone
        Player p;
        p.After(199);
        p.Play(L"One", 0, false);
        CHECK(!p.After(1));
        p.Play(L"One", 0, false);
        CHECK(!p.After(20));
        p.Play(L"Tomorrow", 0);
        CHECK(!p.After(3600) && !p.end.On());
    }
    {   // a moment without any player between two songs
        Player p;
        p.After(199);
        p.m = {};
        CHECK(!p.After(1));
        p.Play(L"Two", 0);
        CHECK(p.After(1));
    }
    {   // the player was closed
        Player p;
        p.After(50);
        p.m = {};
        CHECK(!p.After(1));
        p.Play(L"Two", 0);
        CHECK(!p.After(60) && !p.end.On());
    }
    {   // paused for a while, and on again
        Player p;
        p.After(50);
        p.Play(L"One", 50, false);
        CHECK(!p.After(1) && !p.After(120) && p.end.On());
        p.Play(L"One", 50);
        CHECK(!p.After(1) && !p.After(148));
        p.Play(L"Two", 0);
        CHECK(p.After(1));
    }
    {   // nothing happens for as long as it plays, as while the island is hidden
        Player p;
        p.m.endTicks = 900 * kSec, p.After(1);
        CHECK(!p.After(400) && p.end.On());
        p.Play(L"Two", 0);
        CHECK(!p.After(1) && p.end.On());
    }
    {   // the same song again and again
        Player p;
        p.After(199);
        p.Play(L"One", 0);
        CHECK(p.After(1));
        Player q;
        q.After(199);
        q.Play(L"One", 0), ++q.m.seeks;   // but not when the user went back in it
        CHECK(!q.After(1) && q.end.On());
    }
    {   // a player that doesn't say how long the song is
        Player p;
        p.m.endTicks = 0;
        p.After(20);
        p.Play(L"Two", 0);
        p.m.endTicks = 0;
        CHECK(p.After(1));
    }
}
// A player that plays on is asked again, a few times. Not one that has paused, nor when the user presses play.
void ASleepyPlayerIsAskedAgain() {
    AppState app;
    Media::State& m = app.media.Edit();
    m.playing.reported = true;
    const auto asks = [&](double until, auto&& change, bool all = false) {
        Media::PauseForSleep pause;
        pause.Start(app, 100.0, all);
        int count = 0;
        for (double now = 100.0; now < until; now += 0.1) {
            change(now);
            count += pause.Step(app, now);
        }
        CHECK(pause.NextLook(until) == kForever);
        return count;
    };
    CHECK(asks(120.0, [](double) {}) == 3);
    CHECK(asks(120.0, [&](double now) { m.playing.reported = now < 101.0 || now > 105.0; }) == 0);   // and on again later
    CHECK(asks(120.0, [&](double now) { m.playing.reported = true; if (now > 101.0) m.playing.wantedAt = 101.0; }) == 0);
    // Another player may be the one that plays.
    m.playing = {};
    app.mediaSources.Edit() = {{.aumid = L"shown"}, {.aumid = L"other", .playing = true}};
    CHECK(Media::PlayersThatPlay(app) == std::vector<std::wstring>{L"other"} && asks(120.0, [](double) {}) == 0 && asks(120.0, [](double) {}, true) == 3);
    CHECK(asks(120.0, [&](double now) { app.mediaSources.Edit()[1].playing = now < 101.0; }, true) == 0 && Media::PlayersThatPlay(app).empty());
    // Each once, whether it shows or not.
    m.playing.reported = true, m.sourceAppUserModelId = L"shown";
    app.mediaSources.Edit() = {{.aumid = L"shown", .playing = true}, {.aumid = L"other", .playing = true}, {.aumid = L"paused"}};
    CHECK((Media::PlayersThatPlay(app) == std::vector<std::wstring>{L"shown", L"other"}));
    // One that is started while another still plays on isn't paused, nor does it keep the others being asked.
    Media::PauseForSleep pause;
    pause.Start(app, 100.0, true);
    app.mediaSources.Edit()[2].playing = true;
    CHECK(pause.Step(app, 102.0) && (pause.Players() == std::vector<std::wstring>{L"shown", L"other"}));
    m.playing.reported = app.mediaSources.Edit()[0].playing = app.mediaSources.Edit()[1].playing = false;
    CHECK(!pause.Step(app, 104.0) && pause.NextLook(104.0) == kForever);
    // One pauses and is started again, outside the island, while the other doesn't listen: only that one is asked again.
    auto& sources = app.mediaSources.Edit();
    sources[0].playing = sources[1].playing = true, sources[2].playing = false;
    pause.Start(app, 200.0, true);
    sources[0].playing = false;
    CHECK(!pause.Step(app, 200.5));
    sources[0].playing = true;
    CHECK(pause.Step(app, 202.0) && pause.Players() == std::vector<std::wstring>{L"other"});
    // The same from the island, where its press is known of: the other is still asked.
    sources[0].playing = sources[1].playing = true;
    pause.Start(app, 300.0, true);
    m.playing.wantedAt = 300.7;
    CHECK(pause.Step(app, 302.0) && pause.Players() == std::vector<std::wstring>{L"other"});
}
void SlidersGlide() {
    SliderGlide s;
    s.Snap(0.2f);
    s.Step(0.8f, true, 0.01f);           // clicked far away: on its way, not there yet
    CHECK(s.shown > 0.2f && s.shown < 0.5f);
    for (int i = 0; i < 100; ++i) s.Step(0.8f, true, 0.01f);
    CHECK(s.shown.value == 0.8f);
    s.Step(0.6f, true, 0.01f);           // dragged: right under the pointer
    CHECK(s.shown.value == 0.6f);
    s.Step(0.9f, false, 0.01f);          // changed elsewhere, like with the volume keys
    CHECK(s.shown > 0.6f && s.shown < 0.8f);
    for (int i = 0; i < 200; ++i) s.Step(0.9f, false, 0.01f);
    CHECK(s.shown.value == 0.9f);
    s.Snap(0.1f);
    s.Follow(0.101f, false, 0.01f);      // playing: exactly where the song is
    CHECK(s.shown.value == 0.101f);
    s.Follow(0.7f, true, 0.01f);         // a skip glides
    CHECK(s.shown > 0.1f && s.shown < 0.3f);
}
void ListsScroll() {
    ScrollList list;
    list.Lay(100.0f, 140.0f);
    list.By(50.0f);
    CHECK(list.target == 0.0f && list.FadeBelow() == 0.0f);   // it all fits
    list.Lay(300.0f, 140.0f);
    CHECK(list.FadeBelow() == 1.0f && list.FadeAbove() == 0.0f);
    list.By(1000.0f);
    for (int i = 0; i < 200; ++i) list.Step(0.01f);
    CHECK(list.at.value == 160.0f && list.FadeBelow() == 0.0f && list.FadeAbove() == 1.0f);
    list.Insert(20.0f);        // a new lap on top: the old ones stay put
    list.Lay(320.0f, 140.0f);
    CHECK(list.target == 180.0f && list.at.value == 180.0f);
    list.By(-1000.0f);
    CHECK(list.target == 0.0f);
}

void TheSmallPillComesOutFromBehind() {
    const PairLayout in = LayOutPair(0, 0, 150, 44, 104, 44, 0.0f, 12, false, false, 44);
    CHECK(in.total == 150 && in.side.right == 150 && in.side.left == 46);
    const PairLayout out = LayOutPair(0, 0, 150, 44, 104, 44, 1.0f, 12, false, false, 44);
    CHECK(out.total == 266 && out.side.left == 162 && out.side.right == 266 && out.side.top == 0 && out.side.bottom == 44);
    const PairLayout open = LayOutPair(0, 0, 380, 184, 104, 44, 0.3f, 12, false, true, 44);
    const PairLayout tucked = LayOutPair(0, 0, 380, 184, 104, 36, 0.0f, 12, false, false, 44);
    // Fully in, its round end (radius 18) stays inside the main pill's corner (radius 44).
    const float dx = (tucked.side.right - 18.0f) - (380.0f - 44.0f), dy = 18.0f - 44.0f;
    CHECK(std::sqrt(dx * dx + dy * dy) <= 44.0f - 18.0f + 0.01f);
    CHECK(open.side.bottom == 184);   // at the bottom of the screen it stays on the edge
}

std::vector<uint8_t> Wav(uint16_t format, uint16_t bits, const std::vector<uint8_t>& data) {
    std::vector<uint8_t> w;
    auto put = [&](uint32_t v, int n) { for (int i = 0; i < n; ++i) w.push_back(uint8_t(v >> (8 * i))); };
    auto tag = [&](const char* t) { w.insert(w.end(), t, t + 4); };
    tag("RIFF"); put(0, 4); tag("WAVE");
    tag("LIST"); put(3, 4); put(0, 4);   // an odd chunk before the ones that matter
    tag("fmt "); put(16, 4); put(format, 2); put(1, 2); put(44100, 4); put(44100 * bits / 8, 4); put(bits / 8, 2); put(bits, 2);
    tag("data"); put(uint32_t(data.size()), 4);
    w.insert(w.end(), data.begin(), data.end());
    return w;
}
void SoundsGetQuieter() {
    auto w16 = Wav(1, 16, {0xE8, 0x03, 0x18, 0xFC});   // 1000, -1000
    CHECK(Tools::ScaleWav(w16, 0.25f));
    int16_t a[2];
    std::memcpy(a, w16.data() + w16.size() - 4, 4);
    CHECK(a[0] == 250 && std::abs(a[1] + 250) <= 1);
    auto w24 = Wav(1, 24, {0x00, 0x00, 0xC0});   // -4194304
    CHECK(Tools::ScaleWav(w24, 0.5f));
    CHECK(w24.back() == 0xE0);
    auto w8 = Wav(1, 8, {228, 28});
    CHECK(Tools::ScaleWav(w8, 0.5f));
    CHECK(w8[w8.size() - 2] == 178 && w8.back() == 78);
    auto odd = Wav(85, 16, {1, 2});   // MP3 in a wav
    CHECK(!Tools::ScaleWav(odd, 0.5f));
    std::vector<uint8_t> cut = {'R', 'I', 'F', 'F'};
    CHECK(!Tools::ScaleWav(cut, 0.5f));
}
void ASoundSaysHowLongItIs() {
    CHECK(Tools::FindAudio(Wav(1, 16, std::vector<uint8_t>(44100)))->LengthMs() == 500);
    auto cut = Wav(1, 16, std::vector<uint8_t>(44100));
    cut.resize(cut.size() - 22050);   // what is there counts
    CHECK(Tools::FindAudio(cut)->LengthMs() == 250);
    CHECK(!Tools::FindAudio({'R', 'I', 'F', 'F'}));
}
// The timer's alarm goes on for as long as the setting says, and ends at once when it is answered.
std::atomic<int> g_alarmsHeard{0}, g_remindersHeard{0};
void TheAlarmPlaysAgain() {
    const auto before = CurrentSettings();
    Tools::g_pretendSound = [](bool timer) { ++(timer ? g_alarmsHeard : g_remindersHeard); return 50; };
    const auto lasts = [&](int seconds) {
        auto settings = std::make_shared<Settings>(*before);
        settings->alarmSec = seconds;
        g_publishedSettings = settings;
    };
    const auto heard = [] { return g_alarmsHeard.exchange(0); };
    const auto ring = [](bool timer) { RunEffect(Tools::Ring{.timer = timer}); };
    lasts(0);
    ring(true);
    Sleep(700);
    CHECK(heard() == 1);
    ring(false);
    Sleep(100);
    CHECK(g_remindersHeard == 1);
    lasts(1);
    ring(true);
    Sleep(300);
    ring(false);   // not over the alarm
    Sleep(1500);
    const int inASecond = heard();
    CHECK(inASecond >= 3 && inASecond <= 6 && g_remindersHeard == 1);
    lasts(-1);
    ring(true);
    Sleep(1400);
    CHECK(heard() >= 4);
    ring(true);   // another timer, while this one rings: still only one of them
    Sleep(700);
    const int both = heard();
    CHECK(both >= 2 && both <= 5);
    RunEffect(Tools::Hush{});
    Sleep(100);
    heard();
    Sleep(500);
    CHECK(heard() == 0);
    Tools::g_pretendSound = nullptr;
    g_publishedSettings = before;
}
// A sound picked in the settings is the file that comes with Windows.
void APickedSoundIsFound() {
    CHECK(!Tools::ReadSoundFile(Tools::WindowsSound(L"Alarm01")).empty());
    CHECK(Tools::WindowsSound(L"windows").empty() && Tools::WindowsSound(L"No such sound").empty());
}

// The sounds Windows has picked on this PC can be read and made quieter.
void WindowsOwnSoundsWork() {
    for (const wchar_t* alias : {L"Notification.Looping.Alarm", L"Notification.Reminder"}) {
        const std::wstring path = Tools::SoundFileFor(alias);
        if (path.empty() || GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        auto wav = Tools::ReadSoundFile(path);
        CHECK(!wav.empty() && Tools::ScaleWav(wav, 0.5f));
    }
}
// Every digit takes the same room, so a running timer never shifts.
void TimerDigitsAreTheSameWidth() {
    Microsoft::WRL::ComPtr<IDWriteFactory> dw;
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(dw.GetAddressOf()));
    for (float px : {10.5f, 15.0f, 22.0f}) {
        auto font = IslandUI::MakeFormat(dw.Get(), IslandUI::FaceFor(px, L""), px, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        float first = 0.0f;
        for (int n = 0; n < 60; ++n) {
            IDWriteTextLayout* layout = TextCache::Get(dw.Get(), std::format(L"{:02}", n), font.Get(), 500, 40, true);
            DWRITE_TEXT_METRICS m{};
            if (layout) layout->GetMetrics(&m);
            if (n == 0) first = m.width;
            CHECK(m.width > 0.0f && std::fabs(m.width - first) < 0.01f);
        }
    }
}

// The font has cuts for small and large text. The Size setting counts in that, the scaling of the monitor doesn't.
void TheFontGoesByTheSizeSetting() {
    Microsoft::WRL::ComPtr<IDWriteFactory> dw;
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(dw.GetAddressOf()));
    IslandUI::Ui ui;
    ui.dw = dw.Get();
    const auto face = [&](float px, float size) {
        ui.size = size;
        wchar_t name[64] = {};
        if (IDWriteTextFormat* font = ui.Font(px, DWRITE_FONT_WEIGHT_NORMAL)) font->GetFontFamilyName(name, 64);
        return std::wstring(name);
    };
    CHECK(face(12, 1.0f) == IslandUI::kSmallFace && face(12, 1.25f) == IslandUI::kTextFace && face(12, 2.0f) == IslandUI::kDisplayFace);
    CHECK(face(14, 1.0f) == IslandUI::kTextFace && face(14, 0.75f) == IslandUI::kSmallFace);
}

void AnAnimatedValueKnowsWhetherItWasOnScreen() {
    Animated a;
    double now = 100.0;
    auto frame = [&](double dt) { BeginFrame(now += dt); };
    frame(0.01);
    CHECK(a.To(1.0f, 0.3f) == 1.0f);                        // never seen: just there
    frame(0.01);
    const float first = a.To(0.0f, 0.3f);
    CHECK(first < 1.0f && first > 0.5f);                    // on its way
    CHECK(a.To(0.0f, 0.3f) == first);                       // once a frame, however often it is asked
    for (int i = 0; i < 200; ++i) { frame(0.01); a.To(0.0f, 0.3f); }
    CHECK(a.value == 0.0f && !a.Moving());
    frame(60.0);                                            // no frame was drawn for a minute: still on screen
    CHECK(a.To(1.0f, 0.3f) < 0.5f);
    frame(0.01);
    frame(1.0);                                             // frames went by without it: it was away
    CHECK(a.To(0.0f, 0.3f) == 0.0f);
    a = 1.0f;
    frame(0.01);
    CHECK(a.To(0.0f, 0.3f) > 0.5f);                         // put somewhere: moves on from there
}

void BoxesShareOutTheirRoom() {
    constexpr Box area{10.0f, 20.0f, 210.0f, 80.0f};
    constexpr auto c = Columns(area, {Fixed(30.0f), Share(), Fixed(50.0f)}, 10.0f);
    CHECK(c[0].left == 10.0f && c[0].right == 40.0f && c[1].left == 50.0f && c[1].right == 150.0f && c[2].left == 160.0f && c[2].right == 210.0f);
    CHECK(c[1].top == 20.0f && c[1].bottom == 80.0f);
    constexpr auto r = Rows(area, {Share(), Share(2.0f)});
    CHECK(r[0].bottom == 40.0f && r[1].top == 40.0f && r[1].bottom == 80.0f);
    constexpr Box last = Cell(area, 2, 2, 3, 20.0f);
    CHECK(last.left == 120.0f && last.top == 60.0f && last.right == 210.0f && last.bottom == 80.0f);
    Box rest = area;
    const Box right = rest.CutRight(40.0f, 8.0f);
    CHECK(right.left == 170.0f && right.right == 210.0f && rest.right == 162.0f);
}

// Pulled up, a larger number comes. The minutes go round, and the hours end at 99.
void ANumberTurnsLikeAWheel() {
    using namespace Tools;
    ResetTimer();
    SetTimer(std::chrono::minutes(58), L"");
    OpenTimer(true);
    constexpr float kOne = LengthWheel::kStep;
    const auto pull = [](int id, std::initializer_list<float> numbers, double every) {   // and then let go of at once
        double at = 10.0;
        HoldNumber(id, 0.0f, kLengthTileH, at);
        for (const float n : numbers) PullNumber(-kOne * n, at += every);
        return LetNumberGo(at);
    };
    CHECK(pull(ToolHit::kFieldMinutes, {1.0f, 3.0f}, 1.0) && g_form.minutes.Value() == 1 && Latest().timer.duration == std::chrono::minutes(1));
    CHECK(pull(ToolHit::kFieldMinutes, {-0.9f}, 1.0) && g_form.minutes.Value() == 0);        // it goes to the nearest
    CHECK(!pull(ToolHit::kFieldMinutes, {0.05f}, 1.0) && g_form.minutes.Value() == 0);       // that was a click
    CHECK(pull(ToolHit::kFieldMinutes, {1.0f, 2.0f, 3.0f, 4.0f}, 0.03) && g_form.minutes.Value() > 7 && g_form.minutes.Value() <= 24);   // in a swing it runs on
    CHECK(pull(ToolHit::kFieldHours, {-5.0f}, 1.0) && g_form.hours.Value() == 0);
    CHECK(pull(ToolHit::kFieldHours, {300.0f}, 1.0) && g_form.hours.Value() == 99);
    NudgeNumber(ToolHit::kFieldHours, 1);
    CHECK(g_form.hours.Value() == 99);
    g_form.seconds.Set(L"59");
    NudgeNumber(ToolHit::kFieldSeconds, 1);
    CHECK(g_form.seconds.Value() == 0);
    HoldNumber(ToolHit::kFieldHours, 0.0f, kLengthTileH, 1.0);
    PullNumber(-5000.0f, 2.0);
    CHECK(g_ui.wheel.moved > 0.0f && g_ui.wheel.moved < LengthWheel::kGives + 0.001f);   // it gives a little past the end
    g_ui.wheel = {};
    SetTimer(std::chrono::minutes(5), L"");
    CloseForm();
}
// What a time turns into, key by key. The numbers have fixed places, so each key either fills one or goes on to the next.
void ATimeIsTypedKeyByKey() {
    using namespace Tools;
    const auto typed = [](bool use12, const wchar_t* keys) {
        Settings s;
        s.clockFollowSystem = false;
        s.use24HourClock = !use12;
        OpenReminderForm(0, s);
        g_form.SetTimeOfDay(11, 0);
        FocusField(ToolHit::kFieldHours);
        Type(keys);
        g_form.Tidy();
        const std::wstring now = g_form.hours.text + L":" + g_form.minutes.text + (use12 ? (g_form.pm ? L" PM" : L" AM") : L"");
        CloseForm();
        return now;
    };
    CHECK(typed(true, L"1245p") == L"12:45 PM" && typed(true, L"130") == L"1:30 AM" && typed(true, L"730p") == L"7:30 PM");
    CHECK(typed(true, L"0915") == L"9:15 AM" && typed(true, L"97") == L"9:07 AM" && typed(true, L"1:5") == L"1:05 AM" && typed(true, L"12a") == L"12:00 AM");
    CHECK(typed(true, L"1245") == L"12:45 AM" && typed(true, L"1245815") == L"8:15 AM");   // once more from the start
    CHECK(typed(false, L"1545") == L"15:45" && typed(false, L"0915") == L"09:15" && typed(false, L"915") == L"09:15" && typed(false, L"2745") == L"02:45");
    CHECK(typed(false, L"1") == L"01:00" && typed(false, L"15p") == L"15:00" && typed(false, L"0") == L"00:00");
}
void ANumberTakenOutComesBack() {
    using namespace Tools;
    OpenTimer(true);
    g_form.minutes.Set(L"25");
    FocusField(ToolHit::kFieldMinutes);
    FormKeyDown(VK_BACK, false, false);
    CHECK(g_form.minutes.text.empty() && g_form.minutes.Value() == 25 && g_form.Length() > ToolMs(0));
    FormKeyDown(VK_BACK, false, false);   // nothing left here: to the one before
    CHECK(g_form.focus == ToolHit::kFieldHours && g_form.minutes.text == L"25");
    FormKeyDown(VK_RIGHT, false, false);
    CHECK(g_form.focus == ToolHit::kFieldMinutes);
    Type(L"3");
    FormKeyDown(VK_BACK, false, false);
    CHECK(g_form.minutes.text.empty() && g_form.minutes.Value() == 25);
    Type(L"12");                          // goes on to the seconds by itself, so this is about the 12
    FormKeyDown(VK_BACK, false, false);
    CHECK(g_form.focus == ToolHit::kFieldMinutes && g_form.minutes.text.empty() && !g_form.seconds.text.empty());
    Type(L"25");
    FormKeyDown(VK_LEFT, false, false);   // gone to by hand: this one
    FormKeyDown(VK_BACK, false, false);
    CHECK(g_form.focus == ToolHit::kFieldMinutes && g_form.minutes.text.empty());
    Type(L"12");
    FormKeyDown(VK_UP, false, false);     // on the seconds, so those are what was touched last
    FormKeyDown(VK_BACK, false, false);
    CHECK(g_form.focus == ToolHit::kFieldSeconds && g_form.seconds.text.empty() && g_form.minutes.text == L"12");
    // A click on a number says nothing about where the caret goes in the name.
    g_form.message.Set(L"tea");
    g_form.clickFraction = 0.4f;
    FocusField(ToolHit::kFieldMinutes);
    FocusField(ToolHit::kFieldMessage);
    CHECK(g_form.clickFraction < 0.0f && g_form.message.caret == 3);
    FocusField(ToolHit::kFieldMinutes);
    Type(L"4");
    FormKeyDown(VK_RETURN, false, false);   // with one digit it is done too
    CHECK(ToolsNow().timer.duration == ToolMs((4 * 60 + g_form.seconds.Value()) * 1000));
    ResetTimer();
}
// A time that has passed goes to the next day by itself, until the day is picked by hand.
void ADayFollowsTheTime() {
    using namespace Tools;
    const auto at = [](int day, int h, int m) { return UnixFromLocal({2026, 3, 0, static_cast<WORD>(day), static_cast<WORD>(h), static_cast<WORD>(m), 0, 0}); };
    const auto next = [&](int today, int h, int m) { return static_cast<int>(ToolForm::DayFor(h, m, at(today, 10, 30)).wDay); };   // the 10th is a Tuesday
    CHECK(next(10, 12, 45) == 10 && next(10, 0, 45) == 11 && next(10, 10, 30) == 11);

    Settings s;
    OpenReminderForm(0, s);
    const SYSTEMTIME today = Today(), now = LocalFromUnix(UnixNowSeconds());
    if (now.wHour > 0 && now.wHour < 23) {
        g_form.SetTimeOfDay(now.wHour - 1, 0);
        g_form.Settle();
        CHECK(SameDay(g_form.day, AddDays(today, 1)) && g_form.Ready() && !g_form.Passed());
        g_form.SetTimeOfDay(23, 59);
        g_form.Settle();
        CHECK(SameDay(g_form.day, today));
        g_form.SetTimeOfDay(now.wHour - 1, 0);
        PickDay(today);
        g_form.Settle();
        CHECK(SameDay(g_form.day, today) && g_form.Passed());
        SubmitForm();
        CHECK(g_ui.page == ToolPage::kReminderForm && g_form.refusedAt > 0.0);
        PickSoon(0);                         // and that one is always to come
        CHECK(g_form.Ready() && !g_form.dayPicked);
    }
    // One that is being changed stays on its day.
    ToolsNow().reminders = {{.id = 77, .dueUnix = UnixNowSeconds() + 3 * 86400}};
    OpenReminderForm(77, s);
    g_form.SetTimeOfDay(0, 5);
    g_form.Settle();
    CHECK(SameDay(g_form.day, LocalFromUnix(ToolsNow().reminders[0].dueUnix)));
    PickSoon(1);
    g_form.Settle();
    CHECK(std::llabs(g_form.Due() - UnixNowSeconds() - 3600) <= 60);
    ToolsNow().reminders.clear();
    // While it is typed, the day stays: 12:45 is over until the P comes.
    OpenReminderForm(0, s);
    if (now.wHour > 0 && now.wHour < 12) {
        FocusField(ToolHit::kFieldHours);
        Type(L"1200");
        g_form.Settle();
        CHECK(SameDay(g_form.day, today) && !g_form.Passed() && g_form.CanFinish());
        Type(L"p");
        g_form.typedAt = -10.0;   // a moment later
        g_form.Settle();
        CHECK(SameDay(g_form.day, today) && g_form.Ready());
        Type(L"a");
        SubmitForm();             // at once
        CHECK(ToolsNow().reminders.size() == 1 && SameDay(LocalFromUnix(ToolsNow().reminders[0].dueUnix), AddDays(today, 1)));
        ToolsNow().reminders.clear();
    }
    // Halfway through a number nothing is decided yet.
    OpenReminderForm(0, s);
    const SYSTEMTIME was = g_form.day;
    FocusField(ToolHit::kFieldHours);
    Type(L"1");
    g_form.Settle();
    CHECK(SameDay(g_form.day, was) && g_form.CanFinish());
    CloseForm();
}
// 12 or 24 hours is what the clock on the island shows, also when that is changed while the form is open.
void TheFormFollowsTheClock() {
    using namespace Tools;
    CHECK(!Shows24Hours(L"h:mm tt") && Shows24Hours(L"HH:mm") && Shows24Hours(L"H'h'mm") && !Shows24Hours(L"tt h:mm 'H'"));
    Settings s;
    s.clockFollowSystem = false;
    OpenReminderForm(0, s);
    CHECK(g_form.use12);
    g_form.SetTimeOfDay(15, 5);
    g_form.UseClock(false);
    CHECK(!g_form.use12 && g_form.hours.text == L"15" && g_form.minutes.text == L"05");
    FocusField(ToolHit::kFieldHours);
    Type(L"2");
    g_form.UseClock(true);   // halfway through a number
    CHECK(g_form.use12 && g_form.hours.text == L"2" && !g_form.pm);
    g_form.SetTimeOfDay(0, 30);
    g_form.UseClock(false);
    CHECK(g_form.hours.text == L"00");
    s.clockFollowSystem = true;
    const std::wstring island = FormatIslandTime({2026, 3, 2, 10, 15, 30, 0, 0}, true, false, false);
    CHECK(Uses12Hours(s) == !island.contains(L"15"));
    CloseForm();
}
void ATimeIsPasted() {
    using namespace Tools;
    Settings s;
    s.clockFollowSystem = false;
    OpenReminderForm(0, s);
    PasteTime(L"3:30 PM");
    CHECK(g_form.HourOfDay() == 15 && g_form.minutes.Value() == 30);
    PasteTime(L"8:15 p.m.");
    CHECK(g_form.HourOfDay() == 20 && g_form.minutes.Value() == 15);
    PasteTime(L"17:05");
    CHECK(g_form.HourOfDay() == 17 && g_form.minutes.Value() == 5);
    PasteTime(L"12:10 am");
    CHECK(g_form.HourOfDay() == 0);
    PasteTime(L"no time");
    PasteTime(L"99:99");
    CHECK(g_form.HourOfDay() == 0 && g_form.minutes.Value() == 10);
    OpenTimer(true);
    PasteTime(L"1:02:03");
    CHECK(g_form.Length() == ToolMs(3723000));
    PasteTime(L"4:05");
    CHECK(g_form.Length() == ToolMs(245000));
    CloseForm();
}

// The weather may be read before midnight and looked at after it.
void TheForecastSurvivesMidnight() {
    Settings s;
    s.clockFollowSystem = false, s.use24HourClock = true;
    SYSTEMTIME utc;
    GetSystemTime(&utc);
    AppState state;
    RenderCore core;
    Weather::View view(core);
    const auto at = [&](int local, int daysSince) {   // the strip when it is that late there
        Weather::State w;
        w.hasData = true, w.lastUpdated = NowSeconds(), w.sun.fill({420, 1080}), w.hourCount = 6;
        w.utcOffsetMin = local - (utc.wHour * 60 + utc.wMinute);
        w.day = Weather::TimeThere(w.utcOffsetMin).day - daysSince;
        for (int i = 0; i < 6; ++i) w.hours[static_cast<size_t>(i)] = {.minutes = 1440 + 180 * i, .code = 113, .temp = {10.0f}, .chanceRain = i == 1 ? 90 : 0};
        state.weather.Set(w);
        std::wstring strip;
        for (const Weather::HourView& h : view.BuildCard(state, s, 0.0).hours) strip += (h.event ? h.temp : h.time) + L" ";
        return strip + L"| " + view.RainAlertLabel(w, s, NowSeconds());
    };
    CHECK(at(1410, 0) == L"00:00 03:00 06:00 Sunrise 09:00 12:00 15:00 | Rain 03:00");
    CHECK(at(20, 1) == at(1410, 0));
}
void TheCardsTickOncePerSecond() {
    Tools::State tools;
    const Tools::ToolClock::time_point now = Tools::ToolClock::now();
    CHECK(Tools::View::ToNextSecond(tools, now) == kForever);
    tools.timer.phase = Tools::TimerState::Phase::Paused, tools.timer.left = Tools::ToolMs(5000), tools.stopwatch.banked = Tools::ToolMs(700);
    CHECK(Tools::View::ToNextSecond(tools, now) == kForever);   // paused, nothing on them changes
    tools.timer.phase = Tools::TimerState::Phase::Running, tools.timer.endsAt = now + Tools::ToolMs(5250);
    CHECK(std::fabs(Tools::View::ToNextSecond(tools, now) - 0.251) < 1e-6);
    tools.stopwatch.running = true, tools.stopwatch.startedAt = now - Tools::ToolMs(200);
    CHECK(std::fabs(Tools::View::ToNextSecond(tools, now) - 0.101) < 1e-6);
}
int main() {
    TabLightsTheName();
    ATimerKeepsItsName();
    ATimeIsTypedKeyByKey();
    ANumberTakenOutComesBack();
    ADayFollowsTheTime();
    TheFormFollowsTheClock();
    ATimeIsPasted();
    Settings quiet;
    quiet.toolSound = false;   // what rings here must not be heard
    g_publishedSettings = std::make_shared<Settings>(quiet);
    AnAnimatedValueKnowsWhetherItWasOnScreen();
    BoxesShareOutTheirRoom();
    ATimerIsTyped();
    ANumberTurnsLikeAWheel();
    TheTwelveHourClock();
    ATypedTimeTakesTheSoonerHalf();
    APickedHalfStays();
    MidnightIsNotNoon();
    AReminderIsSavedChangedAndDeleted();
    AFullListTakesNoMore();
    TheIslandOpensWhereItWasLeft();
    TheClockStandsInForAPausedPlayer();
    APausedPlayerGoneToIsRemembered();
    MusicWaitsUntilTheIslandHasClosed();
    TabReachesTheMonthsButtons();
    TabGoesThroughTheTimersPage();
    ManyZonesAreCheap();
	DueDaysHaveNames();
    TheTabIsForgottenAfterAWhile();
    TheTwoTimesTickTogether();
    MoreTimeForATimer();
    APausedTimerLeavesThePill();
    SnoozingAndDismissing();
    PickingADay();
    TabReachesTheButtons();
    TickingOffAReminder();
    SoonIsWhatItSays();
    AVisitToTheTimerLeavesThePageAlone();
    AnUnfinishedReminderIsKept();
    TheMusicStopsWithTheSong();
    ASleepyPlayerIsAskedAgain();
    SlidersGlide();
    ListsScroll();
    TheSmallPillComesOutFromBehind();
    SoundsGetQuieter();
    ASoundSaysHowLongItIs();
    APickedSoundIsFound();
    TheAlarmPlaysAgain();
    WindowsOwnSoundsWork();
    TheForecastSurvivesMidnight();
    TheCardsTickOncePerSecond();
    TimerDigitsAreTheSameWidth();
    TheFontGoesByTheSizeSetting();
    std::printf(g_failures ? "%d check(s) failed\n" : "all tool tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
