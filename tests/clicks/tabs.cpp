// The open island: its tabs, its pages, and what is on them.
// Back from sleep, Windows says so twice when somebody is there. Once is enough: the second hid the new weather again.
void WakingUpCountsOnce() {
    ApplyEvents();
    OverlayWndProc(g_testWindow, WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC, 0);
    CHECK(!TakePosted().empty());
    OverlayWndProc(g_testWindow, WM_POWERBROADCAST, PBT_APMRESUMESUSPEND, 0);
    CHECK(TakePosted().empty());
}

// The first look at the toggles finds them as they are: nothing slides in as if it had just been turned on.
void TheTogglesAreThereAtOnce() {
    AppState state;
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    GoToTab(Tab::Toggles);
    Devices::View& view = g_testRenderer->toggles_;
    view.read_ = view.brightnessRead_ = false;
    g_testNow += 5.0;
    Draw(state, open, std::nullopt);
    CHECK(view.status_[0].text.empty());   // rather than "Unavailable"
    Devices::State& devices = state.devices.Edit();
    devices.read = devices.brightnessRead = true, devices.wifi.reported = 1, devices.bluetooth.reported = 0, devices.wifiName = L"Home", devices.brightness.reported = 80;
    const auto frame = [&] {
        g_testNow += 1.0 / 60.0;
        g_testRenderer->Render(state, g_testSettings, open, std::nullopt, 0.0f, open.width, open.height, false, false, g_testNow);
    };
    frame();
    CHECK(view.on_[0] == 1.0f && view.status_[0].text == L"Home" && view.status_[0].at < 0.0 && view.status_[1].at < 0.0);
    CHECK(std::fabs(view.brightnessShown_.shown.value - 0.8f) < 0.001f);
    devices.wifi.reported = 0;              // and this is a change
    frame(), frame();
    CHECK(view.on_[0] > 0.5f && view.status_[0].at > 0.0);
    for (int i = 0; i < 60; ++i) frame();
}

// The laptop's panel isn't changed in place of the screen that the island is on, and a slider that can do nothing can't be moved.
void AScreenWithoutBrightnessSaysSo() {
    using namespace Devices::Brightness;
    CHECK(WaysTo(true, false).front() == Way::Panel && WaysTo(false, false) == std::vector{Way::Monitor});
    CHECK(WaysTo(false, true) == (std::vector{Way::Monitor, Way::Panel}));
    // Windows may not answer, or know only one of two: that is no reason to dim the laptop instead.
    CHECK(IsOnlyScreen(1, 1) && !IsOnlyScreen(0, 1) && !IsOnlyScreen(0, 0) && !IsOnlyScreen(1, 2) && !IsOnlyScreen(2, 1));
    for (const Steps steps : {Steps{0, 100}, Steps{0, 255}, Steps{20, 1000}}) {
        for (int i = 0; i <= 100; ++i) CHECK(steps.Percent(steps.Raw(i)) == i);   // else the slider moves by itself after a drag
        CHECK(steps.Raw(0) == steps.low && steps.Raw(100) == steps.high);
    }
    AppState state;
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    GoToTab(Tab::Toggles);
    state.devices.Edit().brightnessRead = true;
    const auto slider = [] { return RegionOf(g_store.hits.regions, {HitKind::Toggle, Devices::ToggleHit::kBrightness}) != nullptr; };
    Draw(state, open, std::nullopt);
    CHECK(slider());
    state.devices.Edit().brightnessHere = false;
    Draw(state, open, std::nullopt);
    const Devices::View& view = g_testRenderer->toggles_;
    CHECK(!slider() && view.status_[Devices::ToggleHit::kBrightness].text == L"Unavailable" && view.brightnessHere_ > 0.05f);   // it fades
    for (int i = 0; i < 12; ++i) Draw(state, open, std::nullopt);
    CHECK(view.brightnessHere_ < 0.05f);
}

