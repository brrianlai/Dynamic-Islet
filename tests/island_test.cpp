// Tests for what the render loop decides: hover, hiding, sizes and when to draw (see build/build.py --test).
void OpenMenu(POINT, std::function<MenuItems()>, std::function<void()>) {}   // the window it opens isn't in this test

bool Near(double a, double b, double by = 1e-6) { return std::fabs(a - b) < by; }

void OnlyARestingPointerOpensIt() {
    HoverIntent h;
    CHECK(!h.Step(false, false, 0.0) && !h.Settling());
    CHECK(!h.Step(true, false, 1.00) && h.Settling());
    CHECK(!h.Step(false, false, 1.10));                      // swept across
    CHECK(!h.Step(false, false, 1.50) && !h.Settling());
    CHECK(!h.Step(true, false, 2.00));
    CHECK(h.Step(true, false, 2.19) && !h.Settling());
    CHECK(h.Step(false, false, 3.00) && h.Step(true, false, 3.10) && h.Step(true, false, 3.50));   // away for a moment
    CHECK(h.Step(false, true, 4.0) && h.Step(false, true, 9.0));   // a menu is open: stays as it was
    CHECK(h.Step(false, false, 9.1) && !h.Step(false, false, 9.3));
}
// The closed pill reached further than the open island does, and the pointer was at its end.
void AWidePillStaysOpenUnderThePointer() {
    HoverIntent h;
    OpenedFrom from;
    const RECT closed{100, 0, 560, 36}, open{140, 0, 520, 184};
    RECT pill = closed;
    POINT at{550, 18};
    int changes = 0;
    bool was = false;
    const auto pass = [&](double now) {
        const bool rests = h.Step(from.Has(pill, at), false, now) && !was;
        from.Step(rests, h.Meant(), pill);
        changes += h.Meant() != was;
        was = h.Meant();
        pill = was ? open : closed;
    };
    double now = 1.0;
    for (; now < 6.0; now += 0.016) pass(now);
    CHECK(was && changes == 1);          // it opened once, and stays
    at = {550, 100};                     // beside the island, below where the pill was
    for (; now < 7.0; now += 0.016) pass(now);
    CHECK(!was && changes == 2);
    CHECK(!from.Has(open, {550, 18}));   // and that is forgotten
}
void PausedMusicGivesWayToTheClock() {
    IdleMusic m;
    CHECK(!m.Step(true, true, -1.0, 2, 0.0) && m.DueAt(2) > 1e8);
    CHECK(!m.Step(true, false, -1.0, 2, 10.0) && Near(m.DueAt(2), 130.0));
    CHECK(!m.Step(true, false, -1.0, 2, 129.9) && m.Step(true, false, -1.0, 2, 130.0));
    CHECK(!m.Step(true, true, -1.0, 2, 131.0));
    CHECK(!m.Step(true, false, -1.0, 0, 200.0) && !m.Step(true, false, -1.0, 0, 9999.0) && m.DueAt(0) > 1e8);   // never
    CHECK(!m.Step(false, false, -1.0, 2, 99999.0));
    // A source paused long ago, shown again because the one that played has closed: it does not come back.
    CHECK(!m.Step(true, true, -1.0, 2, 100000.0) && m.Step(true, false, 90000.0, 2, 100001.0));
}
void TheClockTakesOverOnceTheMusicHasFaded() {
    CHECK(ClockTakesOver(true, false, 36.0f, 1.0f, false, false));
    CHECK(!ClockTakesOver(true, false, 36.0f, 0.6f, false, false));   // the cover is still there
    CHECK(!ClockTakesOver(true, false, 44.0f, 1.0f, false, false));   // not at its size yet
    CHECK(!ClockTakesOver(true, true, 36.0f, 1.0f, false, false) && !ClockTakesOver(false, false, 36.0f, 1.0f, false, false));
    CHECK(ClockTakesOver(true, false, 80.0f, 1.0f, true, true));      // an alert is up: the player doesn't come back for that
    CHECK(ClockTakesOver(true, true, 64.0f, 1.0f, true, true));       // nor when the pointer is on the alert
    CHECK(!ClockTakesOver(true, true, 80.0f, 1.0f, true, false) && !ClockTakesOver(false, false, 36.0f, 1.0f, true, false));
}
// The pointer was on an alert that has gone. It isn't there to open the island, unless that was open before.
void AnAlertThatGoesLeavesItClosed() {
    StayClosed s;
    CHECK(!s.Step(false, false, true, false));    // open, with the pointer on it
    CHECK(!s.Step(false, true, true, false));     // an alert comes
    CHECK(!s.Step(false, false, true, false));    // and goes: open again
    CHECK(!s.Step(false, false, false, false));
    CHECK(!s.Step(false, true, false, false) && !s.Step(false, true, true, true));   // another; now the pointer comes to it
    CHECK(s.Step(false, false, true, false));     // it stays closed
    CHECK(s.Step(true, false, true, false));      // for as long as the pointer means it, also if the pill is smaller by now
    CHECK(!s.Step(true, false, false, false));
}
void WhatShowsOverAFullScreenApp() {
    CHECK(DecideShowing({}) == Showing::Yes);
    CHECK(DecideShowing({.fullscreen = true}) == Showing::Suppressed);
    CHECK(DecideShowing({.fullscreen = true, .alert = true}) == Showing::Yes);
    CHECK(DecideShowing({.fullscreen = true, .newTrack = true}) == Showing::Suppressed);
    CHECK(DecideShowing({.fullscreen = true, .appHidden = true, .alert = true}) == Showing::Suppressed);
    CHECK(DecideShowing({.fullscreen = true, .appHidden = true, .revealed = true}) == Showing::Yes);
    CHECK(DecideShowing({.fullscreen = true, .pinned = true}) == Showing::Yes);
}
void ExpansionKeepsItsReasonsSeparate() {
    const IslandExpansion approaching = DecideExpansion({.pointing = true, .onHover = true});
    CHECK(approaching.opening && !approaching.hover && !approaching.open);
    CHECK(DecideExpansion({.pointed = true, .onHover = true}).open);
    CHECK(!DecideExpansion({.pointed = true}).open);
    CHECK(DecideExpansion({.pointed = true, .clicked = true}).open);
    CHECK(!DecideExpansion({.clicked = true}).open);
    CHECK(DecideExpansion({.pointing = true, .clicked = true}).open);   // clicked before the pointer has rested there
    CHECK(DecideExpansion({.clicked = true, .keyboard = true}).open);
    CHECK(!DecideExpansion({.keyboard = true}).open);
    CHECK(DecideExpansion({.shortcut = true}).open);   // the menu can have the keyboard meanwhile
    CHECK(!DecideExpansion({.shortcut = true, .holdClosed = true}).open);
    const IslandExpansion pinned = DecideExpansion({.pinned = true, .holdClosed = true});
    CHECK(pinned.pinned && !pinned.open && !pinned.hover);
    const IslandExpansion hidden = DecideExpansion({.hidden = true, .pointed = true, .pointing = true, .onHover = true,
                                                    .clicked = true, .shortcut = true, .keyboard = true, .pinned = true});
    CHECK(!hidden.hover && !hidden.open && !hidden.pinned && !hidden.opening);
    CHECK(!DecideExpansion({.behind = true, .pointed = true, .onHover = true}).hover);
    CHECK(DecideExpansion({.behind = true, .alert = true, .pointed = true}).hover);   // it lifts under the pointer there as well

    CHECK(DecideExpansionShortcut(false, false, false, false) == ExpansionShortcut::Open);
    CHECK(DecideExpansionShortcut(false, false, false, true) == ExpansionShortcut::Ignore);
    CHECK(DecideExpansionShortcut(true, true, false, false) == ExpansionShortcut::Ignore);
    CHECK(DecideExpansionShortcut(false, true, false, true) == ExpansionShortcut::Close);
    CHECK(DecideExpansionShortcut(false, false, true, false) == ExpansionShortcut::Close);
}
void FullscreenRevealFollowsTheExternalWindow() {
    IslandStore::View view;
    const HWND game = reinterpret_cast<HWND>(1), other = reinterpret_cast<HWND>(2);
    CHECK(UpdateForegroundSuppression(view, game, true));
    view.fullscreenOverrideVisible = true;
    CHECK(!UpdateForegroundSuppression(view, game, true) && view.fullscreenOverrideVisible);
    // Two full-screen windows are different suppression sessions, even though the boolean has not changed.
    CHECK(!UpdateForegroundSuppression(view, other, true) && !view.fullscreenOverrideVisible);
    view.fullscreenOverrideVisible = true;
    CHECK(UpdateForegroundSuppression(view, other, false) && !view.fullscreenOverrideVisible && !view.suppressionWindow);
    CHECK(DecideExpansion({.shortcut = true}).open);
    CHECK(DecideExpansionShortcut(false, true, false, false) == ExpansionShortcut::Close);
    CHECK(!DecideExpansion({.pointed = true, .onHover = true, .holdClosed = true}).open);
}

