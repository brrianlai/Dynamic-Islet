// The island's window: drawing nothing at rest, hiding, its size, and news from Windows.
// Nothing on screen may keep the island drawing once it has settled, and a change after a long rest still moves.
void AStillIslandStopsDrawing() {
    AppState state;
    state.tools = StateStore::app.tools;   // as Draw() has them
    state.media.Edit().available = true;
    state.media.Edit().title = L"Song";
    state.media.Edit().artist = L"Someone";
    state.media.Edit().sourceAppUserModelId = L"player";
    state.media.Edit().endTicks = 2000000000;
    state.system.Edit() = {.named = true, .valid = true};
    const PillContext c{*g_testRenderer, state, g_testSettings, g_testNow};
    const Activity open = ActivityForKind(IslandKind::Media, c, false, true);
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    auto settles = [&] {
        for (int i = 0; i < 200; ++i) {
            g_animating = Motion::None;
            Draw(state, open, std::nullopt);
            g_animating = Motion::None;
            g_testNow += 0.02;
            g_testRenderer->Render(state, g_testSettings, open, std::nullopt, 0.0f, open.width, open.height, false, false, g_testNow);
            if (g_animating == Motion::None) return true;
        }
        return false;
    };
    for (Tab tab : {Tab::Media, Tab::Control, Tab::Toggles, Tab::System}) {
        GoToTab(tab);
        CHECK(settles());
    }
    GoToTab(Tab::Toggles);
    CHECK(settles());
    g_testNow += 60.0;   // nobody touched it for a minute
    g_store.pointer.hovered = Spot{HitKind::Toggle, 0};
    g_animating = Motion::None;
    g_testRenderer->Render(state, g_testSettings, open, std::nullopt, 0.0f, open.width, open.height, false, false, g_testNow);
    CHECK(g_animating == Motion::Full);
    g_store.pointer.hovered = Spot{};
}
// The whole island goes away and comes back, as over a full-screen app. What is on it goes with it.
struct GoingAway {
    Settings settings = g_testSettings;
    AppState state;
    IslandSprings springs;
    explicit GoingAway(bool media) {
        settings.weather = false;
        settings.media = media;
        settings.batteryInPill = PillBattery::On;
        state.alerts.Edit().battery = {.percent = 60};
        if (!media) return;
        Media::State& song = state.media.Edit();
        song.available = song.playing.reported = true;
        song.title = L"Song";
    }
    void Frame(IslandKind kind, bool hidden, bool open = false) {
        g_testNow += 1.0 / 60.0;
        Activity main = ActivityForKind(kind, {*g_testRenderer, state, settings, g_testNow}, false, open);
        if (hidden) main.width = main.height = 0.0f;
        springs.Aim({main.width, main.height}, std::nullopt, 1.0f);
        springs.Step(1.0f / 60.0f);
        g_testRenderer->Render(state, settings, main, std::nullopt, 0.0f, springs.Size().width, springs.Size().height, false, false, g_testNow);
    }
    void Rest(IslandKind kind, bool open = false) {
        for (int i = 0; i < 120; ++i) Frame(kind, false, open);
    }
    float Height() const { return springs.Size().height; }
    const Renderer::PillLook& Look() const { return g_testRenderer->mainLook_; }
};
// As the island closes, the keyboard light stays on its button for as long as that is drawn, and is never seen outside
// the island. On the tools page the button stays put; on the player it moves in with the island's edges.
void TheLightGoesWithItsButtonAsTheIslandCloses() {
    for (const bool player : {false, true}) {
        GoingAway island(player);
        island.settings.controlCenter = true;
        if (player) {
            Media::State& song = island.state.media.Edit();
            song.sourceAppUserModelId = L"player";
            song.endTicks = 2000000000;
            song.seekSupported = true;
        }
        const IslandKind kind = player ? IslandKind::Media : IslandKind::Idle;
        const Spot spot = player ? Spot{HitKind::Scrubber, 0} : Spot{HitKind::Tool, Tools::ToolHit::kTimer};
        g_publishedSettings = std::make_shared<Settings>(island.settings);
        g_onIsland.kinds = {kind};
        g_store.tabs.mediaViewActive = player;
        Tools::g_ui.page = Tools::ToolPage::kGrid;
        // As it closes, without the keyboard and then with it: what is off the island must look the same.
        std::vector<std::vector<std::pair<BYTE, BYTE>>> bare;   // each frame's pixels: brightness and alpha
        int off = 0, seen = 0;
        float apart = 0.0f, travelled = 0.0f;   // the light from its button, and the button from where it was
        for (const bool lit : {false, true}) {
            g_store.view.open = true;
            GoToTab(player ? Tab::Media : Tab::Control);
            IslandKeys::active = g_store.keys.browsing = lit;
            g_store.keys.on = lit ? spot : Spot{};
            island.Rest(kind, true);
            CHECK((static_cast<float>(g_testRenderer->lightShown_) > 0.99f) == lit);
            IslandKeys::active = g_store.keys.browsing = g_store.view.open = false;   // as when the pointer leaves
            float from = 0.0f;
            for (size_t i = 0; i < 60; ++i) {
                island.Frame(kind, false);
                const HitRegion* button = RegionOf(g_store.hits.regions, spot);
                if (!button) button = RegionOf(g_testRenderer->fadingHits_, spot);
                if (lit && button && static_cast<float>(g_testRenderer->lightShown_) > 0.05f) {
                    const auto& light = g_testRenderer->light_;
                    const float x = 0.5f * (button->outline.left + button->outline.right), y = 0.5f * (button->outline.top + button->outline.bottom);
                    apart = std::max({apart, std::fabs(0.5f * (light[0].value + light[2].value) - x), std::fabs(0.5f * (light[1].value + light[3].value) - y),
                                      std::fabs((light[2].value - light[0].value) - (button->outline.right - button->outline.left))});
                    if (!seen++) from = button->outline.left;
                    travelled = std::max(travelled, std::fabs(button->outline.left - from));
                }
                size_t at = 0;
                if (!lit) bare.emplace_back();
                SeePixels(0, [&](BYTE bright, BYTE alpha) {
                    if (!lit) bare[i].push_back({bright, alpha});
                    else if (at < bare[i].size() && bare[i][at].second < 100) off += bright > bare[i][at].first + 16;   // less is the blur of its edge
                    ++at;
                }, ~0u);
            }
            g_store.keys.on = Spot{};
            island.Rest(kind);
        }
        if (off) std::printf("    the light shows on %d pixels off the island\n", off);
        if (apart >= 0.5f || seen <= 3) std::printf("    the light is %.1f px from its button, seen in %d frames, which moved %.1f\n", apart, seen, travelled);
        CHECK(off == 0);
        CHECK(seen > 3 && apart < 0.5f && (!player || travelled > 2.0f));
    }
    g_store.tabs.mediaViewActive = false;
    g_publishedSettings = std::make_shared<Settings>(g_testSettings);
}
void WhatIsOnItGoesWithTheIsland() {
    for (const IslandKind kind : {IslandKind::Idle, IslandKind::Media}) {
        GoingAway island(kind == IslandKind::Media);
        island.Rest(kind);
        const float tall = island.Height();
        const int rest = Lit();
        const float light = Light();
        CHECK(rest > 30 && island.Look().vanish.Whole());
        bool faded = false;
        float before = light;
        for (int i = 0; i < 60; ++i) {
            island.Frame(kind, true);
            const float now = Light();
            CHECK(now <= before + 0.02f * light);   // it only gets less
            before = now;
            if (island.Height() > 4.0f && island.Height() < 0.5f * tall) { faded = true; CHECK(Lit() == 0); }
        }
        CHECK(faded && island.springs.Gone());
        bool coming = false;
        for (int i = 0; i < 120; ++i) {
            island.Frame(kind, false);
            if (island.Height() > 4.0f && island.Height() < 0.5f * tall) { coming = true; CHECK(Lit() == 0); }
        }
        CHECK(coming && island.Look().vanish.Whole() && std::abs(Lit() - rest) <= 2);
        // Called back halfway, it goes on from there.
        while (island.Height() > 0.75f * tall) island.Frame(kind, true);
        const float left = island.Look().vanish.Alpha();
        CHECK(left > 0.0f && left < 1.0f);
        for (int i = 0; i < 120; ++i) {
            const float was = island.Look().vanish.Alpha();
            island.Frame(kind, false);
            CHECK(island.Look().vanish.Alpha() >= was && island.Look().vanish.Alpha() < was + 0.35f);
        }
        CHECK(island.Look().vanish.Whole() && std::abs(Lit() - rest) <= 2);
    }
}
// What is on its way out fades on from where it was. When the alert goes as well, nothing comes up behind it.
void AnAlertMeetsAnIslandThatHides() {
    for (const IslandKind alert : {IslandKind::LockKey, IslandKind::Battery}) {   // the second one would take the battery over
        GoingAway island(false);
        island.Rest(IslandKind::Idle);
        const float tall = island.Height();
        while (island.Height() > 0.75f * tall) island.Frame(IslandKind::Idle, true);
        const float left = island.Look().vanish.Alpha();
        island.state.alerts.Edit().lockKey = {true, true, g_testNow, 1e9};
        island.state.alerts.Edit().batteryAlert = {true, Alerts::BatteryAlertKind::Charging, L"Charging", L"60%", 60, g_testNow, 1e9};
        const int before = Lit();
        island.Frame(alert, false);
        CHECK(island.Look().prevAlpha == left && left < 1.0f && island.Look().prevHeld && !island.Look().handover);
        CHECK(Lit() <= before + 2 && island.Look().vanish.Whole());
        island.Rest(alert);
        CHECK(Lit() > 40);
        island.state.alerts.Edit().lockKey = {}, island.state.alerts.Edit().status = {};
        for (int i = 0; i < 60; ++i) {
            const int was = Lit();
            island.Frame(IslandKind::Idle, true);
            CHECK(Lit() <= was + 2);
        }
        CHECK(island.springs.Gone());
    }
}
// The closed island's clock doesn't come up on the way, and the tabs can't be clicked.
void AnOpenIslandHides() {
    GoToTab(Tab::Clock);
    GoingAway island(false);
    island.Rest(IslandKind::Idle, true);
    CHECK(island.Height() > 150.0f);
    bool small = false;
    for (int i = 0; i < 60; ++i) {
        island.Frame(IslandKind::Idle, true);
        CHECK(g_testRenderer->frameHits_.empty());
        if (island.Height() > 4.0f && island.Height() < 80.0f) { small = true; CHECK(Lit() == 0); }
    }
    CHECK(small && island.springs.Gone());
}

