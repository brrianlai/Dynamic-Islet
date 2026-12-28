namespace Tools {

// A closed pill is never this tall.
bool IslandLooksOpen(const Settings& settings) { return g_pillClientRect.bottom - g_pillClientRect.top > 100.0f * SizeScale(settings); }

// The running or paused timer or stopwatch under the pointer: its small pill, its button, or anywhere on its page.
LiveTool LiveToolAt(const HitRegion& hit, int x, const Settings& settings) {
    LiveTool tool = LiveTool::None;
    if (IslandLooksOpen(settings)) {
        if (CurrentTab(settings) != Tab::Control) return LiveTool::None;
        const bool grid = g_ui.page == ToolPage::kGrid && hit.kind == HitKind::Tool;
        if (g_ui.page == ToolPage::kTimer || (grid && (hit.index == ToolHit::kTimer || hit.index == ToolHit::kTimerStart))) tool = LiveTool::Timer;
        if (g_ui.page == ToolPage::kStopwatch || (grid && (hit.index == ToolHit::kStopwatch || hit.index == ToolHit::kSwStart))) tool = LiveTool::Stopwatch;
    } else if (const float at = static_cast<float>(x); g_onIsland.IsBeside(at) && g_onIsland.At(at).kind == IslandKind::ToolLive) {
        tool = LiveToolNow(Latest());
    }
    if (tool == LiveTool::Timer && Latest().timer.phase == TimerState::Phase::Idle) return LiveTool::None;
    if (tool == LiveTool::Stopwatch && !Latest().stopwatch.Active()) return LiveTool::None;
    return tool;
}
MenuIcon PauseOrPlay(bool running) {
    return running ? MenuIcon(FluentGlyphs::kPause) : MenuIcon(SharedGlyphs::kPlay, 58.0f);
}
MenuItems LiveToolItems(LiveTool tool) {
    if (tool == LiveTool::Timer) {
        const bool running = Latest().timer.phase == TimerState::Phase::Running;
        return {{.label = running ? L"Pause timer" : L"Resume timer", .icon = PauseOrPlay(running), .run = ToggleTimer},
                {.label = L"Clear timer", .icon = FluentGlyphs::kDismiss, .run = ResetTimer}};
    }
    const bool running = Latest().stopwatch.running;
    MenuItems items = {{.label = running ? L"Pause stopwatch" : L"Resume stopwatch", .icon = PauseOrPlay(running), .run = ToggleStopwatch}};
    if (running) items.push_back({.label = L"Lap", .icon = FluentGlyphs::kFlag, .run = LapOrResetStopwatch});
    items.push_back({.label = L"Clear stopwatch", .icon = FluentGlyphs::kDismiss, .run = ClearStopwatch});
    return items;
}
MenuItems ToolPageItems(const Settings& settings) {
    if (!TabEnabled(settings, Tab::Control)) return {};
    const auto open = [](int page) { return [page] { LeadTo([page] { OpenOnTab(Tab::Control); g_ui.page = page; }); }; };
    return {{.label = L"Timer", .icon = FluentGlyphs::kTimer, .run = open(ToolPage::kTimer)},
            {.label = L"Stopwatch", .icon = FluentGlyphs::kStopwatch, .run = open(ToolPage::kStopwatch)}};
}

// On a finished timer or a due reminder: the alert's own two buttons, for the one that was there as the menu opened.
MenuItems AlertItemsAt(int x, const Settings& settings) {
    if (g_onIsland.PillAt(static_cast<float>(x)).kind != IslandKind::ToolAlert || Latest().alerts.empty()) return {};
    const ToolAlertItem& alert = Latest().alerts.front();
    const auto item = [&](bool snooze, const char* icon) {
        return MenuItem{.label = AnswerLabel(alert.timer, snooze, settings.snoozeMin), .icon = icon, .run = [answer = AlertAnswered{snooze, settings.snoozeMin, alert.id}] { Do(answer); }};
    };
    return {item(true, alert.timer ? FluentGlyphs::kAdd : FluentGlyphs::kTimer), item(false, alert.timer ? FluentGlyphs::kDismiss : FluentGlyphs::kCheck)};
}

// On the card or the page of a timer or stopwatch that isn't going: starts it.
MenuItems IdleToolItemsAt(const HitRegion& hit, const Settings& settings) {
    if (!IslandLooksOpen(settings) || CurrentTab(settings) != Tab::Control) return {};
    const bool grid = g_ui.page == ToolPage::kGrid && hit.kind == HitKind::Tool;
    const bool timer = g_ui.page == ToolPage::kTimer || (grid && (hit.index == ToolHit::kTimer || hit.index == ToolHit::kTimerStart));
    if (timer && Latest().timer.phase == TimerState::Phase::Idle) {
        MenuItems lengths;
        for (const int minutes : kTimerPresetsMin) lengths.push_back({.label = std::format(L"{} min", minutes), .run = [minutes] { StartTimer(std::chrono::minutes(minutes), L""); }});
        lengths.push_back({.label = L"Custom\u2026", .run = [] {
            LeadTo([] {
                OpenOnTab(Tab::Control);
                OpenTimerForm();
            });
        }});
        return {{.label = L"Start timer", .icon = FluentGlyphs::kTimer, .sub = std::move(lengths)}};
    }
    const bool stopwatch = g_ui.page == ToolPage::kStopwatch || (grid && (hit.index == ToolHit::kStopwatch || hit.index == ToolHit::kSwStart));
    if (stopwatch && !Latest().stopwatch.Active()) return {{.label = L"Start stopwatch", .icon = FluentGlyphs::kStopwatch, .run = ToggleStopwatch}};
    return {};
}

// On a reminder: changes or clears that one, or brings it back. Elsewhere on their page, or on the card that leads
// there: all of them.
MenuItems ReminderItemsAt(const HitRegion& hit, const Settings& settings) {
    if (!IslandLooksOpen(settings)) return {};
    const std::vector<Reminder> list = UpcomingReminders(Latest());
    const int id = hit.kind == HitKind::Tool ? hit.index : 0;
    const Tab tab = CurrentTab(settings);
    const bool page = tab == Tab::Control && g_ui.page == ToolPage::kReminders;
    int row = -1;
    if (page || tab == Tab::Calendar) {
        if (id >= ToolHit::kReminderFirst) row = (id - ToolHit::kReminderFirst) % (ToolHit::kReminderTick - ToolHit::kReminderFirst);
        else if (id >= ToolHit::kUpcoming && id < ToolHit::kUpcoming + ToolHit::kUpcomingCount) row = id - ToolHit::kUpcoming;
    }
    if (row >= 0 && row < static_cast<int>(list.size()) && !list[row].firing) {
        if (list[row].tickedAt > 0.0) return {{.label = L"Undo", .icon = FluentGlyphs::kUndo, .run = [which = list[row].id] { Do(ReminderTicked{which}); }}};
        MenuItems items = {{.label = L"Edit reminder", .icon = FluentGlyphs::kEdit, .run = [which = list[row].id] {
            LeadTo([which] {
                OpenOnTab(Tab::Control);
                OpenReminderForm(which, *CurrentSettings());
            });
        }}};
        items.push_back({.label = L"Clear reminder", .icon = FluentGlyphs::kDelete, .run = [which = list[row].id] { Do(ReminderDeleted{which}); }});
        return items;
    }
    const bool card = tab == Tab::Control && g_ui.page == ToolPage::kGrid && id == ToolHit::kReminders;
    if (!(page || card)) return {};
    MenuItems items = {{.label = L"New reminder", .icon = FluentGlyphs::kAdd, .run = [] {
        LoadReminders();
        LeadTo([] {
            OpenOnTab(Tab::Control);
            OpenReminderForm(0, *CurrentSettings());
        });
    }, .enabled = !Latest().Full()}};
    if (std::ranges::any_of(list, [](const Reminder& r) { return !r.firing && !r.removed; })) items.push_back({.label = L"Clear all reminders", .icon = FluentGlyphs::kDelete, .run = [] { Do(RemindersCleared{}); }});
    if (Latest().AnyRemoved()) items.push_back({.label = L"Undo clear", .icon = FluentGlyphs::kUndo, .run = [] { Do(RemindersBroughtBack{}); }});
    return items;
}

}
