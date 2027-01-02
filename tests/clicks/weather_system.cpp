// The weather and system pages, and their graphs.
// The weather's numbers count through the thousands, and the sign after them isn't part of it.
void TheWeatherCounts() {
    using Weather::Counted;
    CHECK(Counted(L"10", L"1,024", 0.0f) == L"10");
    CHECK(Counted(L"10", L"1,024", 0.5f) == L"517");
    CHECK(Counted(L"10", L"1,024", 0.99f) == L"1,014");
    CHECK(Counted(L"1,024", L"62%", 0.0f) == L"1,024");
    CHECK(Counted(L"12\u00B0", L"80%", 1.0f) == L"80");
    const auto count = [](std::wstring from, std::wstring to, float t) { FigureUI::CountNumbers(from, to, t); return std::pair{from, to}; };
    CHECK(count(L"H:10\u00B0 L:-5\u00B0", L"H:50\u00B0 L:23\u00B0", 0.5f) == std::pair(std::wstring(L"H:30\u00B0 L:9\u00B0"), std::wstring(L"H:30\u00B0 L:9\u00B0")));
    CHECK(count(L"H:10\u00B0 L:-5\u00B0", L"H:50\u00B0 L:23\u00B0", 1.0f).second == L"H:50\u00B0 L:23\u00B0");
    CHECK(count(L"Gusts 28 km/h", L"Gusts 18 mph", 0.5f) == std::pair(std::wstring(L"Gusts 23 km/h"), std::wstring(L"Gusts 23 mph")));   // each keeps its words
    CHECK(count(L"Sunset", L"12\u00B0", 0.5f) == std::pair(std::wstring(L"Sunset"), std::wstring(L"12\u00B0")) && count(L"H:10\u00B0", L"H:50\u00B0 L:23\u00B0", 0.5f).first == L"H:10\u00B0");
    // From inches of rain to miles an hour, the decimals go one by one, and come back the same way.
    CHECK(Counted(L"0.57", L"9", 0.0f) == L"0.57" && Counted(L"0.57", L"9", 0.5f) == L"5.2" && Counted(L"0.57", L"9", 0.9f) == L"8");
    CHECK(Counted(L"9", L"0.57", 0.1f) == L"8" && Counted(L"9", L"0.57", 0.5f) == L"5.2" && Counted(L"9", L"0.57", 1.0f) == L"0.57");
    CHECK(Counted(L"30.12", L"6", 1.0f) == L"6" && Counted(L"6", L"30.12", 1.0f) == L"30.12" && Counted(L"0.3", L"1,024", 1.0f) == L"1,024");
    double before = 0.0;   // they count up from .00
    bool up = true;
    for (int i = 0; i <= 100; ++i) {
        const double now = std::wcstod(Counted(L"9", L"0.57", static_cast<float>(i) / 100.0f).c_str(), nullptr), part = now - std::floor(now + 1e-9);
        up = up && part >= before - 1e-6, before = part;
    }
    CHECK(up && std::fabs(before - 0.57) < 1e-6);
    CHECK(Counted(L"--", L"5", 0.5f).empty() && Counted(L"", L"5", 0.5f).empty());
}