void AHiddenIslandWakesForWhatCanShow() {
    CHECK(AwayAfterWake(Away::FullScreen, {.byHand = true}) == Away::ByHand);
    CHECK(AwayAfterWake(Away::ByHand, {.fullscreen = true}) == Away::No);   // manual reveal brings the window back first
    CHECK(AwayAfterWake(Away::FullScreen, {.idle = true}) == Away::Idle);
    CHECK(AwayAfterWake(Away::Idle, {.fullscreen = true, .idle = true, .covered = true}) == Away::FullScreen);
    CHECK(AwayAfterWake(Away::Idle, {.fullscreen = true, .pinned = true, .idle = true}) == Away::Idle);
    CHECK(AwayAfterWake(Away::Idle, {.fullscreen = true, .pinned = true, .idle = true, .covered = true}) == Away::No);
    CHECK(AwayAfterWake(Away::FullScreen, {.fullscreen = true, .appHidden = true, .alert = true}) == Away::FullScreen);
    CHECK(AwayAfterWake(Away::FullScreen, {.fullscreen = true, .alert = true}) == Away::No);
    CHECK(AwayAfterWake(Away::FullScreen, {.fullscreen = true, .revealed = true}) == Away::No);

    CHECK(AwayAfterShrink({.byHand = true}, false, false, false) == Away::No);
    CHECK(AwayAfterShrink({.byHand = true}, false, true, true) == Away::ByHand);
    CHECK(AwayAfterShrink({.fullscreen = true}, true, true, false) == Away::No);
    CHECK(AwayAfterShrink({.fullscreen = true}, false, true, false) == Away::FullScreen);
    CHECK(AwayAfterShrink({.idle = true}, false, true, true) == Away::No);
    CHECK(AwayAfterShrink({.idle = true}, false, true, false) == Away::Idle);
}
void ItDimsAndHidesWhenNobodyIsThere() {
    const auto is = [](double seconds, int dim, int hide, UserIdle idle) { return IdleAfter(seconds, dim, hide) == idle; };
    CHECK(is(1e6, 0, 0, UserIdle::No));
    CHECK(is(59.0, 60, 300, UserIdle::No) && is(60.0, 60, 300, UserIdle::Dimmed) && is(299.0, 60, 300, UserIdle::Dimmed) && is(300.0, 60, 300, UserIdle::Hidden));
    CHECK(is(29.9, 30, 30, UserIdle::No) && is(30.0, 30, 30, UserIdle::Hidden));      // due together: it only hides
    CHECK(is(59.0, 300, 60, UserIdle::No) && is(60.0, 300, 60, UserIdle::Hidden) && is(300.0, 300, 60, UserIdle::Hidden));
    CHECK(is(1e6, 15, 0, UserIdle::Dimmed) && is(1e6, 0, 15, UserIdle::Hidden));

    // Only an alert shows then, and over a full-screen app only one that may.
    CHECK(DecideShowing({.pinned = true, .alert = true, .byHand = true, .covered = true}) == Showing::Suppressed);
    CHECK(DecideShowing({.idle = true}) == Showing::Suppressed && DecideShowing({.idle = true, .covered = true}) == Showing::Yes);
    CHECK(DecideShowing({.pinned = true, .newTrack = true, .idle = true}) == Showing::Suppressed);
    CHECK(DecideShowing({.fullscreen = true, .revealed = true, .idle = true}) == Showing::Suppressed);
    CHECK(DecideShowing({.fullscreen = true, .idle = true, .covered = true}) == Showing::Suppressed);
    CHECK(DecideShowing({.fullscreen = true, .alert = true, .idle = true, .covered = true}) == Showing::Yes);
}
// What the test menu begins: the mouse still moves from the click, and only what comes later counts.
void PretendingToBeAwayEndsWithTheNextInput() {
    PretendIdle p;
    CHECK(p.Seconds(1, 100.0) == 0.0);
    p.Begin(30.0, 100.0);
    CHECK(Near(p.Seconds(1, 100.0), 30.0) && Near(p.Seconds(2, 101.0), 31.0) && Near(p.Seconds(3, 102.5), 32.5));
    CHECK(Near(p.Seconds(3, 160.0), 90.0) && p.Seconds(4, 161.0) == 0.0 && p.Seconds(4, 162.0) == 0.0);
    p.Begin(15.0, 200.0);
    CHECK(Near(p.Seconds(9, 203.0), 18.0) && p.Seconds(10, 204.0) == 0.0);
}
// Whatever a step moves is drawn, also by the last one after slow frames, or it would rest a pixel beside its place.
void EveryMoveIsDrawn() {
    int moves = 0;
    for (const float dt : {0.004f, 0.0166f, 0.033f, 0.050f}) {
        for (int x = -100; x <= 100; x += 7) {
            IslandSprings s;
            s.Aim({150.0f, 44.0f}, std::nullopt, 1.0f);
            for (int i = 0; i < 1000 && s.Step(dt); ++i) {}
            s.MoveAside({x, 90 - x}, false);
            for (int i = 0; i < 1000; ++i) {
                const POINT before = s.Aside();
                const bool draws = s.Step(dt);
                if (s.Aside().x == before.x && s.Aside().y == before.y) continue;
                CHECK(draws);
                ++moves;
            }
            CHECK(s.Aside().x == x && s.Aside().y == 90 - x && !s.Moving() && !s.Step(dt));
        }
    }
    CHECK(moves > 0);
}
// A graph's curve goes through its points, however far apart they are.
void TheCurveMeetsItsPoints() {
    constexpr int kSteps = FigureUI::GraphShape::kSteps;
    const std::vector<std::pair<int, float>> points{{0, 5.0f}, {1, 40.0f}, {4, 12.0f}, {60, 30.0f}, {61, 2.0f}, {200, 25.0f}, {330, 8.0f}, {kSteps, 20.0f}};
    std::vector<D2D1_POINT_2F> line;
    for (const auto& [step, y] : points) line.push_back({static_cast<float>(step) / kSteps, y});
    const auto curve = FigureUI::CurveThrough(line, 1.0f);
    for (const auto& [step, y] : points) CHECK(std::fabs(curve[static_cast<size_t>(step)] - y) < 0.05f);
}
// A large alert has no room for a second pill. One that is there goes in as the alert opens, and one that isn't never shows:
// the island doesn't swing to the side and back.
void ALargeAlertOpensInPlace() {
    for (const bool before : {false, true}) {
        IslandSprings s;
        const Activity side{.kind = IslandKind::ToolLive, .width = 104.0f, .height = 44.0f};
        const auto middle = [&] { return -0.5f * PairWidth(s.Size().width, s.Beside() ? s.Beside()->width : 0.0f, s.Side(), 12.0f) + 0.5f * s.Size().width; };   // of the main pill
        for (int i = 0; i < 200; ++i) s.Aim({150.0f, 44.0f}, before ? std::optional(side) : std::nullopt, 1.0f), s.Step(0.01f);
        float last = middle();
        CHECK(Near(last, before ? -58.0f : 0.0f));
        for (int i = 0; i < 200; ++i) {
            s.Aim({330.0f, 80.0f}, side, 1.0f), s.Step(0.01f);
            CHECK(middle() >= last - 0.01f && middle() <= 0.01f);
            last = middle();
        }
        CHECK(Near(last, 0.0f));
    }
}
void ItGrowsWithABounceAndShrinksWithout() {
    IslandSprings s;
    const auto run = [&](D2D1_SIZE_F size, float& least, float& most) {
        for (int i = 0; i < 600; ++i) {
            s.Aim(size, std::nullopt, 1.0f);
            s.Step(1.0f / 165.0f);
            least = std::min(least, s.Size().height), most = std::max(most, s.Size().height);
        }
    };
    float least = 1e9f, most = 0.0f;
    run({380.0f, 184.0f}, least, most);
    CHECK(most > 184.5f && most < 200.0f && s.Size().height == 184.0f && !s.Moving());
    least = 1e9f;
    run({150.0f, 44.0f}, least, most);
    CHECK(least > 43.5f && s.Size().height == 44.0f);
    s.Aim({380.0f, 184.0f}, std::nullopt, 1.0f);
    s.Step(10.0f);                                           // a long gap counts as 50 ms
    CHECK(s.Size().height < 100.0f && s.Moving());
    s.Bloom();
    CHECK(s.Size().width == 0.0f && s.Size().height == 0.0f);
}
// Something arrives: a soft push away from the edge of the screen and back, never from one place to another.
void AnArrivalNudgesTheIsland() {
    IslandSprings s;
    float furthest = 0.0f, step = 0.0f, before = 0.0f;
    const auto run = [&](int frames) {
        for (int i = 0; i < frames; ++i) {
            s.Step(1.0f / 144.0f);
            step = std::max(step, std::fabs(s.Drop() - before));
            before = s.Drop();
            furthest = std::max(furthest, before);
        }
    };
    s.Bounce(1.0f);
    CHECK(s.Drop() == 0.0f && s.Moving());
    run(10);
    s.Bounce(1.0f);   // and another one right after
    run(200);
    CHECK(furthest > 3.0f && furthest < 7.0f && step < 1.2f);
    CHECK(s.Drop() == 0.0f && !s.Moving());
    s.Bounce(-1.0f);  // at the bottom of the screen it goes up
    run(10);
    CHECK(s.Drop() < -2.0f);
}
// Moved aside it draws until it is on its last pixel, and no longer. Called back on the way it doesn't stop as it passes.
void AMoveEndsOnItsLastPixel() {
    for (const LONG by : {3L, 60L, 500L}) {
        IslandSprings s;
        for (int i = 0; i < 300; ++i) s.Aim({150.0f, 44.0f}, std::nullopt, 1.0f), s.Step(0.006f);
        s.MoveAside({by, 0}, false);
        int there = 0, frames = 0;   // since when it is seen where it belongs, and how long it goes on
        for (; frames < 400 && s.Step(0.006f); ++frames) if (!there && s.Aside().x == by) there = frames;
        if (!there) there = frames;   // it stopped as it got there
        CHECK(s.Aside().x == by && frames - there < 25 && frames > 20 && frames < 140);
    }
    IslandSprings s;
    for (int i = 0; i < 300; ++i) s.Aim({150.0f, 44.0f}, std::nullopt, 1.0f), s.Step(0.006f);
    s.MoveAside({500, 0}, false);
    for (int i = 0; i < 15; ++i) s.Step(0.006f);
    const LONG at = s.Aside().x;
    s.MoveAside({at + 20, 0}, false);
    LONG last = at, most = 0;
    while (s.Step(0.006f)) most = std::max(most, std::abs(s.Aside().x - std::exchange(last, s.Aside().x)));
    CHECK(s.Aside().x == at + 20 && most < 25);
}
void TheSmallPillWaitsForTheIslandToClose() {
    IslandSprings s;
    const Activity timer{.kind = IslandKind::ToolLive, .width = 104.0f, .height = 36.0f};
    for (int i = 0; i < 600; ++i) s.Aim({380.0f, 184.0f}, std::nullopt, 1.0f), s.Step(0.006f);
    s.Aim({150.0f, 44.0f}, timer, 1.0f);
    s.Step(0.006f);
    CHECK(!s.Beside() && s.Side() == 0.0f);                  // still 184 high
    float at = 0.0f;
    for (int i = 0; i < 600 && !s.Beside(); ++i) at = s.Size().height, s.Aim({150.0f, 44.0f}, timer, 1.0f), s.Step(0.006f);
    CHECK(at < 76.0f && at > 60.0f);
    for (int i = 0; i < 600; ++i) s.Aim({150.0f, 44.0f}, timer, 1.0f), s.Step(0.006f);
    CHECK(s.Side() == 1.0f && s.Beside() && Near(s.Beside()->height, 44.0, 0.01));   // as tall as the main pill
    for (int i = 0; i < 600; ++i) s.Aim({150.0f, 44.0f}, std::nullopt, 1.0f), s.Step(0.006f);
    CHECK(!s.Beside() && s.Side() == 0.0f && !s.Moving());
}
// Its pill gets as tall as music and no taller. Beside an alert that is, it goes to the middle.
void TheSmallPillGetsNoTallerThanMusic() {
    IslandSprings s;
    const Activity timer{.kind = IslandKind::ToolLive, .width = 104.0f, .height = 36.0f};
    float step = 0.0f, before = 0.0f;
    const auto top = [&](const D2D1_SIZE_F& main) {
        const SidePill p = s.LivePill();
        return LayOutPair(0, 0, main.width, main.height, p.width, p.rest, 1.0f, 12, p.centered, false, 44, p.height - p.rest).side.top;
    };
    const auto to = [&](D2D1_SIZE_F main) {
        for (int i = 0; i < 600; ++i) {
            s.Aim(main, timer, 1.0f), s.Step(0.006f);
            step = std::max(step, std::fabs(top(s.Size()) - std::exchange(before, top(s.Size()))));
        }
    };
    to({150.0f, 36.0f});
    CHECK(Near(s.Beside()->height, 36.0, 0.01) && Near(top(s.Size()), 0.0, 0.01));
    to({360.0f, 64.0f});
    CHECK(Near(s.Beside()->height, kPillHeight, 0.01) && Near(top(s.Size()), 10.0, 0.05));
    to({150.0f, 36.0f});
    CHECK(Near(s.Beside()->height, 36.0, 0.01) && Near(top(s.Size()), 0.0, 0.01));
    CHECK(step < 1.0f);
}
// The time on its way to the small pill aims at it, also while that is hidden: it must never jump.
void TheSmallPillNeverJumps() {
    const Activity timer{.kind = IslandKind::ToolLive, .width = 104.0f, .height = 36.0f};
    for (const bool shownBefore : {true, false}) {
        IslandSprings s;
        if (shownBefore) for (int i = 0; i < 600; ++i) s.Aim({150.0f, 44.0f}, timer, 1.0f), s.Step(0.006f);
        float most = 0.0f, last = -1.0f;
        const auto to = [&](D2D1_SIZE_F main, int steps) {
            for (int i = 0; i < steps; ++i) {
                s.Aim(main, timer, 1.0f), s.Step(0.006f);
                const float now = s.LivePill().height;
                if (last >= 0.0f) most = std::max(most, std::fabs(now - last));
                last = now;
            }
        };
        to({380.0f, 184.0f}, 300);
        CHECK(s.LivePill().width == 104.0f && s.LivePill().height > 30.0f);
        to({150.0f, 44.0f}, 600);
        CHECK(most < 1.0f && Near(s.LivePill().height, 44.0, 0.01));
        to({180.0f, 36.0f}, 600);
        to({380.0f, 184.0f}, 20);   // and turned around half-way
        to({180.0f, 36.0f}, 600);
        CHECK(most < 1.0f && Near(s.LivePill().height, 36.0, 0.01));
    }
}