// To another size, the island and what is on it grow and shrink together, in a window that is large enough all the way.
void TheSizeChangesAsAWhole() {
    AppState state;
    Settings settings = g_testSettings;
    IslandSprings springs;
    float most = 0.0f, last = 0.0f;
    int resized = 0, width = 0;
    bool whole = false;
    const auto step = [&] {
        g_testNow += 1.0 / 60.0;
        const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
        springs.Aim({open.width, open.height}, std::nullopt, SizeScale(settings));
        const bool moves = springs.Step(1.0f / 60.0f);
        const auto [now, room] = springs.Scale();
        g_testRenderer->scaling_ = springs.Scale();
        g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, springs.Size().width, springs.Size().height, false, false, g_testNow);
        CHECK(!whole || std::fabs(springs.Size().width / now - kIslandWidth) < 0.5f);
        CHECK(room >= std::min(now, SizeScale(settings)));
        most = std::max(most, std::fabs(now - std::exchange(last, now)));
        resized += std::exchange(width, g_testRenderer->bitmapWidth_) != g_testRenderer->bitmapWidth_;
        CHECK(static_cast<float>(g_testRenderer->bitmapWidth_) >= springs.Size().width);
        return moves;
    };
    settings.baseSizeScale = 1.0f;
    GoToTab(Tab::Clock);
    step();
    CHECK(springs.Scale().now == SizeScale(settings));   // it has nothing to grow from
    while (step()) {}
    whole = true;
    for (const float size : {2.0f, 0.75f, 1.0f}) {
        settings.baseSizeScale = size;
        most = 0.0f, resized = 0;
        int frames = 0;
        while (step() && frames < 300) ++frames;
        step();
        CHECK(frames > 5 && frames < 200 && most > 0.0f && most < 0.25f);
        CHECK(resized == 1 && springs.Scale().now == SizeScale(settings) && springs.Scale().most == SizeScale(settings));
    }
    g_reduceMotion = true;
    settings.baseSizeScale = 1.5f;
    step();
    CHECK(springs.Scale().now == SizeScale(settings));
    g_reduceMotion = false;
    g_testRenderer->scaling_.reset();
}