// The open pill springs past its size on the way. What is on a tab must not move or stretch with that.
void ATabStaysPutWhileTheIslandOpens() {
    AppState state;
    state.media.Edit().available = state.weather.Edit().hasData = true;
    state.media.Edit().title = L"Song";
    state.weather.Edit().lastUpdated = 1e9;
    Settings settings = g_testSettings;
    settings.weather = true;
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Weather);
    for (IslandKind kind : {IslandKind::Media, IslandKind::Idle}) {
        const PillContext c{*g_testRenderer, state, settings, g_testNow};
        const Activity open = ActivityForKind(kind, c, false, true);
        const auto draw = [&](const Activity& main) {
            g_testNow += 0.02;
            g_testRenderer->Render(state, settings, main, std::nullopt, 0.0f, main.width, main.height, false, false, g_testNow);
        };
        draw(ActivityForKind(IslandKind::Idle, c));   // closed first
        draw(open);
        g_testNow += 1.0;   // past the fade from the clock to the player
        std::optional<D2D1_POINT_2F> first;
        for (float width : {300.0f, 350.0f, 378.0f, 382.0f, 390.0f, 380.0f}) {
            g_testNow += 0.02;
            g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, width, 180.0f, false, false, g_testNow);
            const float middle = (g_pillClientRect.left + g_pillClientRect.right) * 0.5f;
            bool found = false;
            for (const HitRegion& r : std::vector<HitRegion>(g_store.hits.regions)) {
                if (r.kind != HitKind::Weather || r.index != PageHit::kNext) continue;
                const D2D1_POINT_2F at{r.l - middle, r.t - g_pillClientRect.top};
                if (!first) first = at;
                CHECK(std::fabs(at.x - first->x) < 0.1f && std::fabs(at.y - first->y) < 0.1f);
                found = true;
            }
            CHECK(found);
        }
    }
}