void ShortcutFocusLossEndsOnlyItsOpeningReason() {
    auto& view = g_store.view;
    view.shortcutExpanded = view.clickExpanded = true;
    view.fullscreenOverrideVisible = true;
    IslandKeys::active = g_store.keys.browsing = true;
    IslandKeys::Lost(true);   // transferring focus to the island's own menu
    CHECK(view.shortcutExpanded && !IslandKeys::active && !g_store.keys.browsing);
    IslandKeys::Lost();
    CHECK(!view.shortcutExpanded && view.clickExpanded && view.fullscreenOverrideVisible);
    view.clickExpanded = false;
    view.fullscreenOverrideVisible = false;
}

void StatusTextRollsOnlyOnChanges() {
    RollingText status;
    BeginFrame(1000.0);
    CHECK(!status.Step(L"On battery"));
    BeginFrame(1000.01);
    CHECK(status.Step(L"Charging"));
    BeginFrame(1000.11);
    CHECK(status.Step(L"Charging"));
    float out = 0.0f, in = 0.0f;
    status.Draw(13.0f, [&](const std::wstring& text, float alpha, float dy) {
        if (text == L"On battery") out = dy;
        if (text == L"Charging") in = dy;
        CHECK(alpha > 0.0f);
    });
    CHECK(out > 0.0f && in > 0.0f);   // the old text drops; the new text rises into place
    BeginFrame(1000.21);
    CHECK(status.Step(L"On battery"));
    CHECK(status.Before() == L"Charging");
    BeginFrame(1001.0);
    CHECK(!status.Step(L"On battery"));
    // With animations off, the new text fades in and the old text fades out in place.
    g_reduceMotion = true;
    BeginFrame(1001.01);
    CHECK(status.Step(L"Charging"));
    BeginFrame(1001.11);
    CHECK(status.Step(L"Charging"));
    status.Draw(13.0f, [](const std::wstring&, float, float dy) { CHECK(dy == 0.0f); });
    g_reduceMotion = false;
}

