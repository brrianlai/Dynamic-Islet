namespace Tools {

std::vector<Reminder> UpcomingReminders(const State& tools) {   // soonest first
    std::vector<Reminder> list = tools.reminders;
    std::ranges::stable_sort(list, {}, &Reminder::dueUnix);
    return list;
}
// Pointing at the timer or stopwatch beside the island: open on its page, this once. The timer goes first.
void ShowLiveTool(const Settings& settings) {
    if (!TabEnabled(settings, Tab::Control)) return;
    const LiveTool tool = LiveToolNow(Latest());
    if (tool == LiveTool::None) return;
    if (g_ui.pageBehind < 0 || g_ui.page != g_ui.visitPage) g_ui.pageBehind = g_ui.page;   // pointed at again, it is still the first one
    g_ui.page = g_ui.visitPage = tool == LiveTool::Timer ? ToolPage::kTimer : ToolPage::kStopwatch;
    VisitTab(Tab::Control);
}
// The island has closed: the page from before is there again, unless the user went on to another one.
void SettleClosedPage() {
    if (const int page = std::exchange(g_ui.pageBehind, -1); page >= 0 && g_ui.page == g_ui.visitPage) g_ui.page = page;
}

// Clicks
//
// A tap on a control center button or an alert's button. Window thread.
void RunToolHit(int id, const Settings& settings) {
    using namespace ToolHit;
    auto in = [id](int first, int count) { return id >= first && id < first + count; };
    if (id == kScreenshot || id == kCalculator) LaunchToolApp(id);
    else if (id == kReminders) LoadReminders(), g_ui.page = ToolPage::kReminders;
    else if (id == kTimer) g_ui.page = ToolPage::kTimer;
    else if (id == kStopwatch) g_ui.page = ToolPage::kStopwatch;
    else if (id == kBack) GoBack();
    else if (in(kPresetFirst, kPresetCount)) SetTimer(std::chrono::minutes(kTimerPresetsMin[id - kPresetFirst]), L"");
    else if (in(kAddFirst, 3)) AddTimerTime(std::chrono::minutes(kAddMin[id - kAddFirst]));
    else if (id == kCustom) OpenTimerForm();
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
        const std::vector<Reminder> list = UpcomingReminders(Latest());
        if (const size_t row = id - kUpcoming; row < list.size()) g_ui.found = {list[row].id};
        LeadTo([] {
            g_ui.page = ToolPage::kReminders;
            GoToTab(Tab::Control);
        });
    }
    else if (id >= kReminderFirst) {
        const std::vector<Reminder> list = UpcomingReminders(Latest());
        const size_t row = (id - kReminderFirst) % (kReminderTick - kReminderFirst);
        if (row >= list.size()) return;
        if (id >= kReminderTick) Do(ReminderTicked{list[row].id});
        else if (list[row].tickedAt <= 0.0) OpenReminderForm(list[row].id, settings);
    }
    else if (id == kTimerStart) ToggleTimer();
    else if (id == kTimerReset) ResetTimer();
    else if (id == kSwStart) ToggleStopwatch();
    else if (id == kSwLap) LapOrResetStopwatch();
    else if (id == kAlertSnooze || id == kAlertDismiss) AnswerToolAlert(id == kAlertSnooze, settings);
}

}