// A reading's peak keeps its height while the graph moves on, and nothing on it changes when the next reading comes in.
void TheGraphKeepsItsShape() {
    System::Readings st;
    st.valid = true;
    const auto add = [&](double at) { st.past.push_back({at, {0, 0, 0, std::fmod(at, 7.0) == 0.0 ? 90.0f : 5.0f, 0, 0}}); };
    for (double at = 1000.0; at <= 1070.0; at += 1.0) add(at);
    float low = 1e9f, high = 0.0f, moved = 0.0f;
    for (double now = 1070.0; now < 1075.0; now += 0.05) {
        const auto before = g_testRenderer->system_.GraphOf(st, System::kDisk, now).line;
        if (now >= st.past.back().at + 1.0) {
            add(st.past.back().at + 1.0);
            const auto after = g_testRenderer->system_.GraphOf(st, System::kDisk, now).line;
            for (size_t i = 0; i < after.size(); ++i) moved = std::max(moved, std::fabs(after[i] - before[i]));
        }
        const float top = *std::ranges::max_element(before);
        low = std::min(low, top), high = std::max(high, top);
    }
    CHECK(high - low < 0.1f && moved < 0.01f);
    if (high - low >= 0.1f || moved >= 0.01f) std::printf("  the peak goes from %.2f to %.2f, and a new reading moves it by %.2f\n", low, high, moved);
}
// It covers a minute, with nothing before the first reading, and moves as fast as it does later.
void TheGraphKeepsItsPace() {
    for (const double seconds : {5.0, 20.0, 50.0}) {
        System::Readings st;
        st.valid = true;
        for (double at = 1000.0; at <= 1000.0 + seconds; at += 1.0) st.past.push_back({at, {0, 0, 0, 50.0f, 0, 0}});
        // Where it begins, in seconds before its end.
        const auto begins = [&](double now) {
            const auto graph = g_testRenderer->system_.GraphOf(st, System::kDisk, now);
            CHECK(std::ranges::min(graph.line) > 20.0f);   // it is at its level from there on
            return (1.0f - graph.begin) * 60.0f;
        };
        const float before = begins(1000.0 + seconds), after = begins(1001.0 + seconds);
        CHECK(std::fabs(before - (static_cast<float>(seconds) - 2.3f)) < 0.01f);
        CHECK(std::fabs(after - before - 1.0f) < 0.01f);
    }
    System::Readings first;
    first.past.push_back({1000.0, {}});
    CHECK(g_testRenderer->system_.GraphOf(first, System::kDisk, 1001.0).begin == 1.0f);   // it hasn't come in yet
}
// As a bar opens, its color fills it from its level to the end, wherever the level goes on the way.
void TheColorFillsTheOpeningBar() {
    using FigureUI::Unfolding;
    CHECK(std::fabs(Unfolding({0.0f, 0.3f, 0.0f}).ColorEnd(200.0f) - 60.0f) < 0.001f && Unfolding({1.0f, 0.3f, 0.0f}).ColorEnd(200.0f) == 200.0f);
    CHECK(Unfolding({0.0f, 0.0f, 0.0f}).ColorEnd(200.0f) == 0.0f);
    for (const float level : {0.0f, 0.3f, 1.0f}) {
        float last = 0.0f;
        for (float open = 0.0f; open <= 1.0f; open += 0.05f) {
            const float end = Unfolding({open, level, 0.0f}).ColorEnd(200.0f);
            CHECK(end >= last && end <= 200.0f);
            last = end;
        }
    }
}
// There is a line every 15 seconds, a quarter of the width apart, and each moves left as fast as the graph.
void TheTimeLinesMoveWithTheGraph() {
    const auto before = System::View::TimeLinesAt(1070.0), after = System::View::TimeLinesAt(1071.0);
    const float width = System::View::kRight - System::View::kLeft;
    CHECK(before.size() == 4 && after.size() == 4);
    if (before.size() != 4 || after.size() != 4) return;
    for (size_t i = 0; i < 4; ++i) CHECK(std::fabs(before[i] - after[i] - width / 60.0f) < 0.01f);
    CHECK(std::fabs(before[1] - before[0] - width / 4.0f) < 0.01f);
}
// Wherever a time line falls between two pixels, it is as bright, so it doesn't flicker as it moves.
void TheTimeLinesDoNotFlicker() {
    for (const float thick : {0.7f, 0.875f, 1.05f, 1.4f, 2.1f, 3.5f}) {
        float least = 1e9f, most = 0.0f;
        for (int step = 0; step < 100; ++step) {
            const float middle = 200.0f + static_cast<float>(step) / 100.0f;
            const auto line = System::View::SoftLineAt(middle, thick);
            float sum = 0.0f, squares = 0.0f, balance = 0.0f;
            for (int i = 0; i < line.count; ++i) {
                const float strength = line.strength[static_cast<size_t>(i)];
                sum += strength, squares += strength * strength, balance += strength * (static_cast<float>(line.first + i) + 0.5f);
            }
            CHECK(std::fabs(sum / thick - 1.0f) < 0.01f && std::fabs(balance / sum - middle) < 0.15f);
            least = std::min(least, squares), most = std::max(most, squares);
        }
        CHECK(most < least * 1.02f);
    }
}
// Without weather, the last reading stays, for the pill and the tab to fade out with. Another city or unit begins anew.
void TurningTheWeatherOffKeepsWhatFadesOut() {
    const auto published = g_publishedSettings;
    const auto kept = StateStore::app.weather;
    const auto weatherAfter = [](bool on, const wchar_t* city) {
        Settings was;
        was.weather = true, was.weatherCity = L"Oslo";
        Settings now = was;
        now.weather = on, now.weatherCity = city;
        StateStore::app.weather.Edit().hasData = true;
        TellWhatChanged(was, now);
        ApplyEvents();
        return StateStore::app.weather->hasData;
    };
    CHECK(weatherAfter(false, L"Oslo") && weatherAfter(false, L"Rome"));
    CHECK(!weatherAfter(true, L"Rome"));
    Settings off;
    off.weather = false;
    StateStore::app.weather.Edit().hasData = true;
    TellWhatChanged(off, Settings{});   // on again: what it was may be long ago, or of another city
    ApplyEvents();
    CHECK(!StateStore::app.weather->hasData);
    StateStore::app.weather = kept;
    g_publishedSettings = published;
    PublishState();
}

// Near the poles, the sun can stay up or down all day, or set after midnight.
void TheForecastKnowsTheMidnightSun() {
    Settings settings = g_testSettings;
    AppState state;
    Weather::Snapshot& w = state.weather.Edit();
    w.hasData = true, w.hourCount = 6;
    for (int i = 0; i < 6; ++i) w.hours[i] = {.minutes = 720 + 180 * i, .code = 113, .temp = {-20.0f, -3.0f}};
    w.days[0] = {{24.0f, 76.0f}, {12.0f, 53.0f}}, w.dayCount = 1;
    const auto card = [&] { return g_testRenderer->weather_.BuildCard(state, settings, 0.0); };
    for (const bool up : {true, false}) {   // in March it is up at one of them, and down at the other
        w.lat = up ? -89.0 : 89.0, w.lon = 0.0;
        const auto hours = card().hours;
        CHECK(hours.size() == 6 && std::ranges::all_of(hours, [&](const auto& h) { return IslandWeather::IsDark(h.look.phase) != up; }));
    }
    w.sun.fill({120, 5});
    const auto hours = card().hours;
    CHECK(hours.size() == 8 && hours[5].event == 2 && hours[5].minutes == 1445 && hours[6].event == 1 && hours[6].minutes == 1560);
    w.sun = {{{120, 5}, {-1, 5}, {-1, -1}}};   // it sets after midnight, and then stays down
    const auto dark = card().hours;
    CHECK(dark.size() == 7 && dark[5].event == 2 && dark[5].minutes == 1445 && !dark[6].event);
    settings.weatherFahrenheit = true;   // as wttr.in rounds it, like the temperature now
    CHECK(card().highLow == L"H 76\x00B0 \x00B7 L 53\x00B0" && card().hours[0].temp == L"-3\x00B0");
    w.day = Weather::TimeThere(w.utcOffsetMin).day + 3;   // the PC's date was set back since
    CHECK(card().days.size() == 1 && card().days[0].name == L"Today");
}