// Windows' "Animation effects" off: things are simply where they belong, while fades keep their time.
void WithAnimationsOffNothingTravels() {
    g_reduceMotion = true;
    IslandSprings s;
    s.Aim({380.0f, 184.0f}, std::nullopt, 1.0f);
    CHECK(s.Step(0.006f) && s.Size().width == 380.0f && s.Size().height == 184.0f && !s.Moving());   // there at once, and drawn
    CHECK(!s.Step(0.006f));
    const Activity timer{.kind = IslandKind::ToolLive, .width = 104.0f, .height = 36.0f};
    s.Aim({150.0f, 44.0f}, timer, 1.0f), s.Step(0.006f);
    s.Aim({150.0f, 44.0f}, timer, 1.0f), s.Step(0.006f);
    CHECK(s.Size().height == 44.0f && s.Side() == 1.0f && s.Beside());
    s.Aim({150.0f, 44.0f}, std::nullopt, 1.0f), s.Step(0.006f);
    CHECK(!s.Beside() && !s.Moving());

    Animated place, fade, smooth;
    BeginFrame(500.0);
    BeginFrame(500.01);
    place = 0.0f, fade = 0.0f, smooth = 0.0f;                               // on screen the frame before
    CHECK(place.To(10.0f, 0.40f, 0.88f) == 10.0f && !place.Moving());
    CHECK(smooth.Travel(10.0f, Springs::kFocus) == 10.0f && !smooth.Moving());   // it has no bounce, but it does travel
    CHECK(fade.To(1.0f, 0.30f) < 0.5f && fade.Moving());
    CHECK(SpringCurve(0.01f, 0.40f, 0.56f) == 1.0f && Shift(14.0f) == 0.0f);
    g_reduceMotion = false;
    CHECK(SpringCurve(0.01f, 0.40f, 0.56f) < 0.5f && Shift(14.0f) == 14.0f);
}