// The page dots go after a few seconds without the pointer or the wheel, and come back with them.
void ThePageDotsRest() {
    AppState state;
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    Renderer& r = *g_testRenderer;
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    GoToTab(Tab::Clock);
    Draw(state, ActivityForKind(IslandKind::Idle, {r, state, g_testSettings, g_testNow}), std::nullopt);   // closed
    g_testNow += 1.0;
    Draw(state, open, std::nullopt);
    CHECK(r.tabs_.dotsShown_ > 0.99f && g_drawAgainAt > g_testNow);
    g_testNow += 4.0;   // no frames meanwhile
    CHECK(g_drawAgainAt <= g_testNow);
    for (int i = 0; i < 20; ++i) Draw(state, open, std::nullopt);
    CHECK(r.tabs_.dotsShown_ < 0.01f && g_drawAgainAt > g_testNow);
    const uint64_t changes = g_changes;
    r.tabs_.WakeDots(g_testNow);
    CHECK(g_changes != changes);
    for (int i = 0; i < 10; ++i) Draw(state, open, std::nullopt);
    CHECK(r.tabs_.dotsShown_ > 0.99f);
}
// Muting dims the volume slider bit by bit, and once dimmed it rests.
void MutingFadesTheVolume() {
    AppState state;
    state.media.Edit().available = true;
    state.media.Edit().title = L"Song";
    state.audio.Edit().level.reported = 0.6f;
    GoToTab(Tab::Media);
    const Activity open = ActivityForKind(IslandKind::Media, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    const auto& fade = g_testRenderer->media_.volumeMuted_;
    for (int i = 0; i < 60; ++i) Draw(state, open, std::nullopt);
    CHECK(fade.value == 0.0f);
    state.audio.Edit().muted.reported = true;
    Draw(state, open, std::nullopt);
    CHECK(fade.value > 0.0f && fade.value < 0.9f);
    for (int i = 0; i < 60; ++i) Draw(state, open, std::nullopt);
    CHECK(fade.value == 1.0f);
}
// A click that leads to a tab further away goes straight there; the wheel still passes the ones in between.
void AJumpSkipsTheTabsBetween() {
    const std::vector<Tab> tabs{Tab::Clock, Tab::Calendar, Tab::Weather, Tab::Toggles, Tab::Control};
    std::set<Tab> drawn;
    TabStrip strip(*g_testRenderer);
    const auto frames = [&](int to, int count) {
        for (int i = 0; i < count; ++i) {
            g_testNow += 0.016;
            BeginFrame(g_testNow);
            strip.Draw(to, tabs, D2D1::RectF(0, 0, 380, 184), [&](Tab tab) { drawn.insert(tab); });
        }
    };
    g_testRenderer->target_->BeginDraw();
    frames(1, 5);
    drawn.clear();
    frames(4, 100);
    CHECK((drawn == std::set<Tab>{Tab::Calendar, Tab::Control}));
    drawn.clear();
    frames(1, 100);
    CHECK((drawn == std::set<Tab>{Tab::Calendar, Tab::Control}));
    drawn.clear();
    frames(2, 3);
    frames(3, 3);
    frames(4, 100);
    CHECK(drawn.contains(Tab::Weather) && drawn.contains(Tab::Toggles));
    // Turned round on the way: it goes on from there.
    frames(1, 5);
    drawn.clear();
    frames(2, 100);
    CHECK(drawn.contains(Tab::Weather));
    drawn.clear();
    frames(2, 1);
    CHECK(drawn == std::set<Tab>{Tab::Weather});
    g_testRenderer->target_->EndDraw();
}
// The tabs change while the island is open: a player that closes, a tab that is switched off. The page in view stays, or
// leaves like any other.
void ATabComesAndGoesSmoothly() {
    std::vector<Tab> tabs{Tab::Clock, Tab::Media, Tab::Weather, Tab::Control};
    std::set<Tab> drawn;
    TabStrip strip(*g_testRenderer);
    const auto frames = [&](Tab to, int count) {
        for (int i = 0; i < count; ++i) {
            g_testNow += 0.016;
            BeginFrame(g_testNow);
            strip.Draw(FindTab(tabs, to), tabs, D2D1::RectF(0, 0, 380, 184), [&](Tab tab) { drawn.insert(tab); });
        }
    };
    g_testRenderer->target_->BeginDraw();
    frames(Tab::Weather, 5);
    drawn.clear();
    std::erase(tabs, Tab::Media);   // not the one in view: nothing moves
    frames(Tab::Weather, 2);
    CHECK(drawn == std::set<Tab>{Tab::Weather} && !g_testRenderer->tabAnimating_);
    std::erase(tabs, Tab::Weather);   // this one is
    frames(Tab::Clock, 2);
    CHECK((drawn == std::set<Tab>{Tab::Weather, Tab::Clock}) && strip.Leaving(Tab::Weather));
    frames(Tab::Clock, 100);
    CHECK(!strip.Leaving(Tab::Weather));
    drawn.clear();
    tabs.insert(tabs.begin(), Tab::Media);
    frames(Tab::Clock, 2);
    CHECK(drawn == std::set<Tab>{Tab::Clock} && !g_testRenderer->tabAnimating_);
    std::erase(tabs, Tab::Control);   // and one below it
    frames(Tab::Clock, 1);
    CHECK(drawn == std::set<Tab>{Tab::Clock});
    g_testRenderer->target_->EndDraw();
}
// A page that is turned back halfway, or on to another one, goes on from where it is. Nothing jumps in place or in how
// solid it is.
void ATurnedPageGoesOnFromWhereItIs() {
    const auto where = [](int page) { return PageTurn::Place{page == 0 ? 0 : 1, page == 2}; };   // 2 is a sheet
    for (const auto& [first, second] : {std::pair{1, 0}, {2, 0}, {1, 2}}) {
        for (const int until : {3, 8, 14, 25}) {
            PageTurn turn;
            struct Seen { float alpha, x, y; };
            std::map<int, Seen> before;
            float jump = 0.0f, slide = 0.0f;
            bool turning = false;
            std::vector<int> order;   // from the back to the front
            const auto frame = [&](int page) {
                g_testNow += 1.0 / 60.0;
                order.clear();
                BeginFrame(g_testNow);
                g_testRenderer->target_->BeginDraw();
                turning = turn.Turning(*g_testRenderer, page, where, [&](int drawn, bool) { order.push_back(drawn); });
                g_testRenderer->target_->EndDraw();
                std::map<int, Seen> now{{turn.shown.page, {turn.shown.alpha, turn.shown.dx, turn.shown.dy}}};
                for (const auto& one : turn.leaving) now[one.page] = {one.alpha, one.dx, one.dy};
                for (int i = 0; i < 3; ++i) {
                    const bool was = before.contains(i), is = now.contains(i);
                    if (was || is) jump = std::max(jump, std::fabs((is ? now[i].alpha : 0.0f) - (was ? before[i].alpha : 0.0f)));
                    if (was && is) slide = std::max({slide, std::fabs(now[i].x - before[i].x), std::fabs(now[i].y - before[i].y)});
                }
                before = now;
            };
            for (int i = 0; i < 5; ++i) frame(0);
            jump = 0.0f;
            CHECK(!turning);
            for (int i = 0; i < until; ++i) frame(first);
            CHECK(turning);
            const std::vector<int> layers = order;
            frame(second);
            if (second == 0) CHECK(order == layers);   // turned back, neither page comes in front of the other
            for (int i = 0; i < 60; ++i) frame(second);
            CHECK(!turning && turn.shown.page == second && turn.shown.alpha == 1.0f && turn.shown.dx == 0.0f && turn.shown.dy == 0.0f);
            CHECK(jump < 0.35f && slide < 8.0f);
        }
    }
}
// Text that comes to rest never hops: where it is drawn moves with it, and ends on a whole pixel. Several lines on the same
// spring, at places that are no whole pixels.
void TextComesToRestWithoutAHop() {
    for (const float hz : {60.0f, 165.0f}) {
        TextCache::Resting resting;
        const float dt = 1.0f / hz;
        for (const float rest : {40.2f, 71.45f, 71.55f, 100.9f, 120.0f}) {
            SpringFloat spring = 26.0f;
            const int line = 0;
            float before = 0.0f, hop = 0.0f, last = 0.0f, y = 0.0f, drawn = 0.0f;
            int more = 0;
            for (int i = 0; i < static_cast<int>(hz * 1.5f); ++i) {
                spring.Step(0.0f, dt, 0.36f, 0.72f);
                resting.BeginFrame(dt);
                y = rest + spring;
                drawn = y + resting.Aside(&line, y);
                if (i) hop = std::max(hop, std::fabs((drawn - before) - (y - last)));   // over how far it really moved
                before = drawn, last = y;
                more += resting.Settling();
            }
            CHECK(hop < 0.2f);
            CHECK(std::fabs(drawn - std::round(rest)) < 0.001f && !resting.Settling());  // sharp in the end, and then no more pictures are drawn for it
            CHECK(more < static_cast<int>(hz * 1.4f));
        }
        // What appears while nothing moves is sharp at once, also when it is there twice.
        resting.BeginFrame(dt), resting.BeginFrame(dt);
        const int other = 0;
        CHECK(std::fabs(10.3f + resting.Aside(&other, 10.3f) - 10.0f) < 0.001f && std::fabs(20.7f + resting.Aside(&other, 20.7f) - 21.0f) < 0.001f && !resting.Settling());
        // A list that is pulled along is not held back.
        for (int i = 1; i < 20; ++i) resting.BeginFrame(dt), resting.Aside(&other, 10.3f + 4.0f * static_cast<float>(i));
        CHECK(std::fabs(resting.Aside(&other, 200.0f)) <= 0.5f);
    }
}
// The same size of letters, however its scale was worked out.
void LettersKeepTheirHeight() {
    for (const float scale : {1.0f, 1.25f, 1.5f, 1.75f, 2.0f}) {
        for (const float place : {0.0f, 133.7f, 811.31f, 1290.049f}) {
            const float worked = ((place + 380.0f * scale) - place) / 380.0f;
            CHECK(TextCache::CleanScale(worked) == scale);
        }
    }
}
// Picture by picture: the light closes in on its button as it comes, and only ever gets smaller as it goes, also when it is
// called back half way or the island has been still for long. With less motion, it keeps its size.
void TheLightComesAndGoes() {
    AppState state;
    Settings settings = g_testSettings;
    settings.quickToggles = settings.systemTab = settings.controlCenter = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
    g_store.view.open = true;
    g_onIsland.kinds = {IslandKind::Idle};
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    IslandKeys::active = g_store.keys.browsing = true;
    const Spot timer{HitKind::Tool, Tools::ToolHit::kTimer};
    const auto shown = [] { return static_cast<float>(g_testRenderer->lightShown_); };
    const auto out = [] { return static_cast<float>(g_testRenderer->lightOut_); };
    const auto frame = [&](double sec = 1.0 / 60.0) {
        g_testNow += sec;
        g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, open.width, open.height, false, false, g_testNow);
    };
    const auto rest = [&] { for (int i = 0; i < 90; ++i) frame(); };
    for (const bool less : {false, true}) {
        g_reduceMotion = less;
        for (const double still : {0.0, 5.0}) {
            g_store.keys.on = Spot{};
            rest();
            g_testNow += still;
            g_store.keys.on = timer;
            bool closesIn = false;
            float before = 3.0f;
            for (int i = 0; i < 90; ++i) {
                frame();
                if (shown() > 0.05f && shown() < 0.95f) {
                    closesIn |= out() > 0.2f;
                    CHECK(less ? out() == 0.0f : out() >= -0.01f && out() <= before + 0.01f);
                }
                before = out();
            }
            CHECK(closesIn == !less && shown() > 0.99f && std::fabs(out()) < 0.05f);
            g_testNow += still;
            g_store.keys.on = Spot{};
            before = out();
            for (int i = 0; i < 90; ++i) {
                frame();
                if (shown() <= 0.01f) break;
                CHECK(less ? out() == 0.0f : out() <= before + 0.01f && out() > before - 1.2f);
                before = out();
            }
            CHECK(shown() <= 0.01f);
        }
    }
    g_reduceMotion = false;
    // Called back half way, and sent off again.
    g_store.keys.on = timer;
    rest();
    for (int turn = 0; turn < 6; ++turn) {
        g_store.keys.on = turn % 2 ? timer : Spot{};
        for (int i = 0; i < 5; ++i) {
            const float before = out();
            frame();
            CHECK(std::fabs(out() - before) < 1.2f && std::fabs(out()) <= 3.01f);
        }
    }
    // On a page inside a tab, the tabs don't turn, so it stays there too.
    Tools::g_ui.page = Tools::ToolPage::kStopwatch;
    g_store.keys.on = Spot{HitKind::Tool, Tools::ToolHit::kSwStart};
    rest();
    for (const WPARAM key : {VK_NEXT, VK_PRIOR}) OverlayWndProc(g_testWindow, WM_KEYDOWN, key, 0);
    CHECK((g_store.keys.on == Spot{HitKind::Tool, Tools::ToolHit::kSwStart}) && CurrentTab(settings) == Tab::Control);
    // At the first tab as at the last.
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    GoToTab(TabList(settings).front());
    g_store.keys.on = timer;
    OverlayWndProc(g_testWindow, WM_KEYDOWN, VK_PRIOR, 0);
    CHECK(g_store.keys.on == timer);
    IslandKeys::active = g_store.keys.browsing = g_store.view.open = false;
    g_store.keys.on = Spot{};
    rest();
    g_publishedSettings = std::make_shared<Settings>(g_testSettings);
}
// A page that gives way to another takes the light along, and it is gone when the page is. Going from tab to tab, and in and out of a page
// inside one.
void TheLightGoesWithItsPage() {
    AppState state;
    Settings settings = g_testSettings;
    settings.quickToggles = settings.systemTab = settings.controlCenter = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
    g_store.view.open = true;
    g_onIsland.kinds = {IslandKind::Idle};
    IslandKeys::active = g_store.keys.browsing = true;
    const Spot timer{HitKind::Tool, Tools::ToolHit::kTimer};
    const auto top = [] { return static_cast<float>(g_testRenderer->light_[1]); };
    const auto shown = [] { return static_cast<float>(g_testRenderer->lightShown_); };
    const auto frame = [&] {
        g_testNow += 1.0 / 60.0;
        g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, open.width, open.height, false, false, g_testNow);
    };
    const auto rest = [&] { for (int i = 0; i < 90; ++i) frame(); };
    const auto startOnTimer = [&] {
        GoToTab(Tab::Control);
        Tools::g_ui.page = Tools::ToolPage::kGrid;
        g_store.keys.on = timer;
        rest();
        CHECK(shown() > 0.99f);
    };
    for (const int way : {1, -1}) {
        startOnTimer();
        const float from = top();
        StepIdleTab(way);
        CHECK(CurrentTab(settings) != Tab::Control);
        bool moved = false;
        for (int i = 0; i < 90; ++i) {
            frame();
            const HitRegion* button = RegionOf(g_store.hits.regions, timer);   // on the page that leaves
            if (!button) continue;
            CHECK(std::fabs(top() - button->outline.top) < 0.5f);
            moved |= static_cast<float>(way) * (from - top()) > 3.0f && shown() > 0.05f;
        }
        CHECK(moved && shown() <= 0.01f);
    }
    // The stopwatch's page sinks again as it is left.
    Tools::g_ui.page = Tools::ToolPage::kStopwatch;
    GoToTab(Tab::Control);
    g_store.keys.on = Spot{HitKind::Tool, Tools::ToolHit::kSwStart};
    rest();
    const float from = top();
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    for (int i = 0; i < 5; ++i) frame();
    CHECK(shown() > 0.05f && top() - from > 3.0f);
    // A page that turns fades the light once: by the page's fade, not by the button's too.
    Tools::g_ui.page = Tools::ToolPage::kStopwatch;
    GoToTab(Tab::Control);
    g_store.keys.on = Spot{HitKind::Tool, Tools::ToolHit::kBack};
    rest();
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    g_store.keys.on = timer;
    int halfThere = 0;
    for (int i = 0; i < 40; ++i) {
        frame();
        const float page = g_testRenderer->lightPage_.alpha;
        if (page < 0.1f || page > 0.9f || !RegionOf(g_store.hits.regions, timer)) continue;
        ++halfThere;
        CHECK(g_testRenderer->lightAlpha_ > 0.99f);
    }
    CHECK(halfThere > 2);
    // On a page that arrives, the light is on its button all the way.
    startOnTimer();
    StepIdleTab(1);
    rest();
    StepIdleTab(-1);
    frame();
    g_store.keys.on = timer;
    for (int i = 0; i < 60; ++i) {
        frame();
        if (const HitRegion* button = RegionOf(g_store.hits.regions, timer)) CHECK(std::fabs(top() - button->outline.top) < 0.5f);
    }
    CHECK(shown() > 0.99f);
    IslandKeys::active = g_store.keys.browsing = g_store.view.open = false;
    g_store.keys.on = Spot{};
    rest();
    g_publishedSettings = std::make_shared<Settings>(g_testSettings);
}