// From one weather graph to the next, the line bends, and a click on the way there carries on from where it is.
void TheWeatherGraphBends() {
    AppState state;
    Weather::Snapshot& w = state.weather.Edit();
    w.hasData = true, w.hourCount = 6;
    for (int i = 0; i < 6; ++i) w.hours[i] = {.minutes = Weather::MinutesNow(w.utcOffsetMin) + 60 * (i + 1), .temp = {12.0f}, .windKmph = 10, .gustKmph = 30, .uvIndex = 1, .humidityPct = 95, .visibilityKm = 2, .pressureHpa = 1000.0 + 5 * i};
    Settings settings = g_testSettings;
    settings.weather = true, settings.weatherPages = {0, 1, 2, 3, 4, 5, 6};
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
    const auto middle = [&](double after) {
        g_testNow += after;
        w.lastUpdated = g_testNow;
        g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, open.width, open.height, true, false, g_testNow);
        return g_testRenderer->weather_.graph_.shape.line[Weather::GraphShape::kSteps / 2];
    };
    GoToTab(Tab::Weather);
    Weather::mode = 3;
    for (int i = 0; i < 60; ++i) middle(0.02);
    const float low = middle(0.02);
    Weather::mode = 4;
    float last = low, jump = 0.0f;
    const auto on = [&](int frames) {
        for (int i = 0; i < frames; ++i) {
            const float at = middle(0.016);
            jump = std::max(jump, std::fabs(at - last));
            last = at;
        }
    };
    on(10);
    CHECK(last > low + 3.0f);   // on its way up
    Weather::mode = 5;          // changed your mind
    on(40);
    Weather::mode = 4;
    on(60);
    CHECK(jump < 5.5f && last > low + 15.0f);
    Weather::mode = 0;          // no graph here: it fades as it is, and the next one begins anew
    jump = 0.0f;
    on(4);
    CHECK(jump < 0.01f && g_testRenderer->weather_.graph_.shape.alpha == 1.0f);
    on(60);
    CHECK(g_testRenderer->weather_.graph_.shape.alpha == 0.0f);
}

// The precipitation bars rise on a spring, glide to a new reading, and stay as high as they are while they fade out.
void ThePrecipitationBarsRise() {
    AppState state;
    Weather::Snapshot& w = state.weather.Edit();
    w.hasData = true, w.hourCount = 6;
    const auto rain = [&](double mm) {
        for (int i = 0; i < 6; ++i) w.hours[i] = {.minutes = Weather::MinutesNow(w.utcOffsetMin) + 60 * (i + 1), .temp = {12.0f}, .chanceRain = 90, .precipMm = mm};
    };
    rain(7.6);   // two thirds
    Settings settings = g_testSettings;
    settings.weather = true, settings.weatherPages = {0, 1, 2};
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
    const auto frame = [&] {
        g_testNow += 1.0 / 60.0;
        w.lastUpdated = g_testNow;
        g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, open.width, open.height, true, false, g_testNow);
        return g_testRenderer->weather_.bars_[1].value;
    };
    // The most it moves in a frame. It never turns back or goes past.
    const auto glide = [&](float from, float to) {
        float last = from, most = 0.0f;
        for (int i = 0; i < 90; ++i) {
            const float at = frame(), step = (at - last) * (to > from ? 1.0f : -1.0f);
            CHECK(step >= -0.0001f);
            most = std::max(most, step), last = at;
        }
        CHECK(std::fabs(last - to) < 0.005f);
        return most;
    };
    GoToTab(Tab::Weather);
    Weather::mode = 0;
    for (int i = 0; i < 90; ++i) frame();
    Weather::mode = 1;
    const float rise = glide(0.0f, 2.0f / 3.0f);
    CHECK(rise > 0.01f && rise < 0.12f);
    rain(2.5);
    CHECK(glide(2.0f / 3.0f, 1.0f / 3.0f) < 0.08f);
    Weather::mode = 2;
    for (int i = 0; i < 30; ++i) CHECK(std::fabs(frame() - 1.0f / 3.0f) < 0.005f);
    Weather::mode = 1;   // and up again from the bottom
    CHECK(frame() == 0.0f);
    glide(0.0f, 1.0f / 3.0f);
    Weather::mode = 0;
    for (int i = 0; i < 60; ++i) frame();
}