// At another animation speed, everything goes through the same places, only sooner or later.
void ASpeedMovesEverythingAlike() {
    const auto run = [](float speed) {
        g_motionSpeed = speed;
        IslandSprings s;
        Animated place;
        double now = 900.0;
        BeginFrame(now);
        place = 0.0f;
        std::vector<float> seen;
        for (int i = 0; i < 40; ++i) {
            BeginFrame(now += 0.008 / speed);
            s.Aim({380.0f, 184.0f}, std::nullopt, 1.0f);
            s.Step(0.008f / speed);
            seen.push_back(s.Size().height);
            seen.push_back(place.To(100.0f, Springs::kSlide));
            seen.push_back(MotionSince(900.0, now) * 100.0f);
        }
        g_motionSpeed = 1.0f;
        return seen;
    };
    const std::vector<float> usual = run(1.0f);
    CHECK(usual[1] > 0.0f && usual[1] < 50.0f);
    for (const float speed : {0.7f, 1.4f}) {
        const std::vector<float> other = run(speed);
        float apart = 0.0f;
        for (size_t i = 0; i < usual.size(); ++i) apart = std::max(apart, std::fabs(usual[i] - other[i]));
        CHECK(apart < 0.6f);
        if (apart >= 0.6f) std::printf("  at %.1f times the speed it is up to %.2f away\n", speed, apart);
    }
}

