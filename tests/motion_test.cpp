// Plays the island's transitions picture by picture, also with another pick half way (see build/build.py --test).
// What moves does so evenly: no picture on the way may differ from the last one far more than those around it do. Also when
// something else is picked half way there. And something does move, and it all ends where it does when nothing moves.
struct Transition {
    const char* name;
    std::vector<std::pair<int, std::function<void()>>> acts;   // the picture before which each happens
    IslandKind kind = IslandKind::Idle;
    bool closed = false;
    int frames = 70;
    bool counts = false;  // its numbers go step by step: only how it looks before the last act and at the end is looked at
    bool lands = false;   // its letters may hop by a quarter of a pixel once the closed pill has its size: that can lie right between two places for them
    bool tool = false;    // with the timer or stopwatch beside it
};
// How much each picture differs from the one before it. With animations off only the last picture counts, so nothing is compared.
std::vector<float> Play(const Transition& t, Picture& last) {
    IslandSprings springs;
    const auto step = [&] {
        g_state.tools = StateStore::app.tools;
        g_now += 1.0 / 60.0;
        const Activity at = t.closed ? SizeOf(t.kind) : Open(t.kind);
        springs.Aim({at.width, at.height}, std::nullopt, g_size);
        springs.Step(1.0f / 60.0f);
        g_renderer->Render(g_state, g_shown, at, t.tool ? std::optional(SizeOf(IslandKind::ToolLive, true)) : std::nullopt, t.tool ? 1.0f : 0.0f, springs.Size().width, springs.Size().height, false, false, g_now);
        if (g_eachFrame) g_eachFrame();
    };
    for (int i = 0; i < 90; ++i) step();
    wchar_t folder[MAX_PATH] = {};   // to look at them: where each picture goes
    const bool keep = GetEnvironmentVariableW(L"ISLAND_FRAMES", folder, MAX_PATH) > 0;
    const auto whole = [] {   // the closed island changes its size, so this one keeps the place that things have
        Picture island = Capture(), p{.width = 640, .height = 330};
        p.bgra.resize(static_cast<size_t>(p.width) * p.height * 4);
        for (UINT y = 0; y < std::min(island.height, p.height); ++y) {
            const UINT width = std::min(island.width, p.width);
            memcpy(p.At((p.width - width) / 2, y), island.At(0, y), width * 4);
        }
        return p;
    };
    std::vector<float> changes;
    Picture before = whole();
    for (int i = 0; i < t.frames; ++i) {
        for (const auto& [at, act] : t.acts) if (at == i) act();
        step();
		if (ReduceMotion() || (t.counts && !keep && i + 1 != t.acts.back().first && i + 1 != t.frames)) continue;
        Picture now = whole();
        int64_t changed = 0;
        for (size_t k = 0; k < now.bgra.size(); ++k) changed += std::abs(int(now.bgra[k]) - int(before.bgra[k]));
        changes.push_back(static_cast<float>(changed) / 1000.0f);
        if (keep) Save(std::format(L"{}\\{}_{:02}.png", std::wstring(folder), std::wstring(t.name, t.name + strlen(t.name)), i), now);
        before = std::move(now);
    }
    for (int i = 0; i < 120; ++i) step();
    last = whole();
    return changes;
}
void MovesEvenly(const Transition& t, const std::function<void()>& reset) {
    reset();
    Picture moved, still;
    const std::vector<float> c = Play(t, moved);
    const float all = std::ranges::fold_left(c, 0.0f, std::plus());
	if (all < 50.0f) ++g_failures, std::printf("  FAILED %s: nothing moves\n", t.name);
	// A picture shows the frame before the last one, as the window has two buffers. So the first is from before anything changes.
    for (size_t i = 1; i + 1 < c.size(); ++i) {
        const float beside = std::max(c[i - 1], c[i + 1]);
        if (t.counts || c[i] <= 0.08f * all || c[i] < 3.0f * beside) continue;
        const bool rests = i >= 8 && std::all_of(c.begin() + static_cast<int>(i) - 8, c.begin() + static_cast<int>(i), [&](float change) { return change < 0.002f * all; });
        if (t.lands && rests) continue;
        ++g_failures;
        std::printf("  FAILED %s: picture %zu changes by %.0f, those beside it by %.0f, all by %.0f\n", t.name, i, c[i], beside, all);
    }
	// A flash of a single picture changes it twice, there and back, and above, each of the two hides the other.
	for (size_t i = 1; !t.counts && i + 2 < c.size(); ++i) {
		const float both = std::min(c[i], c[i + 1]), beside = std::max(c[i - 1], c[i + 2]);
		if (both <= 0.08f * all || both < 2.0f * beside) continue;
		++g_failures;
		std::printf("  FAILED %s: picture %zu flashes, by %.0f, those beside it change by %.0f, all by %.0f\n", t.name, i, both, beside, all);
	}
    if (GetEnvironmentVariableW(L"ISLAND_FRAMES", nullptr, 0)) {
        std::printf("%s:", t.name);
        for (const float change : c) std::printf(" %.0f", change);
        std::printf("\n");
    }
    g_reduceMotion = true;
    reset();
    Play(t, still);
    g_reduceMotion = false;
    if (const size_t apart = Different(moved, still); apart > 150) ++g_failures, std::printf("  FAILED %s: it ends %zu pixels away from where it does without motion\n", t.name, apart);
}
// The time lines are on the clock's 15 seconds. Both runs of an animation start on one, so that they end alike.
void FillTheGraphsOnTheQuarter() {
    g_now = std::ceil(g_now / 15.0) * 15.0;
    FillTheGraphs(63);
}
// What makes a figure of the system tab the one that is open, and what starts with one open.
std::function<void()> Opens(int which) { return [which] { System::shown = which; }; }
std::function<void()> FromFigure(int which) { return [which] { System::shown = which, g_store.pointer.hovered = Spot{}, FillTheGraphsOnTheQuarter(); }; }
void TheSystemMovesEvenly() {
    g_now = 1997.0;
    ALaptop();
    GoToTab(Tab::System);
    MovesEvenly({"system_opens", {{0, Opens(2)}}}, FromFigure(0));
    MovesEvenly({"system_opens_hovered", {{0, [] { System::shown = 2, g_store.pointer.hovered = Spot{}; }}}}, [] { System::shown = 0, FillTheGraphsOnTheQuarter(), g_store.pointer.hovered = Spot{HitKind::Stat, System::kCells + 1}; });
    MovesEvenly({"system_closes", {{0, Opens(0)}}}, FromFigure(2));
    // The first numbers count up, among the others and on a page of their own.
    System::Readings numbers;
    const auto come = [&] { g_state.system.Edit() = numbers; };
    for (const int which : {0, 2}) {
        MovesEvenly({.name = which ? "system_loads_open" : "system_loads", .acts = {{0, come}}, .counts = true}, [&, which] { FromFigure(which)(), numbers = *g_state.system, g_state.system.Edit() = {.named = true, .battery = numbers.battery}; });
    }
    come();
    MovesEvenly({"system_closes_battery", {{0, Opens(0)}}}, FromFigure(6));
    MovesEvenly({"system_opens_and_closes", {{0, Opens(2)}, {9, Opens(0)}}}, FromFigure(0));
    MovesEvenly({"system_closes_and_opens", {{0, Opens(0)}, {9, Opens(2)}}}, FromFigure(2));
    MovesEvenly({"system_closes_and_opens_another", {{0, Opens(0)}, {9, Opens(4)}}}, FromFigure(2));
    MovesEvenly({"system_grid_and_back", {{0, [] { g_store.tabs.choosing = true; }}, {8, [] { g_store.tabs.choosing = false; }}}}, FromFigure(2));
    System::shown = 0;
}
void TheNextFigureMovesEvenly() {
	g_now = 1997.0;
	ALaptop();
	GoToTab(Tab::System);
    MovesEvenly({"system_goes_on", {{0, Opens(3)}}}, FromFigure(2));
    MovesEvenly({"system_goes_on_twice", {{0, Opens(3)}, {6, Opens(4)}}}, FromFigure(2));
    MovesEvenly({"system_goes_on_thrice", {{0, Opens(3)}, {12, Opens(4)}, {18, Opens(6)}}}, FromFigure(2));
    MovesEvenly({"system_goes_on_and_back", {{0, Opens(3)}, {8, Opens(2)}}}, FromFigure(2));
    const auto charging = [](bool on) {
        return [on] {
            auto& readings = g_state.system.Edit();
            readings.plugged = readings.charging = on;
        };
    };
    const auto battery = [&](bool on) { return [&, on] { ALaptop(); FromFigure(6)(); charging(on)(); }; };
    MovesEvenly({"battery_starts_charging", {{0, charging(true)}}}, battery(false));
    MovesEvenly({"battery_stops_charging", {{0, charging(false)}}}, battery(true));
    MovesEvenly({"battery_charge_reverses", {{0, charging(true)}, {10, charging(false)}}}, battery(false));
    System::shown = 0;
}
// The hours' times are the same in every mode. Drawn twice while it changes, their edges would get brighter for a moment.
void TheTimesDoNotGlow() {
    const auto light = [] {
        const Picture p = Capture();
        const UINT middle = p.height / 2 + static_cast<UINT>(61 * g_size);   // the times are in the last line
        size_t sum = 0;
        for (UINT y = middle; y < middle + static_cast<UINT>(12 * g_size); ++y) for (UINT x = 0; x < p.width; ++x) sum += p.bgra[(static_cast<size_t>(y) * p.width + x) * 4 + 1];
        return static_cast<double>(sum);
    };
    Weather::mode = 4;
    Draw(Open());
    const double rest = light();
    double most = rest;
    Weather::mode = 6;
    for (int i = 0; i < 4; ++i) Draw(Open(), std::nullopt, 1), most = std::max(most, light());
    if (rest <= 0.0 || most > rest * 1.02) ++g_failures, std::printf("  FAILED: the times glow, %.0f and at rest %.0f\n", most, rest);
    Weather::mode = 0;
    Draw(Open());
}
// The clock's and the calendar's settings, changed while they are open.
void TheClockMovesEvenly() {
    g_now = 1997.0;
    const Settings kept = g_shown;
    g_fixedHour = 15;
    const auto plain = [&] {
        g_shown = kept;
        g_shown.clockFollowSystem = g_shown.use24HourClock = g_shown.secondsExpanded = g_shown.amPmExpanded = g_shown.dateFirst = false;
        g_shown.dateFormat = L"dddd, MMMM d";
        g_shown.zones.clear();
    };
    const auto zones = [](size_t count) {
        return [count] {
            const std::vector<ZoneChoice> all = {{L"Tokyo Standard Time", L"Tokyo"}, {L"GMT Standard Time", L"London"}, {L"Eastern Standard Time", L"New York"}};
            g_shown.zones.assign(all.begin(), all.begin() + static_cast<ptrdiff_t>(count));
        };
    };
    const auto day = [] { g_shown.use24HourClock = true; };
    const auto half = [] { g_shown.use24HourClock = false; };
    GoToTab(Tab::Clock);
    MovesEvenly({"clock_24_hours", {{3, day}}}, plain);
    MovesEvenly({"clock_24_hours_and_back", {{3, day}, {10, half}}}, plain);
    MovesEvenly({"clock_seconds", {{3, [] { g_shown.secondsExpanded = true; }}}}, plain);
    MovesEvenly({"clock_am_pm", {{3, [] { g_shown.amPmExpanded = true; }}}}, plain);
    MovesEvenly({"clock_date_format", {{3, [] { g_shown.dateFormat = L"ddd, MMM d"; }}}}, plain);
    MovesEvenly({"clock_date_above", {{3, [] { g_shown.dateFirst = true; }}}}, plain);
    MovesEvenly({"clock_one_zone", {{3, zones(1)}}}, plain);
    MovesEvenly({"clock_three_zones", {{3, zones(3)}}}, [&] { plain(), zones(1)(); });
    MovesEvenly({"clock_no_zones", {{3, zones(0)}}}, [&] { plain(), zones(3)(); });
    const auto starts = [](int on) { return [on] { g_shown.firstDayOfWeek = on; }; };
    GoToTab(Tab::Calendar);
    MovesEvenly({"calendar_starts_on_monday", {{3, starts(1)}}}, starts(0));
    MovesEvenly({"calendar_starts_on_sunday_and_back", {{3, starts(0)}, {10, starts(1)}}}, starts(1));
    g_shown = kept;
    g_fixedHour = 10;
}
void TheWeatherMovesEvenly() {
    g_now = 1997.0;
    AddForecast();
    GoToTab(Tab::Weather);
    TheTimesDoNotGlow();
    const auto detail = [](int which) { return [which] { Weather::mode = which; }; };
    const auto fresh = [&](int from) { return [from] { Weather::mode = from, g_state.weather.Edit().lastUpdated = g_now; }; };
    MovesEvenly({"weather_goes_on", {{0, detail(1)}}}, fresh(0));
    MovesEvenly({"weather_goes_on_twice", {{0, detail(2)}, {7, detail(3)}}}, fresh(1));
    MovesEvenly({"weather_goes_on_and_back", {{0, detail(2)}, {8, detail(1)}}}, fresh(1));
    const auto hour = [](int at) { return [at] { g_store.pointer.hovered = at < 0 ? Spot{} : Spot{HitKind::Weather, PageHit::kPoint + at}; }; };
    const auto days = [](bool on) { return [on] { Weather::threeDays = on; }; };
    const auto grid = [](bool on) { return [on] { g_store.tabs.choosing = on; }; };
    MovesEvenly({"weather_hour_to_hour", {{0, hour(1)}, {5, hour(3)}, {12, hour(4)}, {20, hour(-1)}}}, fresh(4));
    MovesEvenly({.name = "weather_forecast_hour", .acts = {{0, hour(1)}, {9, hour(4)}, {20, hour(-1)}}, .counts = true}, fresh(0));
    MovesEvenly({"weather_days_and_back", {{0, days(true)}, {8, days(false)}}}, fresh(0));
    MovesEvenly({"weather_days", {{0, days(true)}}}, [&] { fresh(0)(), Weather::threeDays = false; });
    Weather::threeDays = false;
    const auto goes = [](int to) { return [to] { Weather::mode = to; }; };
    MovesEvenly({"weather_graph_to_forecast", {{0, goes(0)}}}, fresh(6));
    MovesEvenly({"weather_graph_to_forecast_and_back", {{0, goes(0)}, {5, goes(6)}}}, fresh(6));
    MovesEvenly({"weather_grid", {{0, grid(true)}}}, [&] { fresh(0)(), g_store.tabs.choosing = false; });
    MovesEvenly({"weather_grid_to_a_page", {{0, [] { g_store.tabs.choosing = false, Weather::mode = 4; }}}}, [&] { fresh(0)(), g_store.tabs.choosing = true; });
    g_store.tabs.choosing = false;
    const Weather::State loaded = *g_state.weather;
    const auto comes = [loaded] { g_state.weather.Edit() = loaded, g_state.weather.Edit().lastUpdated = g_now; };
    MovesEvenly({"weather_loads", {{0, comes}}}, [] { Weather::mode = 0, g_state.weather.Edit() = {}; });
    MovesEvenly({"weather_fails", {{0, [] { g_state.weather.Edit().requestFailed = true; }}}}, [] { g_state.weather.Edit() = {}; });
    comes();
    const auto imperial = [](bool on) { return [on] { g_shown.weatherFahrenheit = on; }; };
    MovesEvenly({"weather_other_units", {{3, imperial(true)}}}, [&] { fresh(0)(), g_shown.weatherFahrenheit = false; });
    g_shown.weatherFahrenheit = false;

    GoToTab(Tab::Clock);
    const auto closed = [&] { comes(), g_shown.weatherRainNote = true, g_shown.weather = g_shown.weatherInPill = true; };
    MovesEvenly({.name = "rain_goes", .acts = {{0, [] { g_shown.weatherRainNote = false; }}}, .closed = true}, closed);
    MovesEvenly({.name = "rain_comes", .acts = {{0, [] { g_shown.weatherRainNote = true; }}}, .closed = true}, [&] { closed(), g_shown.weatherRainNote = false; });
    MovesEvenly({.name = "rain_another_hour", .acts = {{0, [] { for (auto& h : g_state.weather.Edit().hours) h.minutes += 60; }}}, .closed = true}, closed);
}
// So many reminders, a day apart.
void SomeReminders(size_t count) {
    ToolsNow().reminders.clear();
    for (size_t i = 0; i < count; ++i) ToolsNow().reminders.push_back({static_cast<int64_t>(i) + 1, UnixNowSeconds() + 86400 * (static_cast<int64_t>(i) + 1), std::format(L"Reminder {}", i + 1)});
}
void TheTimerMovesEvenly() {
    g_now = 1997.0;
    GoToTab(Tab::Control);
    using namespace Tools;
    const auto timer = [] { ResetTimer(), g_ui.page = ToolPage::kTimer, SetTimer(std::chrono::minutes(5), L""), FollowTimer(); };
    g_eachFrame = [] { if (ToolsNow().timer.phase == TimerState::Phase::Running) ToolsNow().timer.endsAt = ToolClock::now() + ToolMs(299900); };
    const auto start = [] { ToggleTimer(), g_eachFrame(); };
    MovesEvenly({"timer_starts", {{0, start}}}, timer);
    MovesEvenly({"timer_stops", {{0, [] { ResetTimer(); }}}}, [&] { timer(), start(); });
    MovesEvenly({"timer_starts_and_stops", {{0, start}, {8, [] { ResetTimer(); }}}}, timer);
    const auto by = [](int minutes) { return [minutes] { NudgeNumber(ToolHit::kFieldMinutes, minutes); }; };
    MovesEvenly({"timer_turns", {{0, by(1)}}}, timer);
    MovesEvenly({"timer_to_one_minute", {{0, by(-4)}}}, timer);   // and the "s" goes
    MovesEvenly({"timer_from_one_minute_and_back", {{0, by(1)}, {5, by(-1)}}}, [&] { timer(), SetTimer(std::chrono::minutes(1), L""), FollowTimer(); });
    MovesEvenly({"timer_pauses", {{0, [] { ToggleTimer(); }}}}, [&] { timer(), start(); });
    MovesEvenly({"timer_turns_round", {{0, by(-12)}}}, timer);
    MovesEvenly({"timer_turns_and_back", {{0, by(8)}, {6, by(-8)}}}, timer);
    // On the overview, its button changes.
    const auto card = [=] { timer(), g_ui.page = ToolPage::kGrid, start(); };
    MovesEvenly({"card_timer_pauses", {{0, [] { ToggleTimer(); }}}}, card);
    MovesEvenly({"card_timer_pauses_and_resumes", {{0, [] { ToggleTimer(); }}, {8, start}}}, card);
	g_eachFrame = nullptr;
	timer();
}
void TheLapsAndPickerMoveEvenly() {
	g_now = 1997.0;
	GoToTab(Tab::Control);
	using namespace Tools;
    // A new lap moves into place also while its page leaves, and when it comes back halfway.
    const auto laps = [] { ResetTimer(), g_ui.page = ToolPage::kStopwatch, g_ui.lapScroll = {}, ToolsNow().stopwatch = {.running = true, .laps = {ToolMs(20000), ToolMs(45000)}}; };
    const auto lap = [] { ToolsNow().stopwatch.laps.push_back(ToolMs(70000)); };
    const auto back = [] { g_ui.page = ToolPage::kGrid; };
    const auto lapAndBack = [=] { lap(), back(); };
    g_eachFrame = [] { ToolsNow().stopwatch.startedAt = ToolClock::now() - ToolMs(83100); };
    MovesEvenly({"lap_then_back", {{0, lap}, {4, back}}}, laps);
    MovesEvenly({"lap_and_back", {{0, lapAndBack}}}, laps);
    MovesEvenly({"lap_and_back_and_there_again", {{0, lapAndBack}, {8, [] { g_ui.page = ToolPage::kStopwatch; }}}}, laps);
    laps();
    for (int i = 0; i < 60; ++i) Draw(Open(), std::nullopt, 1);
    lapAndBack();
    Draw(Open(), std::nullopt, 1);
    if (const float left = g_ui.lapScroll.at.value; left < 10.0f) ++g_failures, std::printf("  FAILED: a lap in the frame that its page leaves is there at once (%.1f)\n", left);
    ToolsNow().stopwatch = {};
    g_eachFrame = nullptr;
    const auto month = [](int by) { return [by] { MoveMonth(by); }; };
    const auto picker = [] { g_ui.page = ToolPage::kWhen, g_form.ofDay = true, g_form.timed = false, g_form.day = {2099, 4, 0, 14, 0, 0, 0, 0}, g_form.month = MonthOfYear::Of(*g_form.day); };
    MovesEvenly({"month_five_to_six_weeks", {{0, month(1)}}}, picker);
    MovesEvenly({"month_six_to_five_weeks", {{0, month(-1)}}}, [&] { picker(), MoveMonth(1); });
    MovesEvenly({"month_twice", {{0, month(1)}, {8, month(1)}}}, picker);
    MovesEvenly({"month_and_back", {{0, month(1)}, {8, month(-1)}}}, picker);
}
void TheFormMovesEvenly() {
    g_now = 1997.0;
    GoToTab(Tab::Control);
    using namespace Tools;
    // Tab goes on from the name.
    const auto form = [] {
        g_editor = {};
        OpenEditor(0);
        IslandKeys::active = true;
        g_store.pointer.hovered = Spot{};
    };
    const auto tab = [](int by) { return [by] { FocusNextField(by); }; };
    g_eachFrame = [] { g_form.caretAt = g_now; };
    MovesEvenly({"form_tab", {{3, tab(1)}}}, form);
    MovesEvenly({"form_tab_and_back", {{3, tab(1)}, {10, tab(-1)}}}, form);
    // Picked from a pull-down, its chip makes room for it, and lets go of it.
    const auto when = [](std::optional<int> minute, bool day) { return [=] { g_editor.SetWhen(day ? std::optional(AddDays(Today(), 1)) : std::nullopt, minute); }; };
    MovesEvenly({"chips_open", {{0, when(1080, true)}}}, form);
    MovesEvenly({"chips_open_and_close", {{0, when(1080, true)}, {8, when({}, false)}}}, form);
    // The switches of the page with both, also turned round halfway.
    const auto both = [&] { form(), OpenWhen(false); };
    MovesEvenly({"time_switched_on", {{0, SwitchTime}}}, both);
    MovesEvenly({"time_switched_on_and_off", {{0, SwitchTime}, {8, SwitchTime}}}, both);
    MovesEvenly({"date_switched_off_and_on", {{0, SwitchDate}, {8, SwitchDate}}}, both);
    g_eachFrame = nullptr;
    IslandKeys::active = false;
    g_form = {}, g_editor = {};
}
void TheRemindersMoveEvenly() {
    g_now = 1997.0;
    GoToTab(Tab::Control);
    using namespace Tools;
    // The list of reminders fills up, and has room again.
    const auto holds = [](size_t count) {
        return [count] {
            g_ui.page = ToolPage::kReminders;
            SomeReminders(count);
        };
    };
    // As in the mod: they were ticked off a while ago, fade, and then go.
    const auto fade = [](size_t count) {
        return [count] { for (size_t i = 0; i < count; ++i) ToolsNow().reminders[i].tickedAt = g_now - kTickSec + Fades::kRow.sec; };
    };
    const auto go = [] { std::erase_if(ToolsNow().reminders, [](const Reminder& r) { return r.tickedAt > 0.0; }); };
    constexpr int kFaded = 22;
    // Checked off, how long until it is due fades out.
    const auto tick = [] { ToolsNow().reminders[0].tickedAt = g_now; };
    const auto untick = [] { ToolsNow().reminders[0].tickedAt = 0.0; };
    const auto soon = [] { g_ui.page = ToolPage::kReminders, SomeReminders(2), ToolsNow().reminders[0].dueUnix = UnixNowSeconds() + 720; };
    MovesEvenly({"reminder_checked", {{0, tick}}}, soon);
    MovesEvenly({"reminder_checked_and_unchecked", {{0, tick}, {8, untick}}}, soon);
    const auto full = holds(kMaxReminders), almost = holds(kMaxReminders - 1);
    MovesEvenly({"reminders_fill_up", {{0, full}}}, almost);
    MovesEvenly({"reminders_fill_up_hovered", {{0, full}}}, [&] { almost(), g_store.pointer.hovered = Spot{HitKind::Tool, ToolHit::kReminderNew}; });
    g_store.pointer.hovered = Spot{};
    MovesEvenly({"reminders_have_room", {{0, fade(1)}, {kFaded, go}}}, full);
    MovesEvenly({"reminders_fill_up_and_have_room", {{0, full}, {8, almost}}}, almost);
    MovesEvenly({"reminders_have_room_and_fill_up", {{0, almost}, {8, full}}}, full);
    MovesEvenly({"reminders_all_go", {{0, fade(kMaxReminders)}, {kFaded, go}}}, full);
    MovesEvenly({"reminders_last_one_saved", {{0, full}}}, [&] { almost(), g_ui.page = ToolPage::kWhen; });
    // The row that is written in opens, closes, and moves on to another one.
    const auto some = [&] { holds(3)(), g_editor = {}; };
    const auto write = [](int64_t id) { return [id] { OpenEditor(id); }; };
    const auto cancel = [] { CancelEditor(); };
    g_eachFrame = [] { g_form.caretAt = g_now; };
    MovesEvenly({"editor_opens", {{0, write(0)}}}, some);
    MovesEvenly({"editor_opens_in_place", {{0, write(2)}}}, some);
    MovesEvenly({"editor_opens_and_closes", {{0, write(2)}, {8, cancel}}}, some);
    MovesEvenly({"editor_goes_to_another", {{0, write(1)}, {12, write(3)}}}, some);
    g_eachFrame = nullptr;
    g_editor = {};
    IslandKeys::active = false;
    holds(0)();
    g_ui.page = 0;

    SomeDevices();
    GoToTab(Tab::Toggles);
    MovesEvenly({"toggles_change", {{0, [] { g_state.devices.Edit().wifi.reported = 0; }}}}, [] { SomeDevices(); });

}
void TheVolumeMovesEvenly() {
    g_now = 1997.0;
    PlayTheMadeUpSong();
    GoToTab(Tab::Media);
    g_state.media.Edit().playing.reported = false;
    const auto point = [](Spot at) { return [at] { g_store.pointer.hovered = at; }; };
    const auto player = [] { Media::g_ui.lyricsOpen = false, g_store.pointer.hovered = Spot{}; };
    MovesEvenly({"volume_opens", {{0, point({HitKind::Transport, kSpeaker})}}, IslandKind::Media}, player);
    MovesEvenly({"volume_closes", {{0, point({})}}, IslandKind::Media}, point({HitKind::Transport, kSpeaker}));
    MovesEvenly({"volume_opens_and_closes", {{0, point({HitKind::Transport, kSpeaker})}, {16, point({})}}, IslandKind::Media, false, 100}, player);
    {   // passing over the speaker opens nothing
        Picture last;
        player();
        Play({"volume_passed_over", {{0, point({HitKind::Transport, kSpeaker})}, {7, point({})}}, IslandKind::Media}, last);
        if (g_renderer->media_.volume_.hotAt > g_now - 2.0) ++g_failures, std::printf("  FAILED: the volume opens as the pointer passes over the speaker\n");
    }
}
void TheLyricsMoveEvenly() {
    g_now = 1997.0;
    PlayTheMadeUpSong();
    GoToTab(Tab::Media);
    g_state.media.Edit().playing.reported = false;
    const auto point = [](Spot at) { return [at] { g_store.pointer.hovered = at; }; };
    const auto sing = [](int64_t at) { return [at] { g_state.media.Edit().positionTicks = at * 10000, ++g_state.media.Edit().seeks; }; };
    const auto words = [&](int64_t at) { return [=] { g_store.pointer.hovered = Spot{}, Lyrics::g_browse.on = false, Media::g_ui.lyricsOpen = true, sing(at)(); }; };
    const auto wheel = [](float by) { return [by] { Lyrics::g_browse.By(by); }; };
    MovesEvenly({"lyrics_go_on", {{0, sing(54500)}}, IslandKind::Media}, words(49000));
    MovesEvenly({"lyrics_after_the_intro", {{0, sing(42500)}}, IslandKind::Media}, words(20000));
    MovesEvenly({"lyrics_hovered", {{0, point({HitKind::LyricLine, 2})}}, IslandKind::Media}, words(49000));
    MovesEvenly({"lyrics_browsed", {{0, wheel(1.0f)}, {4, wheel(1.0f)}, {8, wheel(1.0f)}}, IslandKind::Media, false, 280}, words(49000));
    MovesEvenly({"lyrics_browsed_as_they_go_on", {{0, wheel(-1.0f)}, {10, sing(54500)}}, IslandKind::Media, false, 280}, words(49000));
    Lyrics::g_browse = {};
    g_store.pointer.hovered = Spot{};
    Media::g_ui.lyricsOpen = false;
}

