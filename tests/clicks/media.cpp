// The media player and its lyrics.
// Opening the player, the cover lands with the island.
void TheCoverLandsWithTheIsland() {
    AppState state;
    state.media.Edit().available = true;
    state.media.Edit().title = L"Song";
    GoToTab(Tab::Media);
    SpringValue width, height;
    width.Reset(230.0f);
    height.Reset(44.0f);
    Activity island = ActivityForKind(IslandKind::Media, {*g_testRenderer, state, g_testSettings, g_testNow});
    bool passed = false;
    for (int i = 0; i < 90; ++i) {
        width.target = i < 5 ? 230.0f : 380.0f;
        height.target = i < 5 ? 44.0f : 184.0f;
        width.StepSpring(0.01f, 0.44f, 0.74f);
        height.StepSpring(0.01f, 0.44f, 0.74f);
        g_testNow += 0.01;
        g_testRenderer->Render(state, g_testSettings, island, std::nullopt, 0.0f, width.value, height.value, false, false, g_testNow);
        if (height.value < 184.0f || std::exchange(passed, true)) continue;
        CHECK(g_testRenderer->artTrip_.at > 0.8f && g_testRenderer->artTrip_.at < 0.95f);   // still on its way, like the island
    }
    CHECK(passed && std::fabs(g_testRenderer->artTrip_.at - 1.0f) < 0.005f);
}
// Music that was paused for long closes to the clock. Its cover fades on the way there, and isn't on the clock at all.
void TheCoverFadesIntoTheClock() {
    AppState state;
    state.media.Edit().available = true;
    state.media.Edit().title = L"Song";
    GoToTab(Tab::Media);
    Media::g_ui.idle = true;
    const Activity island = ActivityForKind(IslandKind::Media, {*g_testRenderer, state, g_testSettings, g_testNow});
    SpringValue height;
    height.Reset(36.0f);
    float before = -1.0f, drop = 0.0f, last = 1.0f;
    for (int i = 0; i < 320; ++i) {
        height.target = i < 60 || i >= 200 ? 36.0f : 184.0f;
        height.StepSpring(0.01f, 0.44f, 0.86f);
        g_testNow += 0.01;
        g_testRenderer->Render(state, g_testSettings, island, std::nullopt, 0.0f, 380.0f, height.value, false, false, g_testNow);
        if (i < 200) continue;
        last = g_testRenderer->artOuterAlpha_;
        if (before >= 0.0f) drop = std::max(drop, before - last);
        before = last;
    }
    CHECK(last < 0.01f && drop < 0.2f);   // and never from one picture to the next
    Media::g_ui.idle = false;
    for (int i = 0; i < 60; ++i) g_testNow += 0.01, g_testRenderer->Render(state, g_testSettings, island, std::nullopt, 0.0f, 230.0f, 44.0f, false, false, g_testNow);
    CHECK(g_testRenderer->artOuterAlpha_ > 0.99f);   // and it is back with the music
}
// The clock on the music's pill comes and goes with its setting. The pill, the cover and the clock move together, without a jump
// also when it is changed again half way, an alert comes in between or the island opens.
void TheClockComesToTheMusic() {
    Settings settings = g_testSettings;
    settings.mediaPillClock = false;
    AppState state;
    Media::State& song = state.media.Edit();
    song.available = true, song.title = L"A Song", song.artist = L"Someone", song.endTicks = 2000000000;
    song.songStartedAt = 0.0;
    GoToTab(Tab::Media);
    Media::View& view = g_testRenderer->media_;
    IslandSprings springs;
    bool alert = false, open = false;
    float width = 0.0f, cover = 0.0f, widest = 0.0f, furthest = 0.0f, least = 1e9f;   // the largest steps, and the least room beside the cover
    const auto run = [&](int frames) {
        widest = furthest = 0.0f, least = 1e9f;
        for (int i = 0; i < frames; ++i) {
            const PillContext c{*g_testRenderer, state, settings, g_testNow};
            const Activity main = ActivityForKind(alert ? IslandKind::Notification : IslandKind::Media, c, false, open);
            const std::optional<Activity> side = alert ? std::optional(ActivityForKind(IslandKind::Media, c, true)) : std::nullopt;
            springs.Aim({main.width, main.height}, side, SizeScale(settings));
            springs.Step(0.01f);
            g_testNow += 0.01;
            g_animating = Motion::None;
            g_testRenderer->Render(state, settings, main, springs.Beside(), springs.Side(), springs.Size().width, springs.Size().height, false, false, g_testNow);
            const float w = springs.Size().width / SizeScale(settings), at = view.MeasureMediaPill(settings).sectionWidth;
            if (i > 0) widest = std::max(widest, std::fabs(w - width)), furthest = std::max(furthest, std::fabs(at - cover));
            if (!alert && !open) least = std::min(least, w - at);
            width = w, cover = at;
        }
    };
    const auto still = [&] { return g_animating == Motion::None && !springs.Moving(); };
    run(250);
    const float without = width;
    CHECK(cover == 0.0f && still());
    settings.mediaPillClock = true;
    run(1);
    CHECK(cover < 5.0f);   // it doesn't pop up
    // The cover is as far along as the pill is all the way, a small swing past the end included.
    const float whole = view.MeasureMediaPill(settings).fullWidth, wider = whole + MediaPillLayout::kClockedWidth - MediaPillLayout::kBaseWidth;
    float apart = 0.0f, past = 0.0f;
    for (int i = 0; i < 100; ++i) {
        run(1);
        apart = std::max(apart, std::fabs((width - without) / wider - cover / whole)), past = std::max(past, cover / whole);
    }
    CHECK(apart < 0.05f && past > 1.005f && past < 1.06f);
    if (apart >= 0.05f) std::printf("  %.3f apart, %.3f at most\n", apart, past);
    run(100);
    const float with = width, section = cover;
    CHECK(with > without && section > 40.0f && still());
    CHECK(least > MediaPillLayout::kClockedWidth - 2.0f);   // there is always room for the cover and the waveform
    settings.mediaPillClock = false;
    run(200);
    CHECK(std::fabs(width - without) < 0.1f && cover == 0.0f && widest < 4.0f && furthest < 0.07f * section && still());   // the clock is wider at 11:35 than at 9:05
    // Changed again before it is there.
    for (int i = 0; i < 6; ++i) {
        settings.mediaPillClock = !settings.mediaPillClock;
        run(12);
        CHECK(widest < 6.0f && furthest < 0.09f * section);
    }
    // An alert comes while the clock does: the music beside it has none. When it has gone, the clock is there.
    settings.mediaPillClock = true;
    run(10);
    alert = true;
    state.alerts.Edit().notification = {.active = true, .app = L"Mail", .title = L"Hello", .shownAt = g_testNow, .expiresAt = 1e9};
    run(200);
    CHECK(springs.Beside() && std::fabs(springs.Beside()->width - MediaPillLayout::kBaseWidth * SizeScale(settings)) < 0.5f);
    alert = false;
    run(250);
    CHECK(std::fabs(width - with) < 0.1f && cover == section && still());
    // Turned off while an alert is up: nothing is left of it after that.
    alert = true;
    run(100);
    settings.mediaPillClock = false;
    run(100);
    alert = false;
    run(250);
    CHECK(std::fabs(width - without) < 0.1f && cover == 0.0f && still());
    // The island opens half way, and closes on the pill with its clock.
    settings.mediaPillClock = true;
    run(10);
    open = true;
    run(200);
    open = false;
    run(250);
    CHECK(std::fabs(width - with) < 0.1f && cover == section && still());
    // With lyrics on it, the pill has their width all along.
    settings.mediaPillClock = false, settings.collapsedLyrics = true;
    state.lyrics.Edit() = {.hasData = true, .synced = true, .matchedTitle = L"A Song", .matchedArtist = L"Someone",
                           .lines = Lyrics::LyricsLines(std::vector<Lyrics::LyricsLine>{{0, L"These are the words"}})};
    run(250);
    CHECK(std::fabs(width - Media::kCollapsedLyricsWidth) < 0.1f);
    settings.mediaPillClock = true;
    run(200);
    CHECK(std::fabs(width - MediaLayout::kExpandedWidth) < 0.1f && widest < 6.0f && still());
    // Without animations, it is there at once, and gone once it has faded.
    g_reduceMotion = true;
    settings.mediaPillClock = false;
    run(30);
    CHECK(cover == 0.0f);
    settings.mediaPillClock = true;
    run(2);
    CHECK(cover == section);
    g_reduceMotion = false;
}
// A title can be whole on the pill and too long for the player, or the other way round. It changes over on the way, also
// when it has scrolled a good deal by then.
void ALongTitleTravelsWithoutAJump() {
    const auto fly = [](const wchar_t* name, bool clock, int rest) {
        Settings settings = g_testSettings;
        settings.keepPillTitle = true;
        settings.collapsedLyrics = false;
        settings.mediaPillClock = clock;
        AppState state;
        Media::State& song = state.media.Edit();
        song.available = true;
        song.playing.reported = true;
        song.title = name;
        GoToTab(Tab::Media);
        const PillContext c{*g_testRenderer, state, settings, g_testNow};
        const Activity pill = ActivityForKind(IslandKind::Media, c), open = ActivityForKind(IslandKind::Media, c, false, true);
        const MarqueeLayoutCache& title = g_testRenderer->titles_.marqueeTitleCache_;
        SpringValue width, height;
        width.Reset(pill.width);
        height.Reset(pill.height);
        float offset = 0.0f, scrolls = 0.0f, jump = 0.0f, flip = 0.0f;
        bool seen = false;
        const auto to = [&](const Activity& size, int frames) {
            width.target = size.width, height.target = size.height;
            for (int i = 0; i < frames; ++i) {
                width.StepSpring(0.01f, 0.44f, 0.9f);
                height.StepSpring(0.01f, 0.44f, 0.9f);
                g_testNow += 0.01;
                g_testRenderer->Render(state, settings, size, std::nullopt, 0.0f, width.value, height.value, false, false, g_testNow);
                if (title.text != name) continue;
                const float cycle = title.metrics.widthIncludingTrailingWhitespace + ScrollingText::kMarqueeGap;
                const float by = std::fabs(title.offset - offset);
                if (seen) jump = std::max(jump, std::min(by, std::fabs(cycle - by))), flip = std::max(flip, std::fabs(title.scrolls - scrolls));
                offset = title.offset, scrolls = title.scrolls;
                seen = true;
            }
        };
        to(pill, rest);
        to(open, 100);
        const float inPlayer = title.scrolls;
        to(open, rest);
        to(pill, 100);
        CHECK(jump < 12.0f && flip < 0.12f);
        if (jump >= 12.0f || flip >= 0.12f) std::printf("  %ls, clock %d, after %d: jump %.1f, flip %.2f\n", name, clock, rest, jump, flip);
        return inPlayer;
    };
    // Whole on the pill, cut off in the player; with the clock beside it, too long there and whole in the player.
    for (const int rest : {20, 500, 900}) {
        CHECK(fly(L"A title that is only just too long", false, rest) == 1.0f);
        CHECK(fly(L"A title that nearly fills it", true, rest) == 0.0f);
        CHECK(fly(L"A video whose title is a good deal longer than the pill is wide", false, rest) == 1.0f);
    }
}
// Beside the lyrics, the play buttons sit next to the title. The speaker and the lyrics button stay where they were, so
// the same spot leads back.
void TheLyricsHaveTheirOwnControls() {
    AppState state;
    Media::State& song = state.media.Edit();
    song.available = song.shuffleSupported = song.repeatSupported = true;
    song.title = L"Song";
    song.artist = L"Someone";
    song.sourceAppUserModelId = L"player";
    song.endTicks = 2000000000;
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Media);
    const Activity open = ActivityForKind(IslandKind::Media, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    const auto spot = [&](HitKind kind, int index) -> std::optional<D2D1_POINT_2F> {
        for (const HitRegion& r : std::vector<HitRegion>(g_store.hits.regions)) {
            if (r.kind == kind && r.index == index) return D2D1_POINT_2F{(r.l + r.r) * 0.5f, (r.t + r.b) * 0.5f - g_pillClientRect.top};
        }
        return std::nullopt;
    };
    const auto show = [&](bool lyrics) {
        Media::g_ui.lyricsOpen = lyrics;
        for (int i = 0; i < 90; ++i) Draw(state, open, std::nullopt);
    };
    show(false);
    const auto button = spot(HitKind::LyricsButton, 0), speaker = spot(HitKind::Transport, 5), play = spot(HitKind::Transport, 1);
    CHECK(button && speaker && play && spot(HitKind::Transport, 3) && spot(HitKind::Transport, 4));
    show(true);
    CHECK(!spot(HitKind::Transport, 3) && !spot(HitKind::Transport, 4));
    const auto button2 = spot(HitKind::LyricsButton, 0), speaker2 = spot(HitKind::Transport, 5), play2 = spot(HitKind::Transport, 1);
    // The timeline takes the pointer only when the player lets it be moved.
    CHECK(button2 && speaker2 && play2 && !spot(HitKind::Scrubber, 0));
    state.media.Edit().seekSupported = true;
    for (int i = 0; i < 3; ++i) Draw(state, open, std::nullopt);
    CHECK(spot(HitKind::Scrubber, 0));
    // Without a length there is no timeline, and the buttons move up. One that is only late changes nothing.
    show(false);
    const int64_t ends = std::exchange(state.media.Edit().endTicks, 0);
    for (int i = 0; i < 5; ++i) Draw(state, open, std::nullopt);
    CHECK(std::fabs(spot(HitKind::Transport, 1)->y - play->y) < 0.5f);
    g_testNow += 1.2;
    show(false);
    CHECK(!spot(HitKind::Scrubber, 0) && spot(HitKind::Transport, 1)->y < play->y - 10.0f);
    state.media.Edit().endTicks = ends;
    show(false);
    CHECK(spot(HitKind::Scrubber, 0) && std::fabs(spot(HitKind::Transport, 1)->y - play->y) < 0.5f);
    // An endless one is live, and so doesn't wait.
    state.media.Edit().endTicks = -1;
    show(false);
    CHECK(state.media->IsLive() && !state.media->CanSeek() && !spot(HitKind::Scrubber, 0) && spot(HitKind::Transport, 1)->y < play->y - 10.0f);
    state.media.Edit().endTicks = ends;
    show(false);
    show(true);
    if (button2 && speaker2 && play2) {
        CHECK(std::fabs(button2->x - button->x) < 1.0f && std::fabs(button2->y - button->y) < 8.0f);
        CHECK(std::fabs(speaker2->x - speaker->x) < 1.0f && std::fabs(speaker2->y - speaker->y) < 8.0f);
        CHECK(play2->y < play->y - 80.0f);
    }
    show(false);
    // Pressed on one button and let go on another: neither.
    const auto pixel = [&](int index) -> LPARAM {
        for (const HitRegion& r : std::vector<HitRegion>(g_store.hits.regions)) {
            if (r.kind == HitKind::Transport && r.index == index) return MAKELPARAM(static_cast<int>((r.l + r.r) * 0.5f), static_cast<int>((r.t + r.b) * 0.5f));
        }
        return 0;
    };
    Tools::g_ui.holdClosed = false;
    StateStore::app.media = state.media;
    PublishState();
    const bool shuffled = StateStore::app.media->shuffle.Shown();
    OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, pixel(4));
    OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, pixel(3));
    CHECK(StateStore::app.media->shuffle.Shown() == shuffled);
    OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, pixel(3));
    OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, pixel(3));
    CHECK(StateStore::app.media->shuffle.Shown() != shuffled);
}
// Presses the area of that kind, lets `between` happen, and lets go there.
void ClickOn(HitKind kind, int index, const std::function<void()>& between) {
    const HitRegion* found = RegionOf(g_store.hits.regions, {kind, index});
    CHECK(found);
    if (!found) return;
    const LPARAM at = MAKELPARAM(static_cast<int>((found->l + found->r) * 0.5f), static_cast<int>((found->t + found->b) * 0.5f));
    OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, at);
    between();
    OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, at);
}
// The players can change places while the button is down, before the next frame or after it.
void AClickIsForTheSourceThatShowed() {
    AppState& state = StateStore::app;
    const Part<Media::State> media = state.media;
    const auto before = state.mediaSources;
    state.media.Edit() = {.available = true, .title = L"Song", .artist = L"Someone", .sourceAppUserModelId = L"one", .endTicks = 2000000000};
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Media);
    Media::g_ui.lyricsOpen = false;
    Tools::g_ui.holdClosed = false;
    const Activity open = ActivityForKind(IslandKind::Media, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    const auto show = [&](std::initializer_list<const wchar_t*> ids, bool drawn) {
        auto& sources = state.mediaSources.Edit();
        sources.clear();
        for (const wchar_t* id : ids) sources.push_back({.aumid = id, .name = id});
        PublishState();
        g_store.pointer.hovered = Spot{HitKind::SourceBadge, 0};
        for (int i = 0; drawn && i < 30; ++i) Draw(state, open, std::nullopt);
    };
    const auto picked = [] { return Media::g_mediaSourceChoice.Current().temporary; };
    const auto pick = [&](std::initializer_list<const wchar_t*> then, bool drawn) {
        Media::g_mediaSourceChoice.Set(L"", false);
        show({L"one", L"two", L"three"}, true);
        ClickOn(HitKind::SourceSlot, 1, [&] { show(then, drawn); });
        return picked();
    };
    CHECK(pick({L"one", L"two", L"three"}, true) == L"two");
    CHECK(pick({L"one", L"three", L"two"}, false) == L"two");
    CHECK(pick({L"one", L"three", L"two"}, true).empty());
    CHECK(pick({L"one", L"three"}, false).empty());   // it has closed
    Media::g_mediaSourceChoice.Set(L"", false);
    g_store.pointer.hovered = Spot{};
    state.media = media, state.mediaSources = before;
    PublishState();
}
// The next song, or better lyrics, can come while the button is down. Another line under the pointer by then is still a click.
void AClickIsForTheLyricLineThatShowed() {
    AppState& state = StateStore::app;
    const Part<Media::State> media = state.media;
    const auto before = state.lyrics;
    const auto lyrics = [&](const wchar_t* title, int firstMs) {
        std::vector<Lyrics::LyricsLine> lines;
        for (int i = 0; i < 8; ++i) lines.push_back({.timeMs = firstMs + i * 10000, .text = L"A line"});
        state.lyrics.Edit() = {.hasData = true, .synced = true, .matchedTitle = title, .matchedArtist = L"Someone", .lines = Lyrics::LyricsLines(std::move(lines))};
    };
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Media);
    Tools::g_ui.holdClosed = false;
    const auto sought = [&](const std::function<void()>& between) {
        state.media.Edit() = {.available = true, .title = L"Song", .artist = L"Someone", .sourceAppUserModelId = L"one", .endTicks = 2000000000, .shuffleSupported = true, .seekSupported = true};
        lyrics(L"Song", 0);
        PublishState();
        Media::g_ui.lyricsOpen = true;
        const Activity open = ActivityForKind(IslandKind::Media, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
        for (int i = 0; i < 60; ++i) Draw(state, open, std::nullopt);
        ClickOn(HitKind::LyricLine, 1, [&] { between(), PublishState(); });
        return state.media->positionTicks / 10000000;
    };
    CHECK(sought([] {}) == 10);
    CHECK(sought([&] { lyrics(L"Song", 0); }) == 10);
    CHECK(sought([&] { lyrics(L"Song", 5000); }) == 0);
    CHECK(sought([&] { state.media.Edit().title = L"Next"; }) == 0);
    CHECK(sought([&] { state.media.Edit().title = L"Next", lyrics(L"Next", 0); }) == 0);
    Media::g_ui.lyricsOpen = false;
    state.media = media, state.lyrics = before;
    PublishState();
}
// Files from before the limit was set to 0 are still there.
void TheLyricsCacheCanAlwaysBeCleared() {
    Settings settings = g_testSettings;
    settings.lyricsCacheMaxMB = 0;
    for (const MenuItem& item : Media::MediaMenuItems(settings, true)) {
        if (item.label != L"Lyrics") continue;
        const auto clear = std::ranges::find(item.sub, L"Clear cache", &MenuItem::label);
        CHECK(clear != item.sub.end() && clear->Usable());
        if (clear != item.sub.end()) clear->run();
        CHECK(Lyrics::g_cacheStatus.clear.exchange(false));
        return;
    }
    CHECK(!"there");
}
// The button is there for songs that have lyrics, and the pane never stays open with nothing to show.
void NobodyIsLeftWithoutLyrics() {
    AppState state;
    Media::State& song = state.media.Edit();
    song.available = song.shuffleSupported = true;
    song.artist = L"Someone", song.sourceAppUserModelId = L"player", song.endTicks = 2000000000;
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Media);
    const Settings before = g_testSettings;
    g_testSettings.collapsedLyrics = false;
    const Activity open = ActivityForKind(IslandKind::Media, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    enum Found { Looking, Yes, No };
    const auto play = [&](const wchar_t* title, Found found) {
        state.media.Edit().title = title;
        Lyrics::State& lyrics = state.lyrics.Edit() = {.hasData = found == Yes, .synced = true, .fetching = found == Looking, .matchedTitle = title, .matchedArtist = L"Someone"};
        if (found == Yes) lyrics.lines = Lyrics::LyricsLines(std::vector<Lyrics::LyricsLine>{{0, L"A line"}});
    };
    const auto wait = [&](double seconds) { for (const double until = g_testNow + seconds; g_testNow < until;) Draw(state, open, std::nullopt); };
    const auto button = [&] { return RegionOf(g_store.hits.regions, {HitKind::LyricsButton, 0}) != nullptr; };
    play(L"One", Yes);
    wait(1.0);
    CHECK(button());
    play(L"Two", Looking);                                 // it doesn't come and go with every song
    wait(1.0);
    CHECK(button());
    Media::g_ui.lyricsOpen = true;                         // a new song waits a moment before it is looked up
    wait(1.0);
    state.media.Edit().title = L"Two and a half";
    wait(1.0);
    CHECK(g_testRenderer->media_.lyricsPaneSwap_.cur.what == (ReduceMotion() ? Lyrics::LyricsShows::Message : Lyrics::LyricsShows::Spinner));
    Media::g_ui.lyricsOpen = false;
    wait(1.0);
    play(L"Two", No);
    wait(1.0);
    CHECK(!button());
    play(L"Three", Looking);
    wait(1.0);
    CHECK(!button());
    // Opened from the menu meanwhile, they can be closed again.
    Media::g_ui.lyricsOpen = true;
    wait(1.0);
    CHECK(button());
    Media::g_ui.lyricsOpen = false;
    wait(1.0);
    CHECK(!button());
    // It is looked for all the same, or the button would never be back.
    Lyrics::g_lyricsShownAt = 0.0;
    wait(0.1);
    CHECK(Lyrics::g_lyricsShownAt > 0.0);
    play(L"Three", Yes);
    wait(1.0);
    CHECK(button());

    Media::g_ui.lyricsOpen = true;
    wait(1.0);
    CHECK(Media::g_ui.lyricsOpen);
    play(L"Four", Looking);
    wait(2.0);
    CHECK(Media::g_ui.lyricsOpen);                         // they may be about to come
    play(L"Four", No);
    wait(1.0);
    CHECK(!Media::g_ui.lyricsOpen && !button());
    // An answer that doesn't come.
    play(L"Five", Yes);
    Media::g_ui.lyricsOpen = true;
    wait(1.0);
    play(L"Six", Looking);
    wait(8.0);
    CHECK(Media::g_ui.lyricsOpen);
    wait(5.0);
    CHECK(!Media::g_ui.lyricsOpen);
    // Nor is there one to click on for what isn't music.
    play(L"Seven", Yes);
    state.media.Edit().shuffleSupported = false;
    wait(1.0);
    CHECK(!button());
    // Turned off while they are open, they close as they do with the button, and the button fades.
    state.media.Edit().shuffleSupported = true;
    play(L"Eight", Yes);
    Media::g_ui.lyricsOpen = true;
    wait(2.0);
    const auto mix = [] { return g_testRenderer->media_.lyricsPaneMixLin_.value; };
    CHECK(mix() > 0.99f && button());
    g_testSettings.lyricsButton = false;
    float last = mix();
    for (int i = 0; i < 90; ++i) {
        g_testNow += 1.0 / 60.0;
        g_testRenderer->Render(state, g_testSettings, open, std::nullopt, 0.0f, open.width, open.height, false, false, g_testNow);
        CHECK(last - mix() < 0.25f && !button());
        last = mix();
    }
    CHECK(last < 0.01f && !Media::g_ui.lyricsOpen);
    Media::g_ui.lyricsOpen = false;
    g_testSettings = before;
}
// Better lyrics for the same song: the old ones fade out, and the new ones are at the line that is sung. The same ones once more
// change nothing.
void BetterLyricsTakeOver() {
    AppState state;
    Media::State& song = state.media.Edit();
    song.available = song.shuffleSupported = true;
    song.title = L"Song", song.artist = L"Someone", song.sourceAppUserModelId = L"player", song.endTicks = 2000000000, song.positionTicks = 450000000;
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Media);
    const Activity open = ActivityForKind(IslandKind::Media, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    const auto found = [&](const std::wstring& words, bool synced) {
        std::vector<Lyrics::LyricsLine> lines;
        for (int i = 0; i < 8; ++i) lines.push_back({.timeMs = synced ? i * 10000 : -1, .text = words});
        state.lyrics.Edit() = {.hasData = true, .synced = synced, .matchedTitle = L"Song", .matchedArtist = L"Someone", .lines = Lyrics::LyricsLines(std::move(lines))};
    };
    const auto frames = [&](int count) { for (int i = 0; i < count; ++i) Draw(state, open, std::nullopt); };
    Media::g_ui.lyricsOpen = true;
    const Lyrics::LyricList& list = g_testRenderer->media_.lyricsPane_;
    const Lyrics::LyricsSwap& swap = g_testRenderer->media_.lyricsPaneSwap_;
    const auto shows = [](const Lyrics::LyricList& which, size_t letters) {
        return !which.layouts.empty() && std::ranges::all_of(which.layouts, [&](const auto& line) { return line.second.length == letters; });
    };
    found(L"Old", false);
    frames(90);
    CHECK(shows(list, 3) && list.highlight == -1);
    found(L"Better", true);
    frames(2);
    CHECK(shows(list, 6) && list.highlight == 4 && list.scrollPos == 4.0f);
    CHECK(swap.prev.what == Lyrics::LyricsShows::List && swap.prev.list.plain && shows(swap.prevList, 3));
    frames(90);
    found(L"Other words", true);
    frames(2);
    CHECK(shows(list, 11) && swap.prev.what == Lyrics::LyricsShows::List && shows(swap.prevList, 6));
    frames(90);
    found(L"Other words", true);
    frames(2);
    CHECK(shows(list, 11) && swap.prev.what == Lyrics::LyricsShows::Nothing);
    Media::g_ui.lyricsOpen = false;
    g_store.tabs.mediaViewActive = false;
}
// Lyrics without times stay at the top, and that is where they fade out from when the song changes: not from where the
// ones before had scrolled to.
void PlainLyricsLeaveFromTheTop() {
    AppState state;
    Media::State& song = state.media.Edit();
    song.available = song.shuffleSupported = true;
    song.title = L"Song", song.artist = L"Someone", song.sourceAppUserModelId = L"player", song.endTicks = 2000000000;
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Media);
    const Activity open = ActivityForKind(IslandKind::Media, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    const auto lyrics = [&](const wchar_t* title, bool synced) {
        song.title = title;
        Lyrics::State& found = state.lyrics.Edit();
        found.matchedTitle = title, found.matchedArtist = L"Someone", found.hasData = true, found.synced = synced;
        std::vector<Lyrics::LyricsLine> lines;
        for (int i = 0; i < 8; ++i) lines.push_back({.timeMs = synced ? i * 10000 : -1, .text = L"A line"});
        found.lines = Lyrics::LyricsLines(std::move(lines));
        for (int i = 0; i < 90; ++i) Draw(state, open, std::nullopt);
    };
    Media::g_ui.lyricsOpen = true;
    song.positionTicks = 450000000;
    lyrics(L"Song", true);
    const Lyrics::LyricList& list = g_testRenderer->media_.lyricsPane_;
    CHECK(list.scrollPos > 3.0f);
    lyrics(L"Plain", false);
    CHECK(list.scrollPos == 0.0f && list.highlight == -1);
    song.positionTicks = 0;
    lyrics(L"Song", true);
    CHECK(list.scrollPos == 0.0f && list.highlight == 0);
    // They have no time to go by, so the wheel scrolls them.
    const auto wasOpen = wil::scope_exit([was = std::exchange(g_store.view.open, true)] { g_store.view.open = was; });
    lyrics(L"Plain", false);
    POINT at = {};
    for (const HitRegion& r : g_store.hits.regions) if (r.kind == HitKind::LyricsList) at = {static_cast<LONG>((r.l + r.r) * 0.5f), static_cast<LONG>((r.t + r.b) * 0.5f)};
    CHECK(at.x > 0 && !CursorOver(at.x, at.y, g_testSettings));
    ClientToScreen(g_testWindow, &at);
    const auto turn = [&](int delta) {
        OverlayWndProc(g_testWindow, WM_MOUSEWHEEL, MAKEWPARAM(0, delta), MAKELPARAM(at.x, at.y));
        for (int i = 0; i < 40; ++i) Draw(state, open, std::nullopt);
    };
    g_store.tabs.wheelAt = NowSeconds();   // it only got there by turning the tabs
    turn(-10);
    CHECK(list.scrollPos == 0.0f);
    g_store.tabs.wheelAt = -10.0, g_store.tabs.wheelFrom.reset();
    Sleep(300);
    turn(-120);
    const float one = list.scrollPos;
    CHECK(one > 20.0f && CurrentTab(g_testSettings) == Tab::Media);
    for (int i = 0; i < 20; ++i) turn(-120);
    const float end = list.scrollPos;
    turn(-120);
    CHECK(end > one && list.scrollPos == end && CurrentTab(g_testSettings) == Tab::Media);
    turn(120);
    CHECK(list.scrollPos < end);
    // The island closes and opens again: they are where they were left.
    const float left = list.scrollPos;
    Draw(state, ActivityForKind(IslandKind::Media, {*g_testRenderer, state, g_testSettings, g_testNow}), std::nullopt);
    g_testNow += 2.0;
    for (int i = 0; i < 40; ++i) Draw(state, open, std::nullopt);
    CHECK(left > 20.0f && list.scrollPos == left);
    lyrics(L"Another", false);
    CHECK(list.scrollPos == 0.0f);
    // Those with times go by the song, and the wheel only looks further: a few seconds later they are back. Over the first or
    // the last, it doesn't turn the tabs either.
    song.positionTicks = 0;
    lyrics(L"Song", true);
    for (int i = 0; i < 2; ++i) OverlayWndProc(g_testWindow, WM_MOUSEWHEEL, MAKEWPARAM(0, -120), MAKELPARAM(at.x, at.y));
    for (int i = 0; i < 20; ++i) Draw(state, open, std::nullopt);   // two seconds
    CHECK(Lyrics::g_browse.on && std::fabs(list.scrollPos - 2.0f) < 0.05f && list.highlight == 0 && CurrentTab(g_testSettings) == Tab::Media);
    turn(120), turn(120), turn(120);
    CHECK(list.scrollPos < 0.05f && CurrentTab(g_testSettings) == Tab::Media);
    g_testNow += 4.0;
    turn(-120), turn(-120);
    g_testNow += 3.0;
    for (int i = 0; i < 40; ++i) Draw(state, open, std::nullopt);
    CHECK(!Lyrics::g_browse.on && list.scrollPos < 0.05f);
    lyrics(L"Plain", false);
    CHECK(!Lyrics::g_browse.By(1.0f));   // nothing of them is left for lyrics without times
    Media::g_ui.lyricsOpen = false;
    Draw(state, open, std::nullopt);
}