void ItDrawsOnlyWhenSomethingIsDue() {
    // At rest, nothing is drawn, and the wait lasts until something is due.
    Pace p = DecidePace(false, Motion::None, 60.0, 165, 0, 10.0);
    CHECK(!p.draw && !p.boost && p.waitSec == 50.0);
    CHECK(DecidePace(false, Motion::None, 10.0, 165, 0, 10.0).draw && DecidePace(false, Motion::None, 9.0, 165, 0, 10.0).draw);
    // Full motion follows the monitor: showing the frame does the waiting. A lower cap has to wait here.
    p = DecidePace(false, Motion::Full, 60.0, 165, 0, 10.0);
    CHECK(p.draw && p.boost && p.waitSec == 0.0);
    p = DecidePace(true, Motion::None, 60.0, 165, 60, 10.0);
    CHECK(p.draw && p.boost && Near(p.waitSec, 1 / 60.0));
    // Gentle motion: every 2nd refresh at 165 Hz, every 4th at 240, every one at 60. 119.88 Hz reads as 119.
    p = DecidePace(false, Motion::Gentle, 60.0, 165, 0, 10.0);
    CHECK(p.draw && !p.boost && Near(p.waitSec, 2 / 165.0));
    CHECK(Near(DecidePace(false, Motion::Gentle, 60.0, 240, 0, 10.0).waitSec, 4 / 240.0));
    CHECK(Near(DecidePace(false, Motion::Gentle, 60.0, 119, 0, 10.0).waitSec, 2 / 119.0));
    CHECK(DecidePace(false, Motion::Gentle, 60.0, 60, 0, 10.0).waitSec == 0.0);
    // The waveform on the closed island: some 40 a second.
    for (const auto& [hz, every] : {std::pair{60, 2}, {120, 3}, {144, 4}, {165, 4}, {240, 6}}) {
        CHECK(Near(DecidePace(false, Motion::Slow, 60.0, hz, 0, 10.0).waitSec, static_cast<double>(every) / hz));
    }
}
void DeadlinesComeDueOnce() {
    Deadlines<3> d;
    CHECK(d.Next() == kForever && !d.Due(1, 1e6));
    d.At(1, 100.0);
    d.At(2, 40.0);
    CHECK(d.Next() == 40.0 && !d.Due(1, 99.0));
    d.Clear(2);
    CHECK(d.Next() == 100.0);
    CHECK(d.Due(1, 5000.0));   // it passed while the PC slept
    CHECK(!d.Due(1, 5000.0) && d.Next() == kForever);
}
void TheClockKnowsWhenItNextTicks() {
    SYSTEMTIME t = {};
    t.wSecond = 59, t.wMilliseconds = 750;
    CHECK(Near(ToNextTick(t, false), 0.25, 0.01) && Near(ToNextTick(t, true), 0.25, 0.01));
    t.wSecond = 10, t.wMilliseconds = 0;
    CHECK(Near(ToNextTick(t, false), 50.0, 0.01) && Near(ToNextTick(t, true), 1.0, 0.01));
}
void WhatIsDrawnSaysWhenItChanges() {
    g_drawAgainAt = kForever;
    DrawAgainAt(20.0);
    DrawAgainAt(30.0);
    CHECK(g_drawAgainAt == 20.0);
    g_drawAgainAt = kForever;
}
// The player's position after it stood still for a while, with nothing drawn: playing on starts from where it was.
void ThePositionDoesNotJumpAfterARest() {
    Media::State m;
    m.title = L"A Song", m.endTicks = 2000000000, m.positionTicks = 500000000;
    CHECK(Near(ShownPositionSec(m), 50.0));
    g_playbackClock.lastNow -= 5.0;
    m.playing.reported = true;
    m.lastUpdatedTicks = GetTickCount64();
    CHECK(Near(ShownPositionSec(m), 50.0, 0.05));
}


