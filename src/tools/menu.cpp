namespace Tools {

MenuIcon PauseOrPlay(bool running) {
	return running ? MenuIcon(FluentGlyphs::kPause) : MenuIcon(SharedGlyphs::kPlay, 58.0f);
}
// Each does what it says, also when the tool has changed while the menu was open: a timer that has ended stays that way.
MenuItem PauseOrResume(const wchar_t* name, bool running, std::function<void()> run) {
	return {.label = std::format(L"{} {}", running ? L"Pause" : L"Resume", name), .icon = PauseOrPlay(running), .run = std::move(run)};
}
MenuItems LiveToolItems(LiveTool tool) {
	if (tool == LiveTool::Timer) {
		const bool running = Latest().timer.phase == TimerState::Phase::Running;
		return {PauseOrResume(L"timer", running, [running] { running ? Do(TimerPaused{}) : Do(TimerResumed{}); }),
				{.label = L"Clear timer", .icon = FluentGlyphs::kDismiss, .run = ResetTimer}};
	}
	const bool running = Latest().stopwatch.running;
	MenuItems items = {PauseOrResume(L"stopwatch", running, [running] { running ? Do(StopwatchPaused{}) : Do(StopwatchResumed{}); })};
	if (running) items.push_back({.label = L"Lap", .icon = FluentGlyphs::kFlag, .run = [] { Do(StopwatchLapped{}); }});
	items.push_back({.label = L"Clear stopwatch", .icon = FluentGlyphs::kDismiss, .run = ClearStopwatch});
	return items;
}
MenuItems ToolPageItems(const Settings& settings) {
	if (!TabEnabled(settings, Tab::Control)) return {};
	const auto open = [](int page) { return [page] { LeadTo([page] { OpenOnTab(Tab::Control); page == ToolPage::kTimer ? OpenTimer() : void(g_ui.page = page); }); }; };
	return {{.label = L"Timer", .icon = FluentGlyphs::kTimer, .run = open(ToolPage::kTimer)},
			{.label = L"Stopwatch", .icon = FluentGlyphs::kStopwatch, .run = open(ToolPage::kStopwatch)}};
}

// A finished timer or a due reminder: the alert's own two buttons, for the one that was there as the menu opened.
MenuItems AlertItems(int64_t id, const Settings& settings) {
	const auto alert = std::ranges::find(Latest().alerts, id, &ToolAlertItem::id);
	if (alert == Latest().alerts.end()) return {};
	const auto item = [&](const wchar_t* label, const char* icon, Answer answer) {
		return MenuItem{.label = label, .icon = icon, .run = [answered = AlertAnswered{answer, settings.snoozeMin, id}] { Do(answered); }};
	};
	if (alert->timer) return {item(L"Start again", FluentGlyphs::kReset, Answer::Again), item(L"Stop", FluentGlyphs::kDismiss, Answer::Done)};
	return {item(L"Snooze", FluentGlyphs::kSnooze, Answer::Again), item(L"Done", FluentGlyphs::kCheck, Answer::Done)};
}

// A timer or stopwatch that isn't going: starts it.
MenuItem StartTimerItem() {
	MenuItems lengths;
	for (const int minutes : kTimerPresetsMin) lengths.push_back({.label = std::format(L"{} min", minutes), .run = [minutes] { StartTimer(std::chrono::minutes(minutes), L""); }});
	lengths.push_back({.label = L"Custom\u2026", .run = [] {
		LeadTo([] {
			OpenOnTab(Tab::Control);
			OpenTimer(true);
		});
	}});
	return {.label = L"Start timer", .icon = FluentGlyphs::kTimer, .sub = std::move(lengths)};
}
MenuItem StartStopwatchItem() { return {.label = L"Start stopwatch", .icon = FluentGlyphs::kStopwatch, .run = [] { Do(StopwatchResumed{}); }}; }

// All of the reminders.
MenuItems RemindersItems() {
	MenuItems items = {{.label = L"New reminder", .icon = FluentGlyphs::kAdd, .run = [] {
		LoadReminders();
		LeadTo([] {
			OpenOnTab(Tab::Control);
			OpenReminderForm(0, *CurrentSettings());
		});
	}, .enabled = !Latest().Full()}};
	if (std::ranges::any_of(Latest().reminders, [](const Reminder& r) { return !r.firing && !r.removed; })) items.push_back({.label = L"Clear all reminders", .icon = FluentGlyphs::kDelete, .run = [] { Do(RemindersCleared{}); }});
	if (Latest().AnyRemoved()) items.push_back({.label = L"Undo clear", .icon = FluentGlyphs::kUndo, .run = [] { Do(RemindersBroughtBack{}); }});
	return items;
}
// One reminder: changes or clears it, or brings it back. Nothing if it is gone.
MenuItems ReminderItems(int64_t id, const Settings& settings) {
	const Reminder* reminder = Latest().Find(id);
	if (!reminder) return {};
	if (reminder->firing) return CurrentTab(settings) == Tab::Control && g_ui.page == ToolPage::kReminders ? RemindersItems() : MenuItems{};   // it is answered on its alert
	if (reminder->tickedAt > 0.0) return {{.label = L"Undo", .icon = FluentGlyphs::kUndo, .run = [id] { Do(ReminderTicked{id}); }}};
	return {{.label = L"Edit reminder", .icon = FluentGlyphs::kEdit, .run = [id] {
				LeadTo([id] {
					OpenOnTab(Tab::Control);
					OpenReminderForm(id, *CurrentSettings());
				});
			}},
			{.label = L"Clear reminder", .icon = FluentGlyphs::kDelete, .run = [id] { Do(ReminderDeleted{id}); }}};
}

// What a right click on a tool offers. Empty if it is on none.
MenuItems ToolItems(const ToolHere& tool, const Settings& settings) {
	switch (tool.what) {
		case ToolHere::What::Alert: return AlertItems(tool.item, settings);
		case ToolHere::What::Timer: return Latest().timer.phase == TimerState::Phase::Idle ? MenuItems{StartTimerItem()} : LiveToolItems(LiveTool::Timer);
		case ToolHere::What::Stopwatch: return Latest().stopwatch.Active() ? LiveToolItems(LiveTool::Stopwatch) : MenuItems{StartStopwatchItem()};
		case ToolHere::What::Reminder: return ReminderItems(tool.item, settings);
		case ToolHere::What::Reminders: return RemindersItems();
		case ToolHere::What::None: break;
	}
	return {};
}

}