// Settings, and what they rewrite, changed while it is in sight. Each has to end where it does without motion, also when
// it is taken back halfway.
void PublishShown() { g_publishedSettings = std::make_shared<Settings>(g_shown); }
std::function<void()> HoursOnTheClock(bool all) { return [all] { g_shown.use24HourClock = all, PublishShown(); }; }
void WhileSettingsChange(const std::function<void(const Settings& kept, const std::function<void()>& base)>& moves) {
    g_now = 1997.0;
    g_fixedHour = 15;
    const Settings kept = g_shown;
    moves(kept, [&] {
        g_shown = kept;
        g_shown.clockFollowSystem = g_shown.use24HourClock = g_shown.weatherFeelsLike = g_shown.weatherFahrenheit = false;
        g_shown.karaokeLyrics = true;
        g_store.pointer.hovered = Spot{};
        PublishShown();
    });
    g_shown = kept;
    PublishShown();
}
void TheClosedIslandKeepsUp() {
    WhileSettingsChange([](const Settings&, const std::function<void()>& base) {
        AddForecast();
        const auto closed = [&] {
            base();
            g_shown.weather = g_shown.weatherInPill = g_shown.weatherRainNote = true;
            g_state.weather.Edit().lastUpdated = g_now;
            g_state.alerts.Edit().battery = {.percent = 60};
        };
        const auto pill = [&](const char* name, std::vector<std::pair<int, std::function<void()>>> acts, const std::function<void()>& from) {
            MovesEvenly({.name = name, .acts = std::move(acts), .closed = true, .lands = true}, from);
        };
        const auto seconds = [](bool on) { return [on] { g_shown.secondsCollapsed = on; }; };
        const auto battery = [&] { closed(), g_shown.batteryInPill = PillBattery::On; };
        const auto plug = [](bool in) { return [in] { g_state.alerts.Edit().battery.plugged = in; }; };
        pill("closed_24_hours", {{3, HoursOnTheClock(true)}}, closed);
        pill("closed_24_hours_and_back", {{3, HoursOnTheClock(true)}, {10, HoursOnTheClock(false)}}, closed);
        pill("closed_seconds", {{3, seconds(true)}}, closed);
        pill("closed_seconds_and_back", {{3, seconds(false)}, {10, seconds(true)}}, [&] { closed(), seconds(true)(); });
        pill("closed_feels_like", {{3, [] { g_shown.weatherFeelsLike = true; }}}, closed);
        MovesEvenly({.name = "closed_charges", .acts = {{3, plug(true)}}, .closed = true}, battery);
        MovesEvenly({.name = "closed_charges_and_stops", .acts = {{3, plug(true)}, {9, plug(false)}}, .closed = true}, battery);
    });
}
// Gaps and soft ends are cut out and not painted black. On white, that would show.
void NothingIsPaintedBlack() {
    Draw(Open(), std::nullopt, 1);   // the renderer makes its brushes with its first picture
    const auto look = [](const char* name, const std::function<void()>& draw) {
        g_renderer->BeginFrameResources();
        g_renderer->target_->BeginDraw();
        g_renderer->target_->Clear(IslandUI::White(1.0f));
        draw();
        g_renderer->target_->EndDraw();
        const Picture drawn = CaptureWindow();
        size_t dark = 0;
        for (size_t k = 0; k < drawn.bgra.size(); k += 4) dark += std::max({drawn.bgra[k], drawn.bgra[k + 1], drawn.bgra[k + 2]}) < 200;
        if (dark) ++g_failures, std::printf("  FAILED %s paints black: %zu\n", name, dark);
    };
    const D2D1_RECT_F pill = D2D1::RectF(20.0f, 20.0f, 300.0f, 78.0f);
    look("the bolt", [] { g_renderer->glyphs_.DrawBattery({60.0f, 60.0f}, 48.0f, 0.8f, true, IslandUI::White(1.0f)); });
    AppState state;
    state.alerts.Edit().notification.count = 3;
    look("the count of notifications", [&] { g_renderer->alerts_.DrawNotification(state, pill); });
    state.mediaSources.Edit() = {{.aumid = L"a", .badge = L"A", .playing = true}, {.aumid = L"b", .badge = L"B", .playing = true}};
    look("the dot of an app that plays", [&] { g_renderer->media_.DrawSourceDock(state, 20.0f, 60.0f, false); });
    state.tools.Edit().stopwatch.running = true;
    look("the hand of the stopwatch", [&] { g_renderer->tools_.live_.DrawLiveBubble(*state.tools, pill, 1.0f); });
    ScrollList list{.target = 50.0f, .at = 50.0f};
    look("a list that scrolls", [&] { const ListView view(*g_renderer, list, pill, 200.0f); });
    look("a long title", [&] { const ScrollingText::SoftLine line(g_renderer->titles_, pill, 1.0f, 1.0f); });
}
// Several notifications from one app: the count comes up on the icon, and the icon makes room for it.
void TheCountPopsIn() {
    WhileSettingsChange([](const Settings&, const std::function<void()>& base) {
        const auto arrives = [](const wchar_t* text) {
            return [text] { Reducer::Apply(g_state, Alerts::NotificationsArrived{{{.active = true, .app = L"Mail", .aumid = L"Mail", .title = L"Somebody", .body = text}}}, g_now); };
        };
        const auto first = [&] { base(), g_state.alerts.Edit().notification = {}, arrives(L"The first message")(); };
        MovesEvenly({.name = "count_second", .acts = {{3, arrives(L"The second one")}}, .kind = IslandKind::Notification, .closed = true}, first);
        MovesEvenly({.name = "count_second_and_third", .acts = {{3, arrives(L"The second one")}, {40, arrives(L"And a third")}}, .kind = IslandKind::Notification, .closed = true}, first);
        // The third one comes while the second one's words are on their way: nothing jumps.
        for (const int at : {5, 7, 9, 11, 14, 18}) {
            Picture last;
            first();
            const std::vector<float> c = Play({.name = std::format("count_third_at_{}", at).c_str(), .acts = {{3, arrives(L"The second one")}, {at, arrives(L"And a third")}}, .kind = IslandKind::Notification, .closed = true}, last);
            for (int i = at; i < at + 3; ++i) {
                if (c[i] > 1.5f * std::max(c[at - 1], c[at + 3]) + 60.0f) ++g_failures, std::printf("  FAILED: a third notification at %d jumps by %.0f, after %.0f\n", at, c[i], c[at - 1]);
            }
        }
        g_state.alerts.Edit().notification = {};
    });
}
void TheSystemKeepsUp() {
    WhileSettingsChange([](const Settings&, const std::function<void()>& base) {
        GoToTab(Tab::System);
        const auto battery = [](bool on) { return [on] { g_state.system.Edit().battery = on ? 76 : -1; }; };
        const auto page = [&](int shown, bool on) {
            return [&, shown, on] {
                base();
                ALaptop();
                battery(on)();
                System::shown = shown;
                FillTheGraphsOnTheQuarter();
            };
        };
        MovesEvenly({"system_battery_comes", {{3, battery(true)}}}, page(0, false));
        MovesEvenly({"system_battery_goes", {{3, battery(false)}}}, page(0, true));
        MovesEvenly({"system_battery_comes_and_goes", {{3, battery(true)}, {10, battery(false)}}}, page(0, false));
        MovesEvenly({"system_battery_goes_and_comes", {{3, battery(false)}, {10, battery(true)}}}, page(0, true));
        MovesEvenly({"system_battery_goes_from_memory", {{3, battery(false)}}}, page(3, true));
        MovesEvenly({"system_battery_goes_from_its_page", {{3, battery(false)}}}, page(6, true));
        MovesEvenly({"system_opens_as_battery_goes", {{3, battery(false)}, {8, [] { System::shown = 3; }}}}, page(0, true));
        System::shown = 0;
        g_state.system.Edit() = {};
    });
}
// Hidden and shown again from the right-click menu.
void TheStatsKeepUp() {
    WhileSettingsChange([](const Settings&, const std::function<void()>& base) {
        GoToTab(Tab::System);
        using Stats = std::vector<int>;
        const auto show = [](Stats to) { return [to] { System::PagesChanged(g_shown.systemPages, to), g_shown.systemPages = to; }; };
        const auto page = [&](int shown, Stats pages) {
            return [&, shown, pages] {
                base();
                ALaptop();
                System::shown = shown, g_shown.systemPages = pages;
                FillTheGraphsOnTheQuarter();
            };
        };
        const Stats every{0, 1, 2, 3, 4, 5};
        MovesEvenly({"system_hides_graphics", {{3, show({0, 2, 3, 4, 5})}}}, page(0, every));
        MovesEvenly({"system_shows_graphics", {{3, show(every)}}}, page(0, {0, 2, 3, 4, 5}));
        MovesEvenly({"system_hides_two", {{3, show({1, 2, 3, 4, 5})}, {10, show({1, 2, 4, 5})}}}, page(0, every));
        MovesEvenly({"system_hides_and_shows", {{3, show({0, 1, 3})}, {9, show({0, 1, 2, 3})}}}, page(0, {0, 1, 2, 3}));
        MovesEvenly({"system_three_to_two", {{3, show({0, 4})}}}, page(0, {0, 2, 4}));
        MovesEvenly({"system_hides_the_open_one", {{3, show({0, 1, 3, 4, 5})}}}, page(3, every));
        MovesEvenly({"system_only_one_left", {{3, show({2})}}}, page(0, {0, 2}));
        MovesEvenly({"system_no_longer_the_only_one", {{3, show({0, 2})}}}, page(0, {2}));
        MovesEvenly({"system_one_left_on_its_page", {{3, show({2})}}}, page(3, {0, 2}));
        System::shown = 0;
        g_state.system.Edit() = {};
    });
}
void TheMusicKeepsUp() {
    WhileSettingsChange([](const Settings& kept, const std::function<void()>& base) {
        const auto seconds = [](bool on) { return [on] { g_shown.secondsCollapsed = on; }; };
        PlayTheMadeUpSong();
        GoToTab(Tab::Media);
        g_state.media.Edit().playing.reported = false;
        const auto music = [&](bool words) {
            return [&, words] {
                base();
                g_shown.mediaPillClock = g_shown.collapsedLyrics = true;
                Media::g_ui.lyricsOpen = words;
                g_state.media.Edit().positionTicks = 49000LL * 10000, ++g_state.media.Edit().seeks;
            };
        };
        const auto sings = [](bool on) { return [on] { g_shown.karaokeLyrics = on; }; };
        const auto total = [](bool on) { return [on] { g_shown.showTotalTime = on; }; };
        MovesEvenly({"music_24_hours", {{3, HoursOnTheClock(true)}}, IslandKind::Media, true}, music(false));
        MovesEvenly({"music_24_hours_and_back", {{3, HoursOnTheClock(true)}, {10, HoursOnTheClock(false)}}, IslandKind::Media, true}, music(false));
        MovesEvenly({"music_seconds", {{3, seconds(true)}}, IslandKind::Media, true}, music(false));
        MovesEvenly({"music_sings_along", {{3, sings(false)}}, IslandKind::Media, true}, music(false));
        MovesEvenly({"words_sing_along", {{3, sings(false)}}, IslandKind::Media}, music(true));
        MovesEvenly({"words_sing_along_and_back", {{3, sings(false)}, {8, sings(true)}}, IslandKind::Media}, music(true));
        MovesEvenly({"player_total_time", {{3, total(!kept.showTotalTime)}}, IslandKind::Media}, music(false));
        MovesEvenly({"player_total_time_and_back", {{3, total(!kept.showTotalTime)}, {10, total(kept.showTotalTime)}}, IslandKind::Media}, music(false));
        Media::g_ui.lyricsOpen = false;
    });
}
// With music, the island at rest isn't cut to its shape, so nothing on it may stick out while it changes.
void TheOutlineStays(const char* name, const std::function<void()>& act) {
    const auto step = [] {
        const Activity open = Open(IslandKind::Media);
        g_now += 1.0 / 60.0;
        g_renderer->Render(g_state, g_shown, open, std::nullopt, 0.0f, open.width, open.height, false, false, g_now);
    };
	for (int i = 0; i < 91; ++i) step();
	const Picture rest = Capture();
	if (rest.bgra.empty()) ++g_failures, std::printf("  FAILED %s: nothing is drawn\n", name);
    act();
    size_t most = 0;
    for (int i = 0; i < 40; ++i) {
		step();
		const Picture now = Capture();
		const bool sameSize = now.width == rest.width && now.height == rest.height;
		size_t out = sameSize ? 0 : rest.bgra.size() / 4;
        for (size_t k = 3; sameSize && k < now.bgra.size(); k += 4) out += std::abs(int(now.bgra[k]) - int(rest.bgra[k])) > 2;
        most = std::max(most, out);
    }
    if (most) ++g_failures, std::printf("  FAILED %s: %zu pixels of its outline change\n", name, most);
}
void TheWeatherPagesKeepUp() {
    WhileSettingsChange([](const Settings&, const std::function<void()>& base) {
        AddForecast();
        GoToTab(Tab::Weather);
        const auto page = [&](std::vector<int> pages, int mode = 0) {
            return [&, pages, mode] { base(), Weather::mode = mode, g_shown.weatherPages = pages, g_state.weather.Edit().lastUpdated = g_now; };
        };
        const auto pages = [](std::vector<int> to) { return [to] { Weather::PagesChanged(g_shown.weatherPages, to), g_shown.weatherPages = to; }; };
        const std::vector<int> every{0, 1, 2, 3, 4, 5, 6};
        MovesEvenly({"weather_24_hours", {{3, HoursOnTheClock(true)}}}, page(every));
        MovesEvenly({"weather_24_hours_and_back", {{3, HoursOnTheClock(true)}, {10, HoursOnTheClock(false)}}}, page(every));
        const auto grid = [&](std::vector<int> of, int mode) { return [&, of, mode] { page(of, mode)(), g_store.tabs.choosing = true; }; };   // where they show
        MovesEvenly({"weather_fewer_pages", {{3, pages({0, 2, 5})}}}, grid(every, 2));
        MovesEvenly({"weather_more_pages", {{3, pages(every)}}}, grid({0, 2, 5}, 5));
        MovesEvenly({"weather_fewer_pages_and_back", {{3, pages({0, 2, 5})}, {10, pages(every)}}}, grid(every, 2));
        g_store.tabs.choosing = false;
        MovesEvenly({"weather_shown_page_goes", {{3, pages({0, 1})}}}, page(every, 4));
        MovesEvenly({"weather_one_page", {{3, pages({0})}}}, page(every));
        MovesEvenly({"weather_one_page_and_back", {{3, pages({0})}, {8, pages({0, 1})}}}, page(every));
        Weather::mode = 0;
    });
}
void TheUnitsKeepUp() {
    WhileSettingsChange([](const Settings&, const std::function<void()>& base) {
        AddForecast();
        GoToTab(Tab::Weather);
        const auto page = [&](std::vector<int> pages, int mode = 0) {
            return [&, pages, mode] { base(), Weather::mode = mode, g_shown.weatherPages = pages, g_state.weather.Edit().lastUpdated = g_now; };
        };
        const auto pages = [](std::vector<int> to) { return [to] { Weather::PagesChanged(g_shown.weatherPages, to), g_shown.weatherPages = to; }; };
        const std::vector<int> every{0, 1, 2, 3, 4, 5, 6};
        const auto units = [](bool imperial) { return [imperial] { g_shown.weatherFahrenheit = imperial; }; };
        for (const auto& [name, mode] : {std::pair{"rain_other_units", 1}, {"wind_other_units", 2}, {"humidity_other_units", 4}, {"visibility_other_units", 5}, {"pressure_other_units", 6}}) {
            MovesEvenly({.name = name, .acts = {{3, units(true)}}, .counts = true}, page(every, mode));
        }
        MovesEvenly({.name = "wind_other_units_and_back", .acts = {{3, units(true)}, {10, units(false)}}, .counts = true}, page(every, 2));
        MovesEvenly({.name = "pressure_other_units_and_on", .acts = {{3, units(true)}, {10, [] { Weather::mode = 2; }}}, .counts = true}, page(every, 6));
        const auto feels = [](bool on) { return [on] { g_shown.weatherFeelsLike = on; }; };
        MovesEvenly({.name = "weather_feels_like", .acts = {{3, feels(true)}}, .counts = true}, page(every));
        MovesEvenly({.name = "weather_feels_like_and_back", .acts = {{3, feels(true)}, {8, feels(false)}}, .counts = true}, page(every));
        page(every)();
        TheOutlineStays("weather_outline_feels_like", feels(true));
        TheOutlineStays("weather_outline_units", units(true));
        base();
        MovesEvenly({"weather_two_pages", {{3, pages({0, 1})}}}, page({0}));
        Weather::mode = 0;
    });
}
void TheToolsKeepUp() {
    WhileSettingsChange([](const Settings&, const std::function<void()>& base) {
        using namespace Tools;
        GoToTab(Tab::Control);
        const auto tools = [&](int at, int reminders) { return [&, at, reminders] { base(), SomeReminders(reminders), g_ui.page = at; }; };
        MovesEvenly({"card_24_hours", {{3, HoursOnTheClock(true)}}}, tools(ToolPage::kGrid, 1));
        MovesEvenly({"reminders_24_hours", {{3, HoursOnTheClock(true)}}}, tools(ToolPage::kReminders, 4));
        MovesEvenly({"reminders_24_hours_and_back", {{3, HoursOnTheClock(true)}, {10, HoursOnTheClock(false)}}}, tools(ToolPage::kReminders, 4));
        const auto timer = [&] { tools(ToolPage::kTimer, 0)(), StartTimer(ToolMs(25 * 60 * 1000), L""); };
        g_eachFrame = [] { ToolsNow().timer.endsAt = ToolClock::now() + ToolMs(299900); };   // its seconds stay
        MovesEvenly({"timer_24_hours", {{3, HoursOnTheClock(true)}}}, timer);
        const auto both = [&] {   // the timer is paused, and the stopwatch runs
            timer();
            g_ui.page = ToolPage::kGrid;   // the time stays on the pill
            ToggleTimer();
            ToolsNow().stopwatch = {.running = true};
        };
        g_eachFrame = [] { ToolsNow().timer.endsAt = ToolClock::now() + ToolMs(299900), ToolsNow().stopwatch.startedAt = ToolClock::now() - ToolMs(83100); };
        MovesEvenly({.name = "pill_timer_resumes", .acts = {{3, ToggleTimer}}, .closed = true, .tool = true}, both);
        MovesEvenly({.name = "pill_timer_resumes_and_pauses", .acts = {{3, ToggleTimer}, {9, ToggleTimer}}, .closed = true, .tool = true}, both);
        ToolsNow().stopwatch = {};
        ResetTimer();
        g_eachFrame = nullptr;
        g_ui.page = 0;
    });
}
void TheTypingKeepsUp() {
    WhileSettingsChange([](const Settings&, const std::function<void()>& base) {
        using namespace Tools;
        GoToTab(Tab::Control);
        const auto tools = [&](int at, int reminders) { return [&, at, reminders] { base(), SomeReminders(reminders), g_ui.page = at; }; };
        const auto key = [](WPARAM which) { return [which] { FormKeyDown(which, false, false); }; };
        const auto form = [&] {
            tools(0, 0)();
            g_editor = {};
            OpenEditor(0);
            IslandKeys::active = true;
            g_editor.name.Set(L"Take the sourdough out of the oven before it burns the kitchen");
        };
        g_eachFrame = [] { g_form.caretAt = g_now; };
        MovesEvenly({"long_name_tab", {{3, [] { FocusNextField(1); }}}}, form);
        MovesEvenly({"long_name_home", {{3, key(VK_HOME)}}}, form);
        MovesEvenly({"long_name_home_and_end", {{3, key(VK_HOME)}, {10, key(VK_END)}}}, form);
        const auto starts = [=](int on) { return [=] { g_shown.firstDayOfWeek = on, PublishShown(); }; };
        const auto picker = [&] { form(), starts(0)(), OpenWhen(false); };
        MovesEvenly({"picker_starts_on_monday", {{3, starts(1)}}}, picker);
        MovesEvenly({"picker_starts_on_monday_and_back", {{3, starts(1)}, {10, starts(0)}}}, picker);
        MovesEvenly({"picker_starts_on_monday_in_another_month", {{3, starts(1)}, {8, [] { MoveMonth(1); }}}}, picker);
        // What is typed shows at once, also while the text is on its way.
        form();
        for (int i = 0; i < 60; ++i) Draw(Open(), std::nullopt, 1);
        const Animated& scroll = g_renderer->tools_.reminders_.card_.field_.fieldScroll_;
        key(VK_HOME)();
        for (int i = 0; i < 4; ++i) Draw(Open(), std::nullopt, 1);
        const bool glided = scroll.value > 1.0f;
        g_editor.name.Insert(L"B");
        Draw(Open(), std::nullopt, 1);
        if (!glided || scroll.value != 0.0f) ++g_failures, std::printf("  FAILED: Home glides (%d), and a letter ends that at once (%.1f)\n", glided, scroll.value);
        g_eachFrame = nullptr;
        IslandKeys::active = false;
        g_form = {};
        g_ui.page = 0;
        SomeReminders(3);
        GoToTab(Tab::Calendar);
        MovesEvenly({"calendar_reminders_24_hours", {{3, HoursOnTheClock(true)}}}, base);
    });
}
int main() {
    Renderer renderer;
    if (!SetTheScene(renderer)) return 2;
    // Each group has a run of its own, so they can be checked at the same time (see PARTS in build.py).
    constexpr void (*kParts[])() = {TheSystemMovesEvenly, TheNextFigureMovesEvenly, TheWeatherMovesEvenly, TheTimerMovesEvenly, TheLapsAndPickerMoveEvenly, TheFormMovesEvenly, TheRemindersMoveEvenly,
                                    TheClockMovesEvenly, TheVolumeMovesEvenly, TheLyricsMoveEvenly, TheClosedIslandKeepsUp, TheSystemKeepsUp, NothingIsPaintedBlack,
                                    TheCountPopsIn, TheMusicKeepsUp, TheWeatherPagesKeepUp, TheUnitsKeepUp, TheToolsKeepUp, TheTypingKeepsUp, TheStatsKeepUp};
    const wchar_t* part = wcsstr(GetCommandLineW(), L"--part=");
    for (int i = 0; i < static_cast<int>(std::size(kParts)); ++i) {
        if (!part || _wtoi(part + 7) == i) kParts[i]();
    }
    std::printf(g_failures ? "%d check(s) failed\n" : "all motion tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