// A video at another speed: the clock keeps up with it, and changing the speed doesn't make it jump.
void ASpeedMovesThePosition() {
    AppState app;
    const int64_t start = 1000000;
    const auto report = [&](double rate, int64_t tick, int64_t position, int64_t stamp) {
        Media::Polled poll;
        Media::State& m = poll.media;
        m.available = true, m.title = L"A Talk", m.endTicks = 36000000000, m.rate = rate, m.playing.reported = true;
        poll.hasTimeline = true, poll.tick = start + tick, poll.stamp = stamp, poll.rawPosition = position;
        m.positionTicks = position + static_cast<int64_t>(static_cast<double>(tick) * 10000.0 * rate);   // aged, as the media task does it
        Reducer::Apply(app, std::move(poll), static_cast<double>(tick) / 1000.0);
        return (static_cast<double>(app.media->positionTicks) + static_cast<double>(start + tick - app.media->lastUpdatedTicks) * 10000.0 * app.media->rate) / 1e7;
    };
    CHECK(Near(report(2.0, 0, 0, 1), 0.0) && Near(report(2.0, 10000, 0, 1), 20.0));
    CHECK(Near(report(1.0, 20000, 0, 1), 40.0));   // ten seconds more at twice the speed, then it changed
    CHECK(Near(report(1.0, 30000, 0, 1), 50.0));

    Media::State m;
    m.title = L"A Talk", m.endTicks = 36000000000, m.positionTicks = 0, m.rate = 2.0, m.playing.reported = true;
    m.lastUpdatedTicks = static_cast<int64_t>(GetTickCount64()) - 10000;
    CHECK(Near(ShownPositionSec(m), 20.0, 0.1));
}
// At rest it is exactly where it belongs. A touch beside it, whatever wakes the loop later would set it off again.
void AtRestItIsInItsPlace() {
    for (const float hz : {60.0f, 144.0f, 175.0f, 240.0f}) {
        for (const float from : {120.0f, 176.0f, 380.0f}) {
            IslandSprings s;
            for (int i = 0; i < 2000; ++i) s.Aim({from, 44.0f}, std::nullopt, 1.0f), s.Step(1.0f / hz);
            s.Aim({76.0f, 36.0f}, std::nullopt, 1.0f);
            int steps = 0;
            while (s.Step(1.0f / hz) && steps < 2000) ++steps;
            CHECK(steps < 2000 && s.Size().width == 76.0f && s.Size().height == 36.0f);
            CHECK(!s.Step(0.05f));
        }
    }
}
void VolumeWritesRetryOnAReplacementEndpoint() {
    struct Endpoint {
        const HRESULT* result = nullptr;
        explicit operator bool() const { return result; }
        const HRESULT* Get() const { return result; }
    } endpoint;
    const HRESULT working = S_OK;
    const HRESULT disconnected = E_FAIL;
    const HRESULT* replacement = &working;
    int binds = 0;
    std::vector<const HRESULT*> writes;
    DefaultOutput::Announce(L"speakers");
    OutputBinding bound{g_audioEndpointVersion.load(), L"speakers"};
    std::wstring found = bound.id;
    const auto bind = [&] {
        ++binds;
        endpoint.result = replacement;
        bound.Update(g_audioEndpointVersion.load(), found);
    };
    const auto write = [&](const HRESULT* attempted) {
        writes.push_back(attempted);
        return *attempted;
    };
    const auto ask = [&](unsigned asked) {
        writes.clear();
        WriteOutputVolume(asked, bound, endpoint, bind, write);
    };
    const auto now = [] { return g_audioEndpointVersion.load(); };

    endpoint.result = &working;
    ask(now());
    CHECK(binds == 0 && writes.size() == 1 && writes.front() == &working);

    endpoint.result = nullptr;   // activation failed while following the device
    ask(now());
    CHECK(binds == 1 && writes.size() == 1 && writes.front() == &working);

    endpoint.result = &disconnected;
    ask(now());
    CHECK((binds == 2 && writes == std::vector{&disconnected, &working}));

    replacement = &disconnected;
    ask(now());   // still cached and working
    CHECK(binds == 2 && writes.size() == 1 && writes.front() == &working);
    endpoint.result = &disconnected;
    ask(now());
    CHECK((binds == 3 && writes == std::vector{&disconnected, &disconnected}));

    // Asked for before the output changed, and to another one and back: nothing is written.
    endpoint.result = replacement = &working;
    unsigned asked = now();
    DefaultOutput::Announce(found.c_str());
    ask(asked);
    CHECK(binds == 3 && writes.empty());
    DefaultOutput::Announce(found.c_str());
    ask(asked);
    CHECK(binds == 3 && writes.empty());

    // Asked for after the change, ahead of the rebind: the new output is bound first.
    ask(now());
    CHECK(binds == 4 && writes.size() == 1 && bound.version == now());

    // The output changes while it is being bound again.
    endpoint.result = &disconnected;
    asked = now();
    writes.clear();
    WriteOutputVolume(asked, bound, endpoint, [&] { DefaultOutput::Announce(found.c_str()), bind(); }, write);
    CHECK((writes == std::vector{&disconnected}));

    // The output is another before Windows has said so: it is bound, and not written to.
    ask(now());
    found = L"headphones";
    endpoint.result = &disconnected;
    asked = now();
    ask(asked);
    CHECK(bound.id == L"headphones" && (writes == std::vector{&disconnected}));
    // A second request was already queued for the speakers when the first discovered the headphones.
    ask(asked);
    CHECK(writes.empty());
    ask(now());
    CHECK((writes == std::vector{&working}));

    // A refresh unrelated to a write can also discover the switch before the notification.
    asked = now();
    found = L"speakers";
    bind();
    ask(asked);
    CHECK(writes.empty());

	// B was announced but never bound. The lookup already sees C before C's callback.
	DefaultOutput::Announce(L"B");
	asked = now();
	found = L"C";
	ask(asked);
	CHECK(writes.empty() && bound.id == found && now() != asked);
	ask(asked);
	CHECK(writes.empty());
	ask(now());
	CHECK((writes == std::vector{&working}));

	// An early refresh, before the write runs, must invalidate the same requests.
	DefaultOutput::Announce(L"B");
	asked = now();
	found = L"speakers";
	bind();
	ask(asked);
	CHECK(writes.empty());

	// No default, or a failed GetId, cannot authorize an unidentified interface.
	DefaultOutput::Announce(nullptr);
	found.clear();
	ask(now());
	CHECK(writes.empty());
	ask(now());
	CHECK(writes.empty());
	found = L"speakers";
	DefaultOutput::Announce(found.c_str());
	ask(now());
	CHECK((writes == std::vector{&working}));

    // A notification between lookup and publication must not give a stale endpoint the newer version.
    asked = now();
    DefaultOutput::Announce(found.c_str());
    bound.Update(asked, L"headphones");
    CHECK(bound.version == asked && now() == asked + 1);
    ask(now());
    CHECK(bound.id == found && (writes == std::vector{&working}));

    // Even a same-device retry can be superseded after binding and before the write.
    endpoint.result = nullptr;
    writes.clear();
    WriteOutputVolume(now(), bound, endpoint, [&] { bind(); DefaultOutput::Announce(found.c_str()); }, write);
    CHECK(writes.empty());

    // It changes while it is being looked up: that is found again, and the request for the former one is dropped.
    asked = now();
    int looks = 0;
    bound.Update(LookUpCurrentOutput([&] {
        if (!looks++) DefaultOutput::Announce(found.c_str());
    }), found);
    endpoint.result = &working;
    ask(asked);
    CHECK(looks == 2 && bound.version == now() && writes.empty());
}