// Windows says when to look again: the front window moved or grew, the monitors changed.
void WindowsTellsWhenToLookAgain() {
    HWND front = CreateWindowExW(0, L"IslandTest", L"", WS_POPUP | WS_VISIBLE, 0, 0, 200, 100, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    const auto told = [](Look what) {
        for (int i = 0; i < 20; ++i) {
            for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&m);
            if (g_lookAgain & what) return true;
            Sleep(10);
        }
        return false;
    };
    WatchFrontWindow(front);
    told(kFrontWindow);
    g_lookAgain = 0;
    SetWindowPos(front, nullptr, 0, 0, 800, 600, SWP_NOZORDER | SWP_NOACTIVATE);
    CHECK(told(kFrontWindow));
    // It also wakes a thread that sleeps, as the island does behind a full-screen app.
    g_lookAgain = 0;
    static HWND s_front;
    s_front = front;
    std::thread later([] { Sleep(200); SetWindowPos(s_front, nullptr, 0, 0, 400, 300, SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS); });
    const ULONGLONG asleep = GetTickCount64();
    while (!(g_lookAgain & kFrontWindow) && GetTickCount64() - asleep < 4000) {
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 5000, QS_ALLINPUT);
        for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&m);
    }
    later.join();
    CHECK(GetTickCount64() - asleep < 1000);
    g_lookAgain = 0;
    SetWindowPos(g_testWindow, nullptr, 10, 10, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);   // another window
    CHECK(!told(kFrontWindow));
    WatchFrontWindow(nullptr);
    SetWindowPos(front, nullptr, 0, 0, 300, 300, SWP_NOZORDER | SWP_NOACTIVATE);
    CHECK(!told(kFrontWindow));
    DestroyWindow(front);
    for (UINT message : {WM_DISPLAYCHANGE, WM_SETTINGCHANGE}) {
        g_lookAgain = 0;
        OverlayWndProc(g_testWindow, message, 0, 0);
        CHECK(g_lookAgain & kMonitors);
    }
    const uint64_t changes = g_changes;
    OverlayWndProc(g_testWindow, WM_TIMECHANGE, 0, 0);
    CHECK(g_changes != changes);
}

