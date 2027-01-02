// Writing a reminder: its row in the list, the pull-downs for its date and time, and the page that has both in full.
namespace Tools {

// What was written goes to the list, which shows where it went.
void KeepWritten() {
	g_editor.Settle();
	const int64_t id = g_editor.id;
	const Reminder* kept = g_editor.moved ? nullptr : Latest().Find(id);   // to the second, as it is now
	Do(ReminderSaved{id, kept ? kept->dueUnix : g_editor.Due(), std::wstring(Trimmed(g_editor.name.text)), kept ? kept->allDay : g_editor.day && !g_editor.minute});
	g_ui.found = {Latest().Find(id) ? id : Latest().nextId - 1};
	g_editor = {};
}
void TakeWhen(const Reminder& r) {
	g_editor.day = r.Dated() ? std::optional(LocalFromUnix(r.dueUnix)) : std::nullopt;
	g_editor.minute = r.Dated() && !r.allDay ? std::optional(MinuteOf(*g_editor.day)) : std::nullopt;
}
// On its own day: a time that the clocks skip there is an hour later, and only there.
std::wstring DescribePickedTime(const Settings& settings) { return DescribeTime(LocalFromUnix(g_editor.Due()), settings); }
// What the Date & time page begins with. `time`: it is there to pick one.
void ShowWhen(bool time) {
	const ReminderEditor& from = g_editor;
	const SYSTEMTIME soon = SoonTime();
	g_form.day = from.day && !EarlierDay(*from.day, Today()) ? *from.day : time && !from.minute ? soon : Today();
	g_form.timed = time || from.minute;
	g_form.SetTimeOfDay(from.minute.value_or(MinuteOf(soon)));
	g_form.month = MonthOfYear::Of(*g_form.day);
	g_form.opened = g_form.Picked();
}
// The one being changed may be snoozed from its alert meanwhile, and its Date & time page shows that unless something else
// was picked there. Or it may go: cleared from a menu, or done. Then there is nothing left to write.
void FollowReminder() {
	if (g_editor.id == 0) return;
	if (const Reminder* r = Latest().Find(g_editor.id)) {
		if (g_editor.moved) return;
		const When before = g_editor.Picked();
		TakeWhen(*r);
		if (g_form.ofDay && g_form.Picked() == g_form.opened && g_editor.Picked() != before) ShowWhen(false);
		return;
	}
	g_editor = {};
	if (g_ui.page == ToolPage::kWhen) g_ui.page = ToolPage::kReminders;
	if (g_ui.pageBehind == ToolPage::kWhen) g_ui.pageBehind = ToolPage::kReminders;
	if (g_ui.page != ToolPage::kReminders || !g_form.focus) return;
	if (OnEditor()) g_form.focus = ToolHit::kFieldName;
	else LeaveFields();
}
void OpenEditor(int64_t id) {
	LoadReminders();
	FollowReminder();
	g_ui.pageBehind = -1;
	g_ui.page = ToolPage::kReminders;
	const bool begun = g_editor.id == 0 && g_editor.Begun();
	if (id != 0 || !begun) {   // else on from where it was left
		if (Writing() && g_editor.Named() && g_editor.id != id) KeepWritten();
		g_editor = {};
		if (const Reminder* r = Latest().Find(id)) {
			g_editor.id = id;
			g_editor.name.Set(r->message);
			TakeWhen(*r);
		}
	}
	g_editor.open = true;
	FocusField(ToolHit::kFieldName);
}
void OpenReminders() {
	LoadReminders();
	g_ui.page = ToolPage::kReminders;
	g_form.focus = 0;
	if (IslandKeys::active && OnEditor()) FocusField(ToolHit::kFieldName);
}
void SaveReminder() {
	FollowReminder();
	if (!g_editor.Named()) {
		g_form.refusedAt = NowSeconds();
		return;
	}
	KeepWritten();
	LeaveFields();
}
// False if there was nothing to give up.
bool CancelEditor() {
	const bool any = (g_editor.open && !Latest().reminders.empty()) || g_editor.Begun() || !g_editor.name.text.empty();
	g_editor = {};
	if (!any) return false;
	if (g_store.keys.browsing) g_store.keys.on = Spot{HitKind::Tool, ToolHit::kReminderNew};
	LeaveFields();
	return true;
}
// A click beside it: done.
void FinishEditor() {
	if (g_editor.Named()) SaveReminder();
	else CancelEditor();
}
// Another page comes up. A new one that was begun is still there afterward.
void LeaveEditor() {
	if (g_editor.id != 0 || !g_editor.Begun()) g_editor = {};
}
void DeleteWritten() {
	Do(ReminderDeleted{std::exchange(g_editor, {}).id});
	LeaveFields();
}

// Date & time
//
// It starts from what the reminder has, and only its check mark changes that.
void OpenWhen(bool time) {
	ResetForm();
	g_form.ofDay = true;
	g_form.use12 = Uses12Hours(*CurrentSettings());
	ShowWhen(time);
	g_ui.page = ToolPage::kWhen;
	FocusField(time ? ToolHit::kFieldHours : ToolHit::kDayFirst);
}
void CloseWhen(bool keep) {
	g_form.Tidy();
	FollowReminder();
	if (g_ui.page != ToolPage::kWhen) return;   // the reminder is gone
	const When picked = g_form.Picked();
	if (keep && picked != g_editor.Picked()) g_editor.SetWhen(picked.day, picked.minute);   // else it stays to the second
	g_ui.page = ToolPage::kReminders;
	FocusField(ToolHit::kFieldName);
}
MonthOfYear ThisMonth() { return MonthOfYear::Of(Today()); }
// Never into the past.
void MoveMonth(int by) { g_form.month.count = std::max(g_form.month.count + by, ThisMonth().count); }
void PickDay(const SYSTEMTIME& day) {
	g_form.day = EarlierDay(day, Today()) ? Today() : day;
	g_form.month = MonthOfYear::Of(*g_form.day);
}
void StepDay(int days) {
	PickDay(g_form.day ? AddDays(*g_form.day, days) : Today());
	g_form.tabbed = true;
}
// The same day of another month, or its last one.
void StepMonth(int by) {
	const SYSTEMTIME from = g_form.day.value_or(Today());
	const MonthOfYear to{MonthOfYear::Of(from).count + by};
	PickDay(to.Day(std::min<int>(from.wDay, to.Days())));
	g_form.tabbed = true;
}
void SwitchDate() {
	if (g_form.day) g_form.day.reset(), g_form.timed = false;
	else PickDay(Today());
}
void SwitchTime() {
	g_form.Tidy();
	g_form.timed = !g_form.timed;
	if (g_form.timed && !g_form.day) PickDay(NextDayAt(g_form.MinuteOfDay()));
}
void SwapHalf() { g_form.pm = !g_form.pm; }

// The pull-downs

// The next one after today. 0 = Sunday.
SYSTEMTIME NextWeekday(int weekday) {
	const SYSTEMTIME today = Today();
	return AddDays(today, (weekday - today.wDayOfWeek + 6) % 7 + 1);
}
// One to choose: it closes the menu, unlike a setting.
MenuItem WhenChoice(const wchar_t* label, bool on, MenuIcon icon, std::function<void()> run, std::wstring detail = {}) {
	return {.label = label, .detail = std::move(detail), .icon = icon, .run = std::move(run), .checked = on, .choice = true};
}
MenuItems DateItems() {
	const SYSTEMTIME today = Today(), saturday = NextWeekday(6);
	// From Friday on, that is the one after this weekend.
	const bool weekendIsHere = today.wDayOfWeek == 5 || IsWeekend(today.wDayOfWeek);
	MenuItems items = {WhenChoice(L"None", !g_editor.day, {}, [] { g_editor.SetWhen({}, {}); }), MenuLine()};
	bool found = !g_editor.day;
	const std::pair<const wchar_t*, SYSTEMTIME> days[] = {{L"Today", today}, {L"Tomorrow", AddDays(today, 1)},
														  {weekendIsHere ? L"Next weekend" : L"This weekend", today.wDayOfWeek == 5 ? AddDays(saturday, 7) : saturday},
														  {L"Next week", NextWeekday(1)}};
	for (const auto& [label, day] : days) {
		const bool on = !found && SameDay(*g_editor.day, day);
		found |= on;
		items.push_back(WhenChoice(label, on, MenuIcon::Day(day.wDay), [day] { g_editor.SetWhen(day, g_editor.minute); }, FormatIslandDate(day, L"", L"ddd")));
	}
	items.push_back(WhenChoice(L"Custom", !found, FluentGlyphs::kMore, [] { OpenWhen(false); }));
	return items;
}
MenuItems TimeItems(const Settings& settings) {
	MenuItems items = {WhenChoice(L"None", !g_editor.minute, {}, [] { g_editor.SetWhen(g_editor.day, {}); }), MenuLine()};
	bool found = !g_editor.minute;
	const auto written = [&](int minute) { return DescribeTime(LocalFromUnix(UnixAt(Today(), minute)), settings); };
	for (const auto& [label, hour] : {std::pair{L"Morning", 9}, {L"Afternoon", 15}, {L"Evening", 18}}) {
		const int minute = hour * 60;
		const bool on = g_editor.minute == minute;
		found |= on;
		items.push_back(WhenChoice(label, on, FluentGlyphs::kTimer, [minute] { g_editor.SetWhen(g_editor.day, minute); }, written(minute)));
	}
	const SYSTEMTIME hour = LocalFromUnix(UnixNowSeconds() + kHourSec);
	items.push_back(WhenChoice(L"In 1 hour", false, FluentGlyphs::kTimer, [hour] { g_editor.SetWhen(hour, MinuteOf(hour)); }, written(MinuteOf(hour))));
	items.push_back(WhenChoice(L"Custom", !found, FluentGlyphs::kMore, [] { OpenWhen(true); }));
	return items;
}
// Under its chip. Afterward, the name is typed on.
void OpenPullDown(int id) {
	if (g_form.focus != id) FocusField(ToolHit::kFieldName);
	POINT at = MenuPlace();
	if (const HitRegion* chip = RegionOf(g_store.hits.regions, {HitKind::Tool, id})) {
		at = {static_cast<LONG>(chip->l), static_cast<LONG>(chip->b)};
		ClientToScreen(g_hwnd, &at);
	}
	OpenMenu(at, *CurrentSettings(), [date = id == ToolHit::kChipDate](const Settings& settings) { return date ? DateItems() : TimeItems(settings); });
}

}
