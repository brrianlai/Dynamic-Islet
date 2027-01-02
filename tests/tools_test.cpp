// Tests for the timer and reminder forms, the tab memory, the pill pair and the sound volume (see build/build.py --test).
void OpenMenu(POINT, const Settings&, MenuBuild, std::function<void()>) {}   // the window it opens isn't in this test
// The timer, stopwatch and reminders are in the state the clicks change.
Tools::State& ToolsNow() { return StateStore::app.tools.Edit(); }

void Type(const wchar_t* text) { for (; *text; ++text) Tools::FormChar(*text); }

// The light is on the name only when Tab went there. What the pointer rests on doesn't light up as the keys leave it.
void TabLightsTheName() {
	using namespace Tools;
	OpenEditor(0);
	CHECK(g_form.focus == ToolHit::kFieldName && !g_form.tabbed);
	g_store.pointer.hovered = Spot{HitKind::Tool, ToolHit::kFieldName};
	FocusNextField(1);
	CHECK(g_form.focus != ToolHit::kFieldName && g_store.pointer.hovered.Value() == Spot{});
	FocusNextField(-1);
	CHECK(g_form.focus == ToolHit::kFieldName && g_form.tabbed);
	FocusField(ToolHit::kFieldName);   // clicked
	CHECK(!g_form.tabbed);
	GoBack();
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
    GoBack();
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
    Tools::GoBack();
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
    Tools::GoBack();
}
// The Date & time page of a new reminder, with the clock set to 12 or 24 hours.
void OpenWhenFor(bool use12, bool time = true) {
	Settings s = *CurrentSettings();
	s.clockFollowSystem = false;
	s.use24HourClock = !use12;
	g_publishedSettings = std::make_shared<Settings>(s);
	Tools::g_editor = {};
	Tools::OpenEditor(0);
	Tools::OpenWhen(time);
}
void CloseAll() {
	using namespace Tools;
	while (g_ui.page != ToolPage::kGrid) GoBack();
	g_editor = {};
}
void TheTwelveHourClock() {
	using namespace Tools;
	OpenWhenFor(true);
	CHECK(g_form.use12);
	for (int h = 0; h < 24; ++h) {
		g_form.SetTimeOfDay(h * 60 + 5);
		CHECK(g_form.HourOfDay() == h);
	}
	g_form.hours.Set(L"15");   // typed the 24-hour way
	g_form.Tidy();
	CHECK(g_form.hours.text == L"3" && g_form.pm);
	g_form.focus = ToolHit::kFieldHours;
	Type(L"a");
	CHECK(!g_form.pm && g_form.HourOfDay() == 3 && g_form.focus == ToolHit::kAmPm);
	FocusField(ToolHit::kFieldHours);
	g_form.SetTimeOfDay(23 * 60);
	g_form.Nudge(1);
	CHECK(g_form.HourOfDay() == 0);
	CloseAll();
}
// The half that shows stays for whatever time comes next without one of its own.
void APickedHalfStays() {
	using namespace Tools;
	const auto now = [] { g_form.Tidy(); return g_form.HourOfDay() * 100 + g_form.minutes.Value(); };
	for (const bool afternoon : {false, true}) {
		OpenWhenFor(true);
		FocusField(ToolHit::kFieldHours);
		Type(afternoon ? L"p" : L"a");
		PasteTime(L"3:30");
		CHECK(now() == (afternoon ? 1530 : 330));
		FocusField(ToolHit::kFieldHours);
		Type(L"0445");
		CHECK(now() == (afternoon ? 1645 : 445));
		PasteTime(afternoon ? L"3:30 am" : L"3:30 PM");   // what the text says goes first
		CHECK(now() == (afternoon ? 330 : 1530));
		PasteTime(L"17:05");                              // and then a 24-hour time
		CHECK(now() == 1705);
		PasteTime(L"12:00 am");
		CHECK(now() == 0);
		PasteTime(L"12:00 pm");
		CHECK(now() == 1200);
		CloseAll();
	}
}
// 00 is midnight also on a 12-hour clock, pasted or typed, whatever time of day it is now.
void MidnightIsNotNoon() {
	using namespace Tools;
	for (const bool pasted : {true, false}) {
		OpenWhenFor(true);
		FocusField(ToolHit::kFieldHours);
		Type(L"p");
		if (pasted) PasteTime(L"00:30");
		else FocusField(ToolHit::kFieldHours), Type(L"0030");
		SubmitForm();
		const SYSTEMTIME due = LocalFromUnix(g_editor.Due());
		CHECK(due.wHour == 0 && due.wMinute == 30 && g_editor.Due() > UnixNowSeconds());
		CloseAll();
	}
}
int64_t FirstReminder() {
    const std::vector<Tools::Reminder> list = Tools::UpcomingReminders(ToolsNow());
    return list.empty() ? 0 : list[0].id;
}
// It waits in the full list, and makes room for the next one on the card and under the calendar.
void AnOpenedReminderIsNotTheNextOne() {
    const int64_t now = UnixNowSeconds();
    Tools::State tools;
    tools.reminders = {{.id = 2, .dueUnix = now + 90000}, {.id = 1, .dueUnix = now - 86400, .seen = true}, {.id = 3, .dueUnix = now - 5, .firing = true}};
    const auto ids = [](const std::vector<Tools::Reminder>& list) {
        std::vector<int64_t> out;
        for (const Tools::Reminder& r : list) out.push_back(r.id);
        return out;
    };
    CHECK((ids(Tools::UpcomingReminders(tools)) == std::vector<int64_t>{3, 2}) && (ids(Tools::RemindersInOrder(tools)) == std::vector<int64_t>{1, 3, 2}));
}
void AnOpenedReminderIsNoLongerNow() {
	const int64_t due = UnixNowSeconds() - 3 * 86400;
	CHECK(Tools::DescribeWait(Tools::Reminder{.id = 1, .dueUnix = due}) == L"Now");
	CHECK(Tools::DescribeWait(Tools::Reminder{.id = 1, .dueUnix = due, .seen = true}).empty());
}
// One without a date is at the end of the list, and never comes up. One for a day shows no time, and is there all day.
void ADateAndATimeCanBeLeftOut() {
	using namespace Tools;
	const Settings s;
	const SYSTEMTIME today = Today();
	State tools;
	tools.reminders = {{.id = 1}, {.id = 2, .dueUnix = UnixNowSeconds() + 90000}, {.id = 3, .dueUnix = UnixAt(today, 0), .allDay = true, .seen = true},
					   {.id = 4, .dueUnix = UnixAt(AddDays(today, -1), 0), .allDay = true, .seen = true}};
	const auto ids = [](const std::vector<Reminder>& list) {
		std::vector<int64_t> out;
		for (const Reminder& r : list) out.push_back(r.id);
		return out;
	};
	CHECK((ids(RemindersInOrder(tools)) == std::vector<int64_t>{4, 3, 2, 1}) && (ids(UpcomingReminders(tools)) == std::vector<int64_t>{3, 2}));
	CHECK(DescribeDue(tools.reminders[0], s).empty() && DescribeWait(tools.reminders[0]).empty());
	CHECK(DescribeDue(tools.reminders[2], s) == L"Today" && DescribeDueShort(tools.reminders[2], s) == L"Today" && DescribeWait(tools.reminders[2]).empty());
}
void AReminderIsSavedChangedAndDeleted() {
	using namespace Tools;
	g_ui.loaded = true;
	ToolsNow().reminders.clear();
	OpenEditor(0);
	SubmitForm();
	CHECK(ToolsNow().reminders.empty() && NowSeconds() - g_form.refusedAt < 1.0);   // it needs a name
	Type(L" stretch ");
	SubmitForm();
	CHECK(ToolsNow().reminders.size() == 1 && ToolsNow().reminders[0].message == L"stretch" && !ToolsNow().reminders[0].Dated());   // and nothing else
	CHECK(g_ui.page == ToolPage::kReminders && !OnEditor() && g_ui.found.id == ToolsNow().reminders[0].id);
	const int64_t id = ToolsNow().reminders[0].id;
	OpenEditor(id);
	CHECK(OnEditor() && g_editor.name.text == L"stretch" && !g_editor.day && !g_editor.minute);
	g_editor.SetWhen(AddDays(Today(), 1), {});
	SubmitForm();
	CHECK(ToolsNow().reminders[0].allDay && ToolsNow().reminders[0].dueUnix == UnixAt(AddDays(Today(), 1), kAllDayHour * 60));
	OpenEditor(id);
	CHECK(g_editor.day && !g_editor.minute);
	g_editor.SetWhen(g_editor.day, 20 * 60 + 15);
	SubmitForm();
	CHECK(!ToolsNow().reminders[0].allDay && ToolsNow().reminders[0].dueUnix == UnixAt(AddDays(Today(), 1), 20 * 60 + 15));
	OpenEditor(id);
	DeleteWritten();
	CHECK(g_ui.page == ToolPage::kReminders && !OnEditor() && ToolsNow().reminders.size() == 1 && ToolsNow().reminders[0].removed);   // for a moment
	CloseAll();
}
// Only its name is changed: when it was due stays, to the second, and it doesn't ring again.
void ARenamedReminderStaysWhereItWas() {
	using namespace Tools;
	const int64_t due = UnixNowSeconds() - 86400 - 17;
	ToolsNow().reminders = {{.id = 9, .dueUnix = due, .message = L"Call", .seen = true}};
	OpenEditor(9);
	Type(L" Ann");
	SubmitForm();
	const Reminder& r = ToolsNow().reminders[0];
	CHECK(r.message == L"Call Ann" && r.dueUnix == due && r.seen);
	ToolsNow().reminders.clear();
	CloseAll();
}
// A click beside what is being written keeps it, and so does a click on another reminder. Without a name, there is nothing
// to keep.
void AClickBesideKeepsWhatWasWritten() {
	using namespace Tools;
	const Settings s;
	ToolsNow().reminders = {{.id = 1, .dueUnix = UnixNowSeconds() + 90000, .message = L"One"}};
	OpenEditor(0);
	RunToolHit(ToolHit::kReminderList, s);
	CHECK(!OnEditor() && ToolsNow().reminders.size() == 1);
	OpenEditor(0);
	Type(L"Two");
	RunToolHit(ToolHit::kReminderList, s);
	CHECK(!OnEditor() && ToolsNow().reminders.size() == 2);
	OpenEditor(0);
	Type(L"Three");
	RunToolHit(ToolHit::kReminderFirst, s, 1);
	CHECK(ToolsNow().reminders.size() == 3 && OnEditor() && g_editor.id == 1 && g_editor.name.text == L"One");
	RunToolHit(ToolHit::kReminderNew, s);   // it is a cross now
	CHECK(!OnEditor() && ToolsNow().reminders.size() == 3);
	OpenEditor(1);
	RunToolHit(ToolHit::kReminderTick, s, 1);
	CHECK(!OnEditor());                     // ticked off meanwhile
	ToolsNow().reminders.clear();
	CHECK(OnEditor());                      // an empty list has the row from the start
	CloseAll();
}
// With no room for one more, no new one can be started. One that is there can still be changed.
void AFullListTakesNoMore() {
	using namespace Tools;
	const Settings s;
	g_ui.loaded = true;
	const int64_t later = UnixNowSeconds() + 9000;
	ToolsNow().reminders.clear();
	for (size_t i = 0; i < kMaxReminders; ++i) Do(ReminderSaved{0, later, L"a"});
	OpenReminders();
	RunToolHit(ToolHit::kReminderNew, s);
	CHECK(!OnEditor());
	RunToolHit(ToolHit::kReminderFirst, s, FirstReminder());
	CHECK(OnEditor());
	Type(L"b");
	SubmitForm();
	CHECK(ToolsNow().Full() && std::ranges::count(ToolsNow().reminders, L"ab", &Reminder::message) == 1);
	ToolsNow().reminders.pop_back();
	RunToolHit(ToolHit::kReminderNew, s);
	CHECK(OnEditor());
	ToolsNow().reminders.clear();
	CloseAll();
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
	using namespace Tools;
	const Settings s;
	const auto at = [](int64_t unix) { return Reminder{.id = 1, .dueUnix = unix}; };
	const SYSTEMTIME today = Today(), later = AddDays(today, 5);
	CHECK(DescribeDueShort(at(UnixFromLocal(AddDays(today, 1))), s).starts_with(L"Tomorrow, "));
	CHECK(DescribeDue(at(UnixNowSeconds()), s).starts_with(L"Today, "));
	CHECK(DescribeDueShort(at(UnixFromLocal(later)), s) == DescribeDay(later));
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
	using namespace Tools;
	const Settings s;
	const SYSTEMTIME today = Today();
	OpenWhenFor(true, false);
	CHECK(OnToolForm() && SameDay(*g_form.day, today) && !g_form.timed && g_form.month.count == ThisMonth().count);
	FormKeyDown(VK_UP, false, false);
	CHECK(SameDay(*g_form.day, today));   // never into the past
	FormKeyDown(VK_DOWN, false, false);
	CHECK(SameDay(*g_form.day, AddDays(today, 7)) && g_form.tabbed);
	PickDay({2028, 1, 0, 31, 12, 0, 0, 0});
	FormKeyDown(VK_NEXT, false, false);
	CHECK(g_form.day->wMonth == 2 && g_form.day->wDay == 29);
	MoveMonth(-2);
	CHECK(g_form.month.Year() == 2027 && g_form.month.Month() == 12 && g_form.day->wMonth == 2);   // only looked at
	RunToolHit(ToolHit::kDayFirst + 24, s);
	CHECK(g_ui.page == ToolPage::kWhen && g_form.day->wYear == 2027 && g_form.day->wMonth == 12 && g_form.day->wDay == 24);
	FormKeyDown(VK_ESCAPE, false, false);   // one page at a time, and as it was
	CHECK(OnEditor() && !g_editor.day && g_form.focus == ToolHit::kFieldName);
	OpenWhen(false);
	StepDay(1);
	FormKeyDown(VK_RETURN, false, false);
	CHECK(OnEditor() && SameDay(*g_editor.day, AddDays(today, 1)) && !g_editor.minute);
	CloseAll();
	CHECK(g_ui.page == ToolPage::kGrid);
}
// A time needs a day, and without a day there is no time.
void TheSwitchesGoTogether() {
	using namespace Tools;
	const Settings s;
	OpenWhenFor(true, false);
	RunToolHit(ToolHit::kDateSwitch, s);
	CHECK(!g_form.day && !g_form.timed);
	RunToolHit(ToolHit::kTimeSwitch, s);
	CHECK(g_form.day && g_form.timed);
	RunToolHit(ToolHit::kDateSwitch, s);
	CHECK(!g_form.day && !g_form.timed);
	SubmitForm();
	CHECK(OnEditor() && !g_editor.day && !g_editor.minute && g_editor.Due() == 0);
	CloseAll();
}
// Tab goes through the row that is written in, and through the Date & time page. Space and Enter press what it is on.
void TabReachesTheButtons() {
	using namespace Tools;
	using namespace Tools::ToolHit;
	const auto press = [](WPARAM key, bool shift = false) { FormKeyDown(key, false, shift); return g_form.focus; };
	ToolsNow().reminders.clear();
	OpenReminders();
	for (const int id : {kChipDate, kChipTime, kBack, kFieldName}) CHECK(press(VK_TAB) == id);   // it begins at the name
	FocusField(kFieldName);
	Type(L"Milk");
	for (const int id : {kChipDate, kChipTime, kBack, kSubmit, kFieldName}) CHECK(press(VK_TAB) == id);
	press(VK_TAB, true);
	press(VK_RETURN);
	CHECK(ToolsNow().reminders.size() == 1);
	OpenEditor(ToolsNow().reminders[0].id);
	for (const int id : {kDelete, kChipDate, kChipTime, kBack, kSubmit, kFieldName}) CHECK(press(VK_TAB) == id);
	CancelEditor();
	OpenEditor(0);
	CHECK(press(VK_TAB, true) == kReminderNew);

	OpenWhenFor(true);
	PickDay(Today());
	FocusField(kDayFirst);
	for (const int id : {kBack, kMonthNext, kSubmit, kDateSwitch, kTimeSwitch, kFieldHours, kFieldMinutes, kAmPm, kDayFirst}) CHECK(press(VK_TAB) == id);   // this month there is none before
	FocusField(kMonthNext);
	press(VK_RETURN);
	CHECK(g_form.month.count == ThisMonth().count + 1 && press(VK_TAB, true) == kMonthBack);
	press(VK_SPACE);
	CHECK(g_form.month.count == ThisMonth().count);
	FocusField(kTimeSwitch);
	press(VK_SPACE);
	CHECK(!g_form.timed && press(VK_TAB) == kDayFirst);
	ToolsNow().reminders.clear();
	CloseAll();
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
    Tools::GoBack();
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
    ToolsNow().reminders = {{.id = 1, .dueUnix = UnixNowSeconds() + 500, .message = L"a"}, {.id = 2, .dueUnix = UnixNowSeconds() + 100, .message = L"b"}};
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
    CHECK(Tools::DescribeWait(UnixNowSeconds() + 3590) == L"In 1 hour" && Tools::DescribeDueShort({.id = 1, .dueUnix = UnixNowSeconds() + 3590}, s) == L"In 1 hour" && !Tools::DescribeDue({.id = 1, .dueUnix = UnixNowSeconds() + 700}, s).starts_with(L"In"));
}
// The pull-downs: what each choice picks, and which one has the check.
void ThePullDownsPickADateAndATime() {
	using namespace Tools;
	const Settings s;
	const auto pick = [](const MenuItems& items, std::wstring_view label) {
		const auto item = std::ranges::find(items, label, &MenuItem::label);
		CHECK(item != items.end() && !item->stays);
		if (item != items.end()) item->run();
	};
	const auto checked = [](const MenuItems& items) {
		std::vector<std::wstring> out;
		for (const MenuItem& item : items) if (item.checked) out.push_back(item.label);
		return out;
	};
	const auto only = [](const wchar_t* label) { return std::vector<std::wstring>{label}; };
	ToolsNow().reminders.clear();
	OpenReminders();
	CHECK(checked(DateItems()) == only(L"None") && checked(TimeItems(s)) == only(L"None"));
	pick(DateItems(), L"Tomorrow");
	CHECK(SameDay(*g_editor.day, AddDays(Today(), 1)) && !g_editor.minute && checked(DateItems()) == only(L"Tomorrow"));
	pick(TimeItems(s), L"Evening");
	CHECK(g_editor.minute == 18 * 60 && g_editor.Due() == UnixAt(AddDays(Today(), 1), 18 * 60) && checked(TimeItems(s)) == only(L"Evening"));
	pick(DateItems(), L"Next week");
	CHECK(g_editor.day->wDayOfWeek == 1 && EarlierDay(Today(), *g_editor.day) && g_editor.minute == 18 * 60 && checked(DateItems()).size() == 1);
	const MenuItems days = DateItems();
	const auto weekend = std::ranges::find_if(days, [](const MenuItem& item) { return item.label.ends_with(L"weekend"); });
	weekend->run();
	CHECK(g_editor.day->wDayOfWeek == 6 && EarlierDay(AddDays(Today(), 1), *g_editor.day));
	g_editor.SetWhen(AddDays(Today(), 40), 7 * 60 + 5);
	CHECK(checked(DateItems()) == only(L"Custom") && checked(TimeItems(s)) == only(L"Custom"));
	pick(TimeItems(s), L"Custom");
	CHECK(g_ui.page == ToolPage::kWhen && g_form.MinuteOfDay() == 7 * 60 + 5 && SameDay(*g_form.day, AddDays(Today(), 40)));
	GoBack();
	pick(DateItems(), L"None");
	CHECK(!g_editor.day && !g_editor.minute);
	pick(TimeItems(s), L"In 1 hour");
	const int64_t wait = g_editor.Due() - UnixNowSeconds();
	CHECK(g_editor.day && wait > 3530 && wait <= 3600);
	CloseAll();
}
// A time that is over today goes on to tomorrow. Without a time, today stays.
void APassedTimeGoesToTheNextDay() {
	using namespace Tools;
	const SYSTEMTIME today = Today(), now = LocalFromUnix(UnixNowSeconds());
	if (MinuteOf(now) < 2 || MinuteOf(now) > kDayMin - 3) return;   // too close to midnight to tell
	g_editor = {};
	g_editor.SetWhen({}, MinuteOf(now) - 2);
	CHECK(SameDay(*g_editor.day, AddDays(today, 1)));
	g_editor.SetWhen(today, MinuteOf(now) - 2);
	CHECK(SameDay(*g_editor.day, AddDays(today, 1)));
	g_editor.SetWhen({}, MinuteOf(now) + 2);
	CHECK(SameDay(*g_editor.day, today));
	g_editor.SetWhen(today, {});
	CHECK(SameDay(*g_editor.day, today));
	g_editor.SetWhen(AddDays(today, -3), {});   // as it was before its time was taken away
	CHECK(SameDay(*g_editor.day, today));
	g_editor = {};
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
// What was being written is there again after the island went somewhere else by itself, or the page was left. Esc drops it.
void AnUnfinishedReminderIsKept() {
	using namespace Tools;
	const Settings s;
	g_publishedSettings = std::make_shared<Settings>(s);
	g_editor = {};
	ToolsNow().reminders = {{.id = 5, .dueUnix = UnixNowSeconds() + 90000, .message = L"Old"}};
	GoToTab(Tab::Control);
	OpenEditor(0);
	Type(L"Milk");
	StartTimer(ToolMs(600000), L"");
	VisitTool({ToolHere::What::Timer}, s);   // the pointer comes to the timer beside the island
	CHECK(g_ui.page == ToolPage::kTimer && !OnToolForm());
	SettleClosedTab(s, 0.0);
	SettleClosedPage();
	CHECK(OnEditor() && g_editor.name.text == L"Milk");
	FormKeyDown(VK_END, false, false);
	Type(L"!");
	CHECK(g_editor.name.text == L"Milk!");
	// The same from its Date & time page, which the timer takes over.
	OpenWhen(true);
	VisitTool({ToolHere::What::Timer}, s);
	ResetTimer();
	FollowTimer();
	SettleClosedPage();
	CHECK(OnEditor() && g_editor.name.text == L"Milk!");
	GoBack();
	CHECK(g_ui.page == ToolPage::kGrid);
	RunToolHit(ToolHit::kReminders, s);
	CHECK(OnEditor() && g_editor.name.text == L"Milk!");
	FormKeyDown(VK_ESCAPE, false, false);
	CHECK(g_ui.page == ToolPage::kReminders && !OnEditor());
	OpenEditor(0);
	CHECK(g_editor.name.text.empty());
	// One that is only being changed is not.
	CancelEditor();
	OpenEditor(5);
	Type(L"er");
	GoBack();
	OpenReminders();
	CHECK(!OnEditor() && ToolsNow().reminders[0].message == L"Old");
	ToolsNow().reminders.clear();
	CloseAll();
}
// Snoozed from its alert meanwhile, it keeps its new time under a new name.
void ASnoozeStaysWhileItsReminderIsWritten() {
	using namespace Tools;
	const int64_t later = UnixNowSeconds() + 600;
	ToolsNow().reminders = {{.id = 5, .dueUnix = UnixNowSeconds() - 5, .message = L"Old", .firing = true}};
	GoToTab(Tab::Control);
	OpenEditor(5);
	Type(L"er");
	ToolsNow().reminders[0].dueUnix = later, ToolsNow().reminders[0].firing = false;
	FollowReminder();
	CHECK(OnEditor() && g_editor.name.text == L"Older" && g_editor.minute == MinuteOf(LocalFromUnix(later)));
	SaveReminder();
	CHECK(ToolsNow().reminders[0].message == L"Older" && ToolsNow().reminders[0].dueUnix == later);
	// A time that was picked counts.
	OpenEditor(5);
	g_editor.SetWhen(AddDays(Today(), 3), 600);
	ToolsNow().reminders[0].dueUnix = later + 600;
	SaveReminder();
	CHECK(ToolsNow().reminders[0].dueUnix == UnixAt(AddDays(Today(), 3), 600));
	ToolsNow().reminders.clear();
	CloseAll();
}
// The same with its Date & time page open: untouched, it shows the new time, and its check mark changes nothing.
void ASnoozeStaysOnTheDateAndTimePage() {
	using namespace Tools;
	const int64_t now = UnixNowSeconds(), later = now + 617;
	const auto open = [&](Reminder r, bool time) {
		r.id = 5, r.message = L"Old", r.firing = true;
		ToolsNow().reminders = {r};
		g_editor = {};
		GoToTab(Tab::Control);
		OpenEditor(5);
		OpenWhen(time);
	};
	const auto snooze = [&] {
		Reminder& r = ToolsNow().reminders[0];
		r.dueUnix = later, r.firing = r.allDay = false;
		FollowReminder();
	};
	const auto due = [] { return ToolsNow().reminders[0].dueUnix; };
	// Due just now, since yesterday, and for a day without a time, where the page opens with another one than it has.
	for (const Reminder& r : {Reminder{.dueUnix = now - 5}, Reminder{.dueUnix = now - 86400}, Reminder{.dueUnix = now - 5, .allDay = true}}) {
		for (const bool time : {false, true}) {
			open(r, time);
			snooze();
			CHECK(g_form.timed && g_form.MinuteOfDay() == MinuteOf(LocalFromUnix(later)) && SameDay(*g_form.day, LocalFromUnix(later)));
			SubmitForm();
			SaveReminder();
			CHECK(due() == later && !ToolsNow().reminders[0].allDay);
		}
	}
	// What was picked there counts, before the snooze and after it.
	const SYSTEMTIME day = AddDays(Today(), 3);
	for (const bool before : {false, true}) {
		open({.dueUnix = now - 5}, false);
		if (!before) snooze();
		PickDay(day);
		g_form.SetTimeOfDay(600);
		if (before) snooze();
		SubmitForm();
		SaveReminder();
		CHECK(due() == UnixAt(day, 600));
	}
	// Left with the cross, it is the new time too.
	open({.dueUnix = now - 5}, false);
	PickDay(day);
	snooze();
	GoBack();
	SaveReminder();
	CHECK(due() == later);
	// A time that is only suggested is taken with the check mark.
	ToolsNow().reminders = {{.id = 5, .message = L"Old"}};
	OpenEditor(5);
	OpenWhen(true);
	SubmitForm();
	SaveReminder();
	CHECK(due() > now && !ToolsNow().reminders[0].allDay);
	ToolsNow().reminders.clear();
	CloseAll();
}
// What was written in a reminder goes with it, also from its Date & time page.
void AReminderThatGoesTakesItsEditorAlong() {
	using namespace Tools;
	for (const bool when : {false, true}) for (const bool others : {false, true}) {
		ToolsNow().reminders = {{.id = 5, .dueUnix = UnixNowSeconds() + 90000, .message = L"Old"}};
		if (others) ToolsNow().reminders.push_back({.id = 6, .message = L"Other"});
		GoToTab(Tab::Control);
		OpenEditor(5);
		if (when) OpenWhen(false);
		std::erase_if(ToolsNow().reminders, [](const Reminder& r) { return r.id == 5; });
		FollowReminder();
		CHECK(g_ui.page == ToolPage::kReminders && OnEditor() == !others && g_editor.name.text.empty() && !g_editor.day && g_editor.id == 0);
		CHECK(g_form.focus == (others ? 0 : ToolHit::kFieldName));
		const size_t left = ToolsNow().reminders.size();
		SaveReminder();
		CHECK(ToolsNow().reminders.size() == left);
	}
	// Also as its page is confirmed.
	ToolsNow().reminders = {{.id = 5, .dueUnix = UnixNowSeconds() + 90000, .message = L"Old"}};
	OpenEditor(5);
	OpenWhen(false);
	PickDay(AddDays(Today(), 3));
	ToolsNow().reminders.clear();
	SubmitForm();
	CHECK(OnEditor() && !g_editor.Begun() && g_form.focus == ToolHit::kFieldName);
	// A new one that was begun isn't anyone else's.
	OpenEditor(0);
	Type(L"Milk");
	FollowReminder();
	CHECK(g_editor.name.text == L"Milk");
	ToolsNow().reminders.clear();
	CloseAll();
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
    GoBack();
}
// What a time turns into, key by key. Each key either fills a number or goes on to the next.
void ATimeIsTypedKeyByKey() {
	using namespace Tools;
	const auto typed = [](bool use12, const wchar_t* keys) {
		OpenWhenFor(use12);
		g_form.SetTimeOfDay(11 * 60);
		FocusField(ToolHit::kFieldHours);
		Type(keys);
		g_form.Tidy();
		const std::wstring now = g_form.hours.text + L":" + g_form.minutes.text + (use12 ? (g_form.pm ? L" PM" : L" AM") : L"");
		CloseAll();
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
// 12 or 24 hours is what the clock on the island shows, also when that is changed while the page is open.
void TheFormFollowsTheClock() {
	using namespace Tools;
	CHECK(!Shows24Hours(L"h:mm tt") && Shows24Hours(L"HH:mm") && Shows24Hours(L"H'h'mm") && !Shows24Hours(L"tt h:mm 'H'"));
	OpenWhenFor(true);
	CHECK(g_form.use12);
	g_form.SetTimeOfDay(15 * 60 + 5);
	g_form.UseClock(false);
	CHECK(!g_form.use12 && g_form.hours.text == L"15" && g_form.minutes.text == L"05");
	FocusField(ToolHit::kFieldHours);
	Type(L"2");
	g_form.UseClock(true);   // halfway through a number
	CHECK(g_form.use12 && g_form.hours.text == L"2" && !g_form.pm);
	g_form.SetTimeOfDay(30);
	g_form.UseClock(false);
	CHECK(g_form.hours.text == L"00");
	CloseAll();
	Settings s;
	s.clockFollowSystem = true;
	const std::wstring island = FormatIslandTime({2026, 3, 2, 10, 15, 30, 0, 0}, true, false, false);
	CHECK(Uses12Hours(s) == !island.contains(L"15"));
}
void ATimeIsPasted() {
    using namespace Tools;
    OpenWhenFor(true);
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
    GoBack();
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
    APickedHalfStays();
    MidnightIsNotNoon();
    AnOpenedReminderIsNotTheNextOne();
    AnOpenedReminderIsNoLongerNow();
    ADateAndATimeCanBeLeftOut();
    AReminderIsSavedChangedAndDeleted();
    ARenamedReminderStaysWhereItWas();
    AClickBesideKeepsWhatWasWritten();
    AFullListTakesNoMore();
    TheIslandOpensWhereItWasLeft();
    TheClockStandsInForAPausedPlayer();
    APausedPlayerGoneToIsRemembered();
    MusicWaitsUntilTheIslandHasClosed();
    TabGoesThroughTheTimersPage();
    ManyZonesAreCheap();
	DueDaysHaveNames();
    TheTabIsForgottenAfterAWhile();
    TheTwoTimesTickTogether();
    MoreTimeForATimer();
    APausedTimerLeavesThePill();
    SnoozingAndDismissing();
    PickingADay();
    TheSwitchesGoTogether();
    TabReachesTheButtons();
    TickingOffAReminder();
    ThePullDownsPickADateAndATime();
    APassedTimeGoesToTheNextDay();
    AVisitToTheTimerLeavesThePageAlone();
    AnUnfinishedReminderIsKept();
    ASnoozeStaysWhileItsReminderIsWritten();
    ASnoozeStaysOnTheDateAndTimePage();
    AReminderThatGoesTakesItsEditorAlong();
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