// The unit beside a number that counts stays where it is, and comes up only where no digits are.
void AUnitStaysInItsPlace() {
    AppState state;
    Weather::Snapshot& w = state.weather.Edit();
    w = {.hasData = true, .windKmph = 24, .humidityPct = 61, .visibilityKm = 10, .uvIndex = 4, .pressureHpa = 1013};
    Settings settings = g_testSettings;
    settings.weather = true, settings.weatherPages = {0, 1, 2, 3, 4, 5, 6};
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
    GoToTab(Tab::Weather);
    const auto frame = [&] {
        g_testNow += 1.0 / 144.0;
        w.lastUpdated = g_testNow;
        g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, open.width, open.height, true, false, g_testNow);
    };
    Weather::View& view = g_testRenderer->weather_;
    const auto length = [&] {
        const std::wstring figure = view.figure_.shown;
        return IslandUI::WidthOf(g_testRenderer->IslandUiFor(settings, 1.0f), figure.substr(0, FigureUI::NumberEnd(figure)), kFigurePx, DWRITE_FONT_WEIGHT_SEMI_BOLD, true);
    };
    for (const auto& [from, to] : {std::pair{6, 5}, {5, 6}, {6, 2}, {4, 2}, {6, 4}}) {
        Weather::mode = from;
        for (int i = 0; i < 90; ++i) frame();
        const float was = view.figure_.number.unit.At();
        Weather::mode = to;
        int moved = 0, over = 0, late = 0;
        frame();
        const float place = view.figure_.number.unit.At();
        for (int i = 1; i < 120; ++i) {
            frame();
            const FigureUI::UnitPlace& unit = view.figure_.number.unit;
            moved += unit.At() != place || (place < was && unit.Before() != was);
            over += unit.Comes() > 0.02f && place < was && length() > place + 2.0f;
            over += unit.Comes() > 0.02f && place > was && length() < 0.8f * place;   // nor before the number is about there
            late += i > 100 && unit.Comes() < 1.0f;
        }
        CHECK(!moved && !over && !late && std::fabs(place - length()) < 0.1f && view.figure_.number.unit.Goes() == 0.0f);
        // Another mode before it has come up: what isn't to be seen yet doesn't flash.
        Weather::mode = from;
        for (int i = 0; i < 6; ++i) frame();
        Weather::mode = to;
        frame();
        CHECK(view.figure_.number.unit.Goes() < 0.2f);
    }
    Weather::mode = 0;
}

// A click in the middle of a region, and the frames after it.
struct PageClicks {
    AppState state;
    Settings settings = g_testSettings;
    HitKind kind;
    std::shared_ptr<const Settings> kept = CurrentSettings();
    std::shared_ptr<AppState> keptState = std::make_shared<AppState>(StateStore::app);

    explicit PageClicks(HitKind of) : kind(of) { g_store.tabs.choosing = false; }
    ~PageClicks() {
        g_publishedSettings = kept;
        StateStore::app = *keptState;
        PublishState();
        g_store.tabs.choosing = false;
        g_store.pointer.hovered = Spot{};
    }
    void Use() {
        g_publishedSettings = std::make_shared<const Settings>(settings);
        StateStore::app.system = state.system;
        PublishState();
    }
    void Frames(int count = 60) {
        const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
        for (int i = 0; i < count; ++i) g_testNow += 0.02, g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, open.width, open.height, true, false, g_testNow);
    }
    const HitRegion* Find(int index) const { return RegionOf(g_store.hits.regions, {kind, index}); }
    bool Click(int index) {
        Use();
        Frames();
        const HitRegion* r = Find(index);
        if (!r) return false;
        const LPARAM at = MAKELPARAM(static_cast<int>((r->l + r->r) * 0.5f), static_cast<int>((r->t + r->b) * 0.5f));
        OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, at);
        OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, at);
        return true;
    }
};