int main() {
    VolumeWritesRetryOnAReplacementEndpoint();
    ItDrawsOnlyWhenSomethingIsDue();
    DeadlinesComeDueOnce();
    TheClockKnowsWhenItNextTicks();
    WhatIsDrawnSaysWhenItChanges();
    ThePositionDoesNotJumpAfterARest();
    ASpeedMovesThePosition();
    OnlyARestingPointerOpensIt();
    AWidePillStaysOpenUnderThePointer();
    PausedMusicGivesWayToTheClock();
    TheClockTakesOverOnceTheMusicHasFaded();
    AnAlertThatGoesLeavesItClosed();
    ExpansionKeepsItsReasonsSeparate();
    ShortcutFocusLossEndsOnlyItsOpeningReason();
    WhatShowsOverAFullScreenApp();
    AHiddenIslandWakesForWhatCanShow();
    FullscreenRevealFollowsTheExternalWindow();
    ItDimsAndHidesWhenNobodyIsThere();
    PretendingToBeAwayEndsWithTheNextInput();
    ALargeAlertOpensInPlace();
    ItGrowsWithABounceAndShrinksWithout();
    AtRestItIsInItsPlace();
    AnArrivalNudgesTheIsland();
    AMoveEndsOnItsLastPixel();
    EveryMoveIsDrawn();
    TheCurveMeetsItsPoints();
    TheSmallPillWaitsForTheIslandToClose();
    TheSmallPillGetsNoTallerThanMusic();
    TheSmallPillNeverJumps();
    WithAnimationsOffNothingTravels();
    StatusTextRollsOnlyOnChanges();
    ASpeedMovesEverythingAlike();
    std::printf(g_failures ? "%d check(s) failed\n" : "all island tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
