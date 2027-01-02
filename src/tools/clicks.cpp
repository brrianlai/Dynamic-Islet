namespace Tools {

std::vector<Reminder> UpcomingReminders(const State& tools) {   // soonest first
	std::vector<Reminder> list = tools.reminders;
	std::ranges::stable_sort(list, {}, &Reminder::dueUnix);
	return list;
}
// Pointing at the timer or stopwatch beside the island: open on its page, this once.
void VisitTool(const ToolHere& tool, const Settings& settings) {
	const bool timer = tool.what == ToolHere::What::Timer;
	if (!TabEnabled(settings, Tab::Control) || (!timer && tool.what != ToolHere::What::Stopwatch)) return;
	if (g_ui.pageBehind < 0 || g_ui.page != g_ui.visitPage) g_ui.pageBehind = g_ui.page;   // pointed at again, it is still the first one
	g_ui.page = g_ui.visitPage = timer ? ToolPage::kTimer : ToolPage::kStopwatch;
	VisitTab(Tab::Control);
}
// The island has closed: the page from before is there again, unless the user went on to another one.
void SettleClosedPage() {
	if (const int page = std::exchange(g_ui.pageBehind, -1); page >= 0 && g_ui.page == g_ui.visitPage) g_ui.page = page;
}

// A click on an alert, beside its buttons: on to its page.
void OpenToolAlert(const Settings& settings) {
	if (Latest().alerts.empty() || !TabEnabled(settings, Tab::Control)) return;
	const ToolAlertItem alert = Latest().alerts.front();
	AnswerToolAlert(alert.id, Answer::Open, settings);
	if (!Latest().alerts.empty() && Latest().alerts.front().id == alert.id) return;   // too soon: the click was for the one before
	LeadTo([&] {
		OpenOnTab(Tab::Control);
		if (alert.timer) return OpenTimer();
		g_ui.found = {alert.reminderId};
		g_ui.page = ToolPage::kReminders;
	});
}

// Clicks
//
// A tap on a control center button or an alert's button. `item`: as in HitRegion. Window thread.
void RunToolHit(int id, const Settings& settings, int64_t item) {
	using namespace ToolHit;
	auto in = [id](int first, int count) { return id >= first && id < first + count; };
	if (id == kScreenshot || id == kCalculator) LaunchToolApp(id);
	else if (id == kReminders) LoadReminders(), g_ui.page = ToolPage::kReminders;
	else if (id == kTimer) OpenTimer();
	else if (id == kStopwatch) g_ui.page = ToolPage::kStopwatch;
	else if (id == kBack) GoBack();
	else if (in(kAddFirst, 3)) AddTimerTime(std::chrono::minutes(kAddMin[id - kAddFirst]));
	else if (in(kMoreFirst, 3) || in(kLessFirst, 3)) NudgeNumber(NumberOf(id), id < kLessFirst ? 1 : -1);
	else if (IsTextField(id)) FocusField(id);
	else if (id == kSubmit) SubmitForm();
	else if (id == kDelete) DeleteFormReminder();
	else if (in(kDayRow, kDayCount)) PickDay(AddDays(Today(), id - kDayRow));
	else if (id == kDayLabel) OpenDatePicker();
	else if (id == kMonthBack || id == kMonthNext) MovePickerMonth(id == kMonthNext ? 1 : -1);
	else if (id == kMonthToday) PickFromPicker(Today());
	else if (in(kDayFirst + 1, 31)) {
		SYSTEMTIME day = g_form.picking;
		day.wDay = static_cast<WORD>(id - kDayFirst);
		PickFromPicker(day);
	}
	else if (id == kAmPm) SwapHalf();
	else if (in(kSoonFirst, kSoonCount)) PickSoon(id - kSoonFirst);
	else if (id == kReminderNew && !Latest().Full()) OpenReminderForm(0, settings);
	else if (in(kUpcoming, kUpcomingCount)) {
		g_ui.found = {item};
		LeadTo([] {
			g_ui.page = ToolPage::kReminders;
			GoToTab(Tab::Control);
		});
	}
	else if (id >= kReminderTick) Do(ReminderTicked{item});
	else if (id >= kReminderFirst) {
		const Reminder* reminder = Latest().Find(item);
		if (reminder && reminder->tickedAt <= 0.0) OpenReminderForm(item, settings);
	}
	else if (id == kTimerStart) OnNewTimer() ? SubmitForm() : ToggleTimer();
	else if (id == kTimerReset) ResetTimer(), OpenTimer();
	else if (id == kSwStart) ToggleStopwatch();
	else if (id == kSwLap) LapOrResetStopwatch();
	else if (id == kAlertSnooze || id == kAlertDismiss) AnswerToolAlert(item, id == kAlertSnooze ? Answer::Again : Answer::Done, settings);
}

}