// A click on one of the stats opens it, the arrow goes back, and the name opens all of the pages.
void AStatOpensAndCloses() {
    using namespace System;
    PageClicks on(HitKind::Stat);
    on.state.system.Edit() = {.valid = true, .cpu = 20, .gpu = 40, .mem = 50};
    on.settings.systemTab = true;
    GoToTab(Tab::System);
    CHECK(on.Click(kCells + kMem) && shown == 3);
    CHECK(!on.Click(kCells + kMem));                // nothing to click where it was
    CHECK(on.Click(PageHit::kNext) && shown == 4 && on.Click(PageHit::kPrevious) && on.Click(PageHit::kPrevious) && shown == 2);
    CHECK(on.Click(kBack) && shown == 0);
    CHECK(!on.Click(kBack) && !on.Click(PageHit::kNext) && !on.Click(PageHit::kChoose));   // all of them have no heading
    CHECK(on.Click(kCells + kGpu) && on.Click(PageHit::kChoose) && g_store.tabs.choosing);
    CHECK(!on.Click(kCells) && !on.Click(DetailPage(kBattery) == Page::Overview ? 0 : 6));   // what lies under the grid, and no battery
    CHECK(on.Click(5) && shown == 5 && !g_store.tabs.choosing);
    CHECK(on.Click(PageHit::kNext) && shown == 1);  // round, past all of them
    CHECK(on.Click(PageHit::kChoose) && on.Click(kBack) && shown == 1 && !g_store.tabs.choosing);   // back only closes the grid
    CHECK(on.Click(PageHit::kChoose) && on.Click(0) && shown == 0);
    on.settings.systemPages = {kGpu, kMem};
    CHECK(!on.Click(kCells) && on.Click(kCells + kGpu) && shown == 2 && on.Click(kBack));
    on.settings.systemPages = {kMem};    // it has the tab to itself: nothing to go to, and no way back
    CHECK(!on.Click(PageHit::kChoose) && !on.Click(PageHit::kNext) && !on.Click(kBack) && !on.Click(kCells + kMem));
    shown = 0;
}
// The names are there before the numbers. Until those come the bars breathe, and then it rests.
void TheSystemTabWaitsForItsNumbers() {
    PageClicks on(HitKind::Stat);
    on.settings.systemTab = true;
    GoToTab(Tab::System);
    System::shown = 0;
    on.state.system.Edit() = {.named = true, .cpuName = L"i5-13600K"};
    const auto cpu = [&] { return System::View::Describe(*on.state.system)[System::kCpu]; };
    const auto moves = [&] {
        on.Frames();
        g_animating = Motion::None;
        on.Frames(1);
        return g_animating != Motion::None;
    };
    CHECK(cpu().name == L"i5-13600K" && cpu().value.empty() && moves());
    CHECK(System::View::Describe(*on.state.system)[System::kGpu].name == L"GPU");   // none was found
    g_reduceMotion = true;
    CHECK(!moves());
    g_reduceMotion = false;
    CHECK(moves());
    for (int i = 0; i < 20; ++i) on.Frames();
    CHECK(!moves());   // none ever came
    on.state.system.Edit() = {.named = true, .valid = true, .cpu = 20, .gpu = 40, .mem = 50, .cpuName = L"i5-13600K"};
    on.Frames(8);   // the first ones count up with their bars
    const System::View& view = g_testRenderer->system_;
    const float soon = std::wcstof(view.CountedUp(L"20%", System::kCpu).c_str(), nullptr);
    CHECK(soon > 0.0f && soon < 20.0f);
    CHECK(!moves() && cpu().name == L"i5-13600K" && cpu().value == L"20%" && view.CountedUp(L"20%", System::kCpu) == L"20%");
}
// Pointing along the system's graph tells what it was there, and how long ago.
void TheSystemGraphAnswers() {
    PageClicks on(HitKind::Stat);
    on.state.system.Edit() = {.valid = true, .cpu = 20, .gpu = 40, .mem = 50};
    on.settings.systemTab = true;
    GoToTab(Tab::System);
    System::shown = 1;
    for (int i = 0; i <= 30; ++i) on.state.system.Edit().past.push_back({g_testNow - 30.0 + i + 1.2, {20.0f + static_cast<float>(i), 0, 0, 0, 0, 0}});
    on.Frames();
    CHECK(g_testRenderer->system_.figure_ == L"20%");
    CHECK(!on.Find(PageHit::kPoint) && on.Find(PageHit::kPoint + 20));   // only as far back as it goes
    g_store.pointer.hovered = Spot{HitKind::Stat, PageHit::kPoint + 20};
    on.Frames(1);
    CHECK(std::fabs(g_testRenderer->system_.column_ - std::lerp(22.0f, 358.0f, 20.0f / 24.0f)) < 0.01f);   // the dot comes up there
    on.Frames(1);
    const float there = std::wcstof(g_testRenderer->system_.figure_.c_str(), nullptr);
    CHECK(there > 30.0f && there < 42.0f);
    for (const Spot& spot : {Spot{HitKind::Stat, PageHit::kPoint + 24}, Spot{}}) {   // the last one is now
        g_store.pointer.hovered = spot;
        on.Frames(2);
        CHECK(g_testRenderer->system_.figure_ == L"20%");
    }
    // While the tab was away nothing was read, and there is nothing to tell of that time.
    auto& past = on.state.system.Edit().past;
    std::erase_if(past, [](const System::Past& p) { return p.at > g_testNow - 20.0 && p.at < g_testNow - 5.0; });
    on.Frames(1);
    CHECK(!on.Find(PageHit::kPoint + 20) && on.Find(PageHit::kPoint + 24) && on.Find(PageHit::kPoint + 15));
    System::shown = 0;
}
// Another drive is the busiest: its name fades in over the last. Pointing at an earlier reading names the drive it is of.
void TheBusiestDriveIsNamed() {
    PageClicks on(HitKind::Stat);
    on.settings.systemTab = true;
    on.state.system.Edit() = {.valid = true, .drive = L"C:", .severalDrives = true};
    for (int i = 0; i <= 30; ++i) on.state.system.Edit().past.push_back({.at = g_testNow - 30.0 + i + 1.2, .drive = i < 25 ? L"D:" : L"C:"});
    GoToTab(Tab::System);
    System::shown = System::kDisk + 1;
    on.Frames();
    const System::View& view = g_testRenderer->system_;
    CHECK(view.diskName_ == L"Disk C:" && view.diskNameMix_ == 1.0f);
    on.state.system.Edit().drive = L"D:";
    on.Frames(2);
    CHECK(view.diskName_ == L"Disk D:" && view.diskNameFrom_ == L"Disk C:" && view.diskNameMix_ > 0.0f && view.diskNameMix_ < 1.0f);
    const float way = view.diskNameMix_;
    on.state.system.Edit().drive = L"C:";   // and back, from where it is
    on.Frames(1);
    CHECK(view.diskName_ == L"Disk C:" && view.diskNameMix_ > 1.0f - way - 0.001f);
    on.Frames();
    g_store.pointer.hovered = Spot{HitKind::Stat, PageHit::kPoint + 18};
    on.Frames();
    CHECK(view.diskName_ == L"Disk D:");
    g_store.pointer.hovered = Spot{};
    on.Frames();
    CHECK(view.diskName_ == L"Disk C:");
    // The peak is its own, and not that of the other.
    for (System::Past& p : on.state.system.Edit().past) p.diskRate = p.drive == L"C:" ? 20e6f : 500e6f;
    CHECK(System::View::DiskPeak(*on.state.system) == 20e6f);
    // Unplugged, the other leaves the one that is left without a name, and with its peak.
    on.state.system.Edit().severalDrives = false;
    on.Frames();
    CHECK(view.diskName_ == L"Disk" && System::View::DiskPeak(*on.state.system) == 20e6f);
    System::shown = 0;
}
// Back after a while, the old line is gone from the first frame on. After a short break, it goes on level until the next reading.
void TheSystemGraphBeginsAnew() {
    System::Readings readings;
    const auto graph = [&](double now) { return g_testRenderer->system_.GraphOf(readings, System::kCpu, now); };
    for (int i = 0; i <= 30; ++i) readings.past.push_back({1000.0 + i, {50.0f, 0, 0, 0, 0, 0}});
    CHECK(graph(1031.0).alpha == 1.0f);
    CHECK(graph(1030.0 + System::kPastSec + 1.0).alpha == 0.0f);
    readings.past.push_back({1050.0, {90.0f, 0, 0, 0, 0, 0}});
    const auto line = graph(1054.0).line;
    const auto at = [&](double when) { return line[static_cast<size_t>(std::lround((1.0 - (1054.0 - 2.3 - when) / System::kMinute) * FigureUI::GraphShape::kSteps))]; };
    CHECK(std::fabs(at(1040.0) - at(1020.0)) < 0.01f && at(1050.0) > at(1040.0) + 5.0f);
    // It stays level until the next reading has reached the left end, also once the ones before the break are too old.
    AppState app;
    app.system.Edit() = readings;
    for (int i = 1; i <= 50; ++i) {
        System::Readings next;
        next.valid = true, next.cpu = 90.0f;
        Reducer::Apply(app, System::Sampled{next}, 1050.0 + i);
    }
    const auto later = FigureUI::HeightAt(g_testRenderer->system_.GraphOf(*app.system, System::kCpu, 1100.0), 0.02f);
    CHECK(later > 20.0f);   // at about 1039
}
// The arrows lead to the months beside this one, and the name of another one back.
void TheCalendarShowsOtherMonths() {
    PageClicks on(HitKind::Calendar);
    GoToTab(Tab::Calendar);
    Clock::g_monthsAway = 0;
    CHECK(!on.Click(PageHit::kChoose));   // it is this month already
    CHECK(on.Click(PageHit::kNext) && on.Click(PageHit::kNext) && Clock::g_monthsAway == 2);
    CHECK(on.Click(PageHit::kPrevious) && Clock::g_monthsAway == 1);
    CHECK(on.Click(PageHit::kChoose) && Clock::g_monthsAway == 0);
    CHECK(on.Click(PageHit::kPrevious) && Clock::g_monthsAway == -1);
    Clock::g_monthsAway = 0;
}
// The weather's pages: from the grid, with the arrows, and the days. Pointing at an hour shows its number until it leaves.
void TheWeatherPagesOpen() {
    PageClicks on(HitKind::Weather);
    Weather::Snapshot& w = on.state.weather.Edit();
    w.hasData = true, w.hourCount = 6, w.dayCount = 3, w.temperature = {12.0f}, w.humidityPct = 61, w.lastUpdated = g_testNow, w.city = L"Oslo";
    for (int i = 0; i < 6; ++i) w.hours[i] = {.minutes = Weather::MinutesNow(w.utcOffsetMin) + 60 * (i + 1), .temp = {13.0f + i}, .humidityPct = 70.0 + i};
    w.days.fill({{15.0f}, {7.0f}, 116, 30});
    on.settings.weather = true, on.settings.weatherPages = {0, 1, 4};
    GoToTab(Tab::Weather);
    Weather::mode = 0, Weather::threeDays = false;
    CHECK(on.Click(PageHit::kChoose) && g_store.tabs.choosing);
    CHECK(!on.Click(3) && !on.Click(PageHit::kNext) && !on.Click(PageHit::kPoint));   // hidden, and what lies under it
    CHECK(on.Click(4) && Weather::mode == 4 && !g_store.tabs.choosing);
    CHECK(on.Click(PageHit::kNext) && Weather::mode == 0 && on.Click(PageHit::kPrevious) && Weather::mode == 4);   // round
    const std::wstring& figure = g_testRenderer->weather_.figure_.shown;
    const auto point = [&](int at) {
        g_store.pointer.hovered = at < 0 ? Spot{} : Spot{HitKind::Weather, PageHit::kPoint + at};
        on.Frames();
    };
    point(3);
    CHECK(figure == L"72%" && on.Click(PageHit::kPoint + 3) && Weather::mode == 4);   // a click there does nothing
    point(-1);
    CHECK(figure == L"61%");
    // From one to another on the way, the number goes on from where it is.
    float last = 61.0f, jump = 0.0f;
    for (const int at : {5, 1, 4, -1}) {
        g_store.pointer.hovered = at < 0 ? Spot{} : Spot{HitKind::Weather, PageHit::kPoint + at};
        for (int i = 0; i < 6; ++i) {
            on.Frames(1);
            const float value = std::wcstof(figure.c_str(), nullptr);
            jump = std::max(jump, std::fabs(value - last)), last = value;
        }
    }
    CHECK(jump <= 6.0f);
    // Of the rain, there is all that is coming, and how hard it falls now.
    on.settings.weatherPages = {0, 1, 4};
    Weather::mode = 1, w.precipMm = 4.0;
    for (int i = 0; i < 6; ++i) w.hours[i].precipMm = 0.0;
    ++w.lastUpdated;
    point(-1);
    CHECK(figure == L"0");
    point(0);
    CHECK(figure == L"4");
    w.hourCount = 0, ++w.lastUpdated;   // without a forecast, it is how hard it falls now
    point(-1);
    CHECK(figure == L"4");
    w.hourCount = 6, ++w.lastUpdated;
    point(-1);
    Weather::mode = 0;
    point(-1);
    // The light comes up where the pointer is, and from there it glides.
    const Animated& light = g_testRenderer->weather_.column_;
    g_store.pointer.hovered = Spot{HitKind::Weather, PageHit::kPoint + 4};
    on.Frames(1);
    CHECK(std::fabs(light - Weather::ColumnMiddle(4, 6)) < 0.01f);
    on.Frames();
    g_store.pointer.hovered = Spot{HitKind::Weather, PageHit::kPoint + 2};
    on.Frames(1);
    CHECK(light > Weather::ColumnMiddle(2, 6) + 1.0f);
    on.Frames();
    CHECK(figure == L"15\u00B0");
    point(-1);
    CHECK(figure == L"12\u00B0");
    CHECK(on.Click(PageHit::kThreeDays) && Weather::threeDays && !on.Click(PageHit::kPoint));   // no hours to point at
    CHECK(on.Click(PageHit::kHourly) && !Weather::threeDays);
    on.settings.weatherPages = {0};
    CHECK(!on.Click(PageHit::kChoose) && !on.Click(PageHit::kNext) && on.Click(PageHit::kThreeDays));
    Weather::threeDays = false;
    // No weather: there is only the button that asks again.
    w = {.requestFailed = true};
    CHECK(!on.Click(PageHit::kThreeDays) && on.Click(PageHit::kReload) && Weather::reloading);
    on.Frames();
    CHECK(Weather::reloading);
    ++on.state.weather.Edit().failures, on.Frames(1);   // it began and ended between two frames
    CHECK(!Weather::reloading);
}
// The forecast and the path may be minutes apart: what comes next is never the same one again, and is there when only one of them has it.
void TheSunRisesOnce() {
    constexpr size_t kDay = Weather::SunView::kSteps;
    Weather::View::SunPath path;
    for (size_t i = 0; i < path.size(); ++i) path[i] = (i % kDay >= 25 && i % kDay < 73 ? 10.0 : -10.0) + Weather::View::kHorizon;   // up at about 6:07, down at 18:07
    const auto next = [&](const std::array<Weather::SunTimes, 3>& forecast, int now) {
        const auto event = Weather::View::NextSunEvent(forecast, path, now);
        return event ? std::pair{event->wait, event->rises} : std::pair{0, false};
    };
    for (const int rise : {6 * 60 + 2, 6 * 60 + 13}) {
        std::array<Weather::SunTimes, 3> forecast;
        forecast.fill({rise, 18 * 60 + 20});
        for (int now = 5 * 60; now < 2 * kDayMin; ++now) {
            const int at = now % kDayMin;
            const auto expected = at < rise ? std::pair{rise - at, true} : at < 18 * 60 + 20 ? std::pair{18 * 60 + 20 - at, false} : std::pair{kDayMin + rise - at, true};
            if (next(forecast, now) != expected) { CHECK(next(forecast, now) == expected); return; }
        }
        for (Weather::SunTimes& times : forecast) times.set = -1;
        CHECK(next(forecast, rise + 1).second == false && std::abs(next(forecast, rise + 1).first - (18 * 60 + 7 - rise)) < 3);
    }
    CHECK(next({}, 12 * 60).second == false && next({}, 20 * 60).second == true);
    // It rises for the last time, and from then on it stays up.
    for (size_t i = 0; i < path.size(); ++i) path[i] = i < 25 ? -10.0 : 10.0;
    CHECK(next({}, 60).second == true && !Weather::View::NextSunEvent({}, path, 7 * 60) && !Weather::View::NextSunEvent({}, path, 23 * 60));
    // Right after it, it is up, also when the forecast has it some minutes earlier. The same the other way around.
    for (const bool up : {true, false}) {
        for (size_t i = 0; i < path.size(); ++i) path[i] = (i < 25) == up ? -10.0 : 10.0;
        std::array<Weather::SunTimes, 3> forecast;
        (up ? forecast[0].rise : forecast[0].set) = 6 * 60 + 1;
        for (int now = 6 * 60 + 1; now < kDayMin; ++now) {
            if (Weather::View::NextSunEvent(forecast, path, now) || Weather::View::StaysUp(path, now) != up) { CHECK(!"it stays as it is"); break; }
        }
    }
    // It sets for the last time tomorrow.
    for (size_t i = 0; i < path.size(); ++i) path[i] = i < kDay + 40 ? 10.0 : -10.0;
    CHECK(!Weather::View::NextSunEvent({}, path, 60) && next({}, 20 * 60) == std::pair(14 * 60 - 7, false));
}
// The sun's path is one curve from midnight to midnight, and its page says what comes next. Pointing along it tells how high it is then.
void TheSunHasItsDay() {
    PageClicks on(HitKind::Weather);
    Weather::Snapshot& w = on.state.weather.Edit();
    w.hasData = true, w.temperature = {12.0f}, w.lastUpdated = g_testNow, w.utcOffsetMin = 0, w.lat = 0.0, w.lon = 0.0;   // where the day is always as long
    w.sun.fill({6 * 60 + 7, 18 * 60 + 14});
    on.settings.weather = true, on.settings.weatherPages = {0, 3, Weather::kSunPage};
    on.settings.clockFollowSystem = false, on.settings.use24HourClock = true;
    GoToTab(Tab::Weather);
    Weather::mode = Weather::kSunPage;
    on.Frames();
    Weather::View& view = g_testRenderer->weather_;
    Weather::SunView sun = view.BuildCard(on.state, on.settings, 0.0).sun;
    const auto& line = view.graph_.shape.line;
    CHECK(line.front() == 1.0f && line.back() == 1.0f && std::fabs(std::ranges::max(line) - Weather::HeightOf(1.0f)) < 0.1f);
    const auto isOneCurve = [&] {
        const auto noon = std::ranges::max_element(sun.heights);
        return sun.heights.front() < 0.01f && sun.heights.back() < 0.01f && sun.heights[6] > sun.heights[0] && sun.heights[90] > sun.heights[96] && std::is_sorted(sun.heights.begin(), noon) && std::is_sorted(noon, sun.heights.end(), std::greater());
    };
    CHECK(isOneCurve() && sun.heights[20] < sun.horizon && sun.heights[28] > sun.horizon && sun.heights[48] > 0.99f && sun.heights[76] < sun.horizon);
    // Also where the clock is hours ahead of the sun, and the curve still crosses the horizon as it rises and sets.
    w.utcOffsetMin = 180;
    sun = view.BuildCard(on.state, on.settings, 0.0).sun;
    CHECK(isOneCurve() && sun.heights[32] < sun.horizon && sun.heights[40] > sun.horizon && sun.heights[80] > sun.horizon && sun.heights[88] < sun.horizon);
    w.utcOffsetMin = 0;
    sun = view.BuildCard(on.state, on.settings, 0.0).sun;
    const int now = Weather::MinutesNow(0);
    const bool day = now >= 6 * 60 + 7 && now < 18 * 60 + 14;
    CHECK(sun.now.figure.value == (day ? L"18:14" : L"06:07") && sun.now.note.starts_with(day ? L"Sunset in " : L"Sunrise in ") && sun.now.over == L"12h 7m of daylight");
    g_store.pointer.hovered = Spot{HitKind::Weather, PageHit::kDayPoint + 12};
    on.Frames();
    CHECK(std::fabs(view.column_ - 190.0f) < 0.1f && sun.hours[12].figure.value == L"12:00" && sun.hours[12].note.ends_with(L"high") && sun.hours[0].note.ends_with(L"below"));
    g_store.pointer.hovered = Spot{};
    CHECK(std::ranges::none_of(KeyStops(), [](const HitRegion& r) { return IsGraphPoint(r); }));
    // What the forecast lacks is worked out: all of it, or only the next one. It is noon there, whenever this runs.
    w.utcOffsetMin = 720 - Weather::MinutesNow(0), w.lon = w.utcOffsetMin / 4.0;
    const auto setsInSixHours = [&] {
        const Weather::Figure figure = view.BuildCard(on.state, on.settings, 0.0).sun.now.figure;
        return figure.unit.empty() && std::abs(std::stoi(figure.value) * 60 + std::stoi(figure.value.substr(3)) - 18 * 60) < 30;
    };
    for (Weather::SunTimes& times : w.sun) times.set = -1;
    CHECK(setsInSixHours());
    w.sun.fill({});
    CHECK(setsInSixHours());
    w.utcOffsetMin = 0, w.lon = 0.0;
    // At the pole, it is up or down all day.
    w.lat = 89.0, w.sun.fill({});
    on.Frames();
    sun = view.BuildCard(on.state, on.settings, 0.0).sun;
    const bool up = sun.horizon == 0.0f;
    CHECK(sun.now.figure == (Weather::Figure{.value = up ? L"Up" : L"Down", .unit = L"all day"}) && sun.now.over.empty());
    w.lat = NAN;   // and without a place, there is nothing to tell
    on.Frames();
    sun = view.BuildCard(on.state, on.settings, 0.0).sun;
    CHECK(sun.now.note == Weather::View::kUnknown && !on.Find(PageHit::kDayPoint) && view.graph_.shape.alpha == 0.0f);
    Weather::mode = 0;
}
// Without other pages, the grid doesn't stay open unseen: Esc is for the page again, and it isn't back once there are more.
void TheGridGoesWithItsPages() {
    const auto stays = [](PageClicks& on) {
        g_store.tabs.choosing = true;
        on.Use();
        SettlePageGrid(on.settings);
        return g_store.tabs.choosing.Value();
    };
    {
        PageClicks on(HitKind::Stat);
        on.state.system.Edit() = {.valid = true, .cpu = 20, .gpu = 40, .mem = 50, .battery = 80};
        on.settings.systemTab = true, on.settings.systemPages = {System::kMem, System::kBattery};
        GoToTab(Tab::System);
        System::shown = System::kMem + 1;
        CHECK(stays(on));
        on.state.system.Edit().battery = -1;   // it was the only other one
        CHECK(!stays(on));
        on.settings.systemPages = {System::kCpu, System::kMem};
        CHECK(stays(on));
        on.settings.systemPages = {System::kMem};
        CHECK(!stays(on));
        System::shown = 0;
    }
    PageClicks on(HitKind::Weather);
    on.settings.weather = true, on.settings.weatherPages = {0, 1};
    GoToTab(Tab::Weather);
    Weather::Snapshot& w = StateStore::app.weather.Edit();
    w.hasData = true, w.lastUpdated = NowSeconds();
    CHECK(stays(on));
    on.settings.weatherPages = {1};
    CHECK(!stays(on));
    on.settings.weatherPages = {0, 1};
    StateStore::app.weather.Edit().hasData = false;
    CHECK(!stays(on));
    GoToTab(Tab::Clock);
}
// Esc closes the grid first, and another tab takes it along.
void TheGridCloses() {
    PageClicks on(HitKind::Stat);
    on.state.system.Edit() = {.valid = true, .cpu = 20, .gpu = 40, .mem = 50};
    on.settings.systemTab = true;
    GoToTab(Tab::System);
    System::shown = 2;
    on.Use();
    const bool was = g_store.view.open;
    g_store.view.open = true;
    g_store.tabs.choosing = true;
    CHECK(LeavePage(on.settings) && !g_store.tabs.choosing && System::shown == 2);
    CHECK(LeavePage(on.settings) && System::shown == 0);
    g_store.tabs.choosing = true;
    GoToTab(Tab::Clock);
    CHECK(!g_store.tabs.choosing);
    g_store.view.open = was;
}