// A frame that couldn't be drawn or shown changes nothing that can be clicked. The next good one changes all of it.
void AFailedFrameLeavesTheClicksAlone() {
    AppState state;
    const PillContext context{*g_testRenderer, state, g_testSettings, g_testNow};
    const Activity open = ActivityForKind(IslandKind::Idle, context, false, true), alert = ActivityForKind(IslandKind::ToolAlert, context);
    const Activity closed = ActivityForKind(IslandKind::Idle, context), live = ActivityForKind(IslandKind::ToolLive, context, true);
    const auto render = [&](const Activity& main, const std::optional<Activity>& side) {
        g_testNow += 0.02;
        return g_testRenderer->Render(state, g_testSettings, main, side, side ? 1.0f : 0.0f, main.width, main.height, false, false, g_testNow);
    };
    const auto seen = [] { return std::tuple{g_onIsland.kinds, g_onIsland.split, g_store.hits.page.has_value(), g_store.hits.regions.size(), g_pillClientRect.left, g_pillClientRect.bottom}; };
    const UINT refreshes = GpuSurface::refreshes;
    GoToTab(Tab::Control);
    for (const bool drawn : {false, true}) {   // EndDraw fails, or Present does
        Draw(state, open, std::nullopt);
        g_testNow += 3.0;   // what was there before has faded
        Draw(state, open, std::nullopt);
        const auto before = seen();
        CHECK(g_store.hits.page && !g_store.hits.regions.empty());
        if (drawn) GpuSurface::refreshes = 99;   // more than Present takes
        else g_testRenderer->target_->SetTarget(nullptr);
        CHECK(!render(closed, live));
        CHECK(seen() == before);
        GpuSurface::refreshes = refreshes;
        g_testRenderer->target_->SetTarget(g_testRenderer->backBuffer_.Get());
        CHECK(render(closed, live));
        CHECK((g_onIsland.kinds == std::vector{IslandKind::Idle, IslandKind::ToolLive}) && g_onIsland.split > 0.0f && !g_store.hits.page && g_store.hits.regions.empty());
        CHECK(g_pillClientRect.bottom - g_pillClientRect.top == closed.height);
    }
    CHECK(render(alert, std::nullopt) && g_onIsland.Covered() && g_onIsland.split == 0.0f);
    ForgetFrame();   // hidden
    CHECK(!g_pillClientRect.valid && g_onIsland.kinds == std::vector{IslandKind::Idle} && g_store.hits.regions.empty());
}
