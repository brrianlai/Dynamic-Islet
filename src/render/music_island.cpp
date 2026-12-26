// The island with music: the pill, the open island, and what moves between the two.

// More room beside the cover than above, for the pill's rounded end.
constexpr float kPillCoverPadX = 10.0f, kPillCoverPadY = 8.0f, kPillCoverRadius = 7.0f;
constexpr float kPillCoverSize = kPillHeight - kPillCoverPadY * 2.0f;

// What the steps below share, for one frame.
struct Renderer::MusicFrame {
    D2D1_RECT_F rect{};
    float height = 0.0f;
    bool beside = false;                        // on the small pill, with only the cover and the waveform
    float openAlpha = 0.0f, pillAlpha = 0.0f;   // of the open island's content, and of the pill's
    ComPtr<ID2D1Geometry> mask;
    bool onMediaTab = false;
    Media::MediaPillMetrics clock;                     // if it shows one
    D2D1_RECT_F pillCover{};
    Media::PillText text{};
    PlayerFrame player;
};

void Renderer::DrawMusicIsland(const AppState& state, D2D1_RECT_F rect, const Settings& settings, double now, bool beside) {
    MusicFrame m{.rect = rect, .height = rect.bottom - rect.top, .beside = beside};
    m.openAlpha = std::clamp((m.height - MediaLayout::kExpandedMinHeight) / 60.0f, 0.0f, 1.0f);
    m.pillAlpha = std::clamp((80.0f - m.height) / 30.0f, 0.0f, 1.0f);
    m.mask = GetShapeGeometry(rect, ContentIslandRadius(m.height));
    hitsEnabled_ = m.height > MediaLayout::kExpandedMinHeight;
    // 0 = normal player, 1 = lyrics pane open.
    m.player.lyricsPaneMix = media_.UpdateLyricsPaneMix(state, settings, m.height);
    PlaceCover(m, settings);
    PlaceTitle(m, state, settings, now);
    DrawOpenMusic(m, state, settings, now);
    DrawClosedMusic(m, state, settings, now);
    DrawTravelingCover(m, state, now);
}

// One cover that morphs between the small one on the pill and the large one in the player as the island grows or
// shrinks. artMorph: 0 = collapsed pill, 1 = in its place in the player (see Journey). Once the expanded layer is
// opaque, it draws the cover itself.
void Renderer::PlaceCover(MusicFrame& m, const Settings& settings) {
    // It only travels on the Media tab.
    m.onMediaTab = CurrentTab(settings) == Tab::Media;
    m.player.artMorph = artTrip_.To(m.height, m.onMediaTab);
    m.player.drawsCover = artTrip_.grown;

    // The source badge fades in as the cover lands.
    if (m.player.drawsCover && m.player.artMorph > 0.9f) {
        cover_.artBadgeAlpha_.Ramp(1.0f, Fades::kIn.sec);
    } else {
        cover_.artBadgeAlpha_ = 0.0f;
    }
    // Beside an alert, there is only room for the cover and the waveform.
    if (!m.beside && idleTextFormat_) m.clock = media_.MeasureMediaPill(settings);
    const D2D1_RECT_F& rect = m.rect;
    const float left = rect.left + m.clock.sectionWidth + kPillCoverPadX, top = rect.top + kPillCoverPadY;
    m.pillCover = D2D1::RectF(left, top, left + kPillCoverSize, top + kPillCoverSize);
    const D2D1_RECT_F normalArtRect = D2D1::RectF(
        rect.left + MediaLayout::kArtInsetX, rect.top + MediaLayout::kArtInsetY,
        rect.left + MediaLayout::kArtInsetX + MediaLayout::kArtSize,
        rect.top + MediaLayout::kArtInsetY + MediaLayout::kArtSize);
    const D2D1_RECT_F lyricsPaneArtRect = D2D1::RectF(
        rect.left + LyricsPaneLayout::kArtLeft, rect.top + LyricsPaneLayout::kArtTop,
        rect.left + LyricsPaneLayout::kArtLeft + LyricsPaneLayout::kArtSize,
        rect.top + LyricsPaneLayout::kArtTop + LyricsPaneLayout::kArtSize);
    const D2D1_RECT_F cardCover = Between(normalArtRect, lyricsPaneArtRect, m.player.lyricsPaneMix);
    m.player.expandedArtRect = Between(m.pillCover, cardCover, m.player.artMorph);
    const float cardRadius = 12.0f + (6.0f - 12.0f) * m.player.lyricsPaneMix;
    m.player.expandedArtRadius = kPillCoverRadius + (cardRadius - kPillCoverRadius) * m.player.artMorph;
}

// Where the title is on the pill, or was before it opened, for the pill's own size.
void Renderer::PlaceTitle(MusicFrame& m, const AppState& state, const Settings& settings, double now) {
    m.text = m.beside ? Media::PillText::None : media_.PillTextAt(state, settings, now);
    if (!m.onMediaTab || !textFormat_) return;
    TitleTrip& title = m.player.title;
    const bool comes = m.text == Media::PillText::Title && !Media::g_ui.idle;
    if (m.player.artMorph > 0.001f && !(m.player.drawsCover && m.player.artMorph == 1.0f)) titleTrips_.To(comes ? 1.0f : 0.0f, Springs::kQuick);
    else titleTrips_ = comes ? 1.0f : 0.0f;
    const float room = media_.PillTextRoom(settings), length = media_.PillTitleLength(state, settings);
    const float wide = std::min(m.rect.right - m.rect.left, 1.03f * media_.PillWidth(state, settings, now));
    const float mid = (m.pillCover.right + 10.0f + m.rect.left + wide - MediaPillLayout::kTextRight) * 0.5f;
    const float line = textFormat_->GetFontSize() * 1.33f;
    title.by = m.player.artMorph > 0.001f ? std::clamp<float>(titleTrips_, 0.0f, 1.0f) : 0.0f;
    title.at = m.player.artMorph;
    title.length = length;
    title.left = mid - std::min(length, room) * 0.5f;
    title.right = length > room ? mid + room * 0.5f : title.left + length + 4.0f;
    title.top = m.rect.top + (std::min(m.height, 1.03f * kPillHeight) - line) * 0.5f;
    title.opacity = state.media->playing.Shown() ? 0.90f : 0.45f;
}

void Renderer::DrawOpenMusic(const MusicFrame& m, const AppState& state, const Settings& settings, double now) {
    if (m.openAlpha <= 0.01f || !m.mask) return;
    ID2D1Layer* layer = AcquireLayer();
    if (!layer) return;
    const bool expandedClip = PushContentClip(m.rect, m.mask.Get(), m.openAlpha, layer);
    hitsEnabled_ = hitsEnabled_ && m.openAlpha > 0.5f;

    const std::vector<Tab> activeTabs = TabList(settings);

    // The same settings as above, so the index always fits the tab list.
    int maxTabs = static_cast<int>(activeTabs.size());
    int tabIdx = CurrentTabIndex(settings);
    if (tabIdx >= maxTabs) tabIdx = maxTabs - 1;

    const PillContext context{*this, state, settings, now, &m.player};
    if (m.onMediaTab) lastPlayer_ = {state, m.player};
    // The player follows the pill itself, since its cover grows out of the small one.
    const D2D1_RECT_F card = CardRect(m.rect);
    const TextCache::Ahead rest({tabsAhead_});
    auto drawTabContent = [&](Tab tab) { DrawTab(tab, context, tab == Tab::Media ? m.rect : card); };

    tabs_.Draw(tabIdx, activeTabs, card, drawTabContent);
    tabs_.DrawDots(card, maxTabs, TabStrip::HidesDots(settings), now);

    PopContentClip(expandedClip);
    hitsEnabled_ = true;
}

// SettleClosedTab picks the tab the island opens on.
void Renderer::DrawClosedMusic(const MusicFrame& m, const AppState& state, const Settings& settings, double now) {
    if (m.pillAlpha <= 0.01f || !m.mask) return;
    ID2D1Layer* layer = AcquireLayer();
    if (!layer) return;
    tabs_.Reset();
    const bool collapsedClip = PushContentClip(m.rect, m.mask.Get(), m.pillAlpha, layer);

    // Music idle: the pill fades into the clock strip.
    const float idle = SmoothStep01(idleMix_.Ramp(Media::g_ui.idle ? 1.0f : 0.0f, Fades::kSlowIn.sec));
    if (idle > 0.01f) {
        const Fade fade(*this, idle);
        idle_.Draw(state, m.rect, settings, now);
    }
    if (idle < 0.99f) {
        const Fade fade(*this, 1.0f - idle);
        DrawMusicPill(m, state, settings, now);
    }
    PopContentClip(collapsedClip);
}

// All but the cover, which DrawTravelingCover draws.
void Renderer::DrawMusicPill(const MusicFrame& m, const AppState& state, const Settings& settings, double now) {
    const float cy = (m.rect.top + m.rect.bottom) * 0.5f;

    D2D1_RECT_F waveRect = D2D1::RectF(m.rect.right - 42.0f, cy - 10.0f,
                                       m.rect.right - 14.0f, cy + 10.0f);
    wave_.Draw(state.media->playing.Shown(), cover_.Colors(), waveRect, true);

    const float ringLeft = waveRect.left;

    // The title or the lyrics. Laid out for all the room there can be, so it stays put while the pill changes size, and
    // fades with the room it has.
    if (settings.collapsedLyrics) Lyrics::LyricsOnScreen(state, now);
    const float shown = pillText_.To(m.text != Media::PillText::None ? 1.0f : 0.0f, m.text != Media::PillText::None ? Springs::kChange : Springs::kQuick);
    if (m.text != Media::PillText::None) pillSaysTitle_ = m.text == Media::PillText::Title;   // kept while it fades out
    const float left = m.pillCover.right + 10.0f, right = ringLeft - 10.0f;
    const float room = media_.PillTextRoom(settings);
    const float need = m.text == Media::PillText::Lyrics ? room : std::min(room, media_.PillTitleLength(state, settings));
    const float alpha = shown * (1.0f - m.player.title.by) * SmoothStep01(((right - left) / std::max(1.0f, need) - 0.35f) / 0.6f);
    if (alpha > 0.01f) {
        const float mid = (left + right) * 0.5f;
        target_->PushAxisAlignedClip(D2D1::RectF(left, m.rect.top, right, m.rect.bottom), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        media_.DrawCollapsedLyrics(state, D2D1::RectF(mid - room * 0.5f, m.rect.top + 4.0f, mid + room * 0.5f, m.rect.bottom - 4.0f),
                                   now, alpha, settings.karaokeLyrics, pillSaysTitle_);
        target_->PopAxisAlignedClip();
    }

    // The same face, size, and time format as the idle strip.
    if (m.clock.sectionWidth > 0.0f) {
        const std::wstring clockText = CollapsedTime(LocalTimeNow(), settings);
        // It comes in from the left, once there is room for it.
        constexpr float kWithItsRoom = 0.11f;   // about as long as the room for it takes
        const float seen = media_.pillClock_.Seen(SmoothStep01(m.clock.shown * 2.0f - 1.0f), kWithItsRoom), clockLeft = m.rect.left + MediaPillLayout::kClockPadLeft - 0.35f * (m.clock.fullWidth - m.clock.sectionWidth);
        IslandUI::PillText(IslandUiFor(settings, 1.0f), clockText, D2D1::RectF(clockLeft, m.rect.top, clockLeft + m.clock.clockWidth, m.rect.bottom),
                           SystemColor::A(SystemColor::kLabel, 0.96f * seen), settings.secondsCollapsed);

        if (ID2D1SolidColorBrush* divider =
                AcquireBrush(SystemColor::A(SystemColor::kSeparator, seen))) {
            const float divX = clockLeft + m.clock.clockWidth + MediaPillLayout::kSlotGap;
            const float divW = MediaPillLayout::kDividerWidth, divH = kPillHeight * 0.5f - MediaPillLayout::kDividerInsetY;
            target_->FillRoundedRectangle(
                D2D1::RoundedRect(D2D1::RectF(divX, cy - divH,
                                              divX + divW, cy + divH),
                                  divW * 0.5f, divW * 0.5f),
                divider);
        }
    }
}

// The cover, while the player doesn't draw it
//
// Outside both cross-fading layers, so it can morph at full opacity while the island resizes. Once the expanded layer
// is opaque, that takes over (see drawsCover). Alpha is eased so switching tabs can't make it pop in.
void Renderer::DrawTravelingCover(const MusicFrame& m, const AppState& state, double now) {
    // While the pill is the clock, it has no cover: it fades on the way there and back.
    const float clock = SmoothStep01(idleMix_);
    const float targetAlpha = m.onMediaTab ? 1.0f - clock * (1.0f - SmoothStep01(m.player.artMorph)) : m.pillAlpha * (1.0f - clock);

    // Off the Media tab, it fades with the collapsed pill's contents.
    if (m.player.drawsCover || !m.onMediaTab) {
        artOuterAlpha_ = targetAlpha;
    } else {
        artOuterAlpha_.To(targetAlpha, Springs::kQuick);
    }

    // On the Media tab, the cover grows into its place in the player. On any other tab, it stays small, in the middle
    // of the pill's height.
    const float cy = (m.rect.top + m.rect.bottom) * 0.5f;
    const D2D1_RECT_F artBaseRect = m.onMediaTab ? m.player.expandedArtRect
                                           : D2D1::RectF(m.pillCover.left, cy - kPillCoverSize * 0.5f, m.pillCover.right, cy + kPillCoverSize * 0.5f);
    const float artBaseRadius = m.onMediaTab ? m.player.expandedArtRadius : kPillCoverRadius;
    // Paused, the cover shrinks and darkens. One spring for the pill, the morph, and the player.
    {
        const float target = state.media->playing.Shown() ? 1.0f : cover_.kArtPausedScale;
        const bool growing = target > cover_.artPause_.value;
        cover_.artPause_.To(target, growing ? Springs::kCover : Spring{0.50f, 0.92f}, 0.0005f);
    }
    const float pauseScale = cover_.artPause_.value;
    const float morphForDim = m.onMediaTab ? m.player.artMorph : 0.0f;
    const D2D1_RECT_F artDrawRect = Box(artBaseRect).Scaled(pauseScale);
    const float artDrawRadius = artBaseRadius * pauseScale;
    const float artAlphaEff = artOuterAlpha_;

    if (!m.player.drawsCover && artAlphaEff > 0.01f) {
        // Clipped to the island's shape while that grows or shrinks. At rest, the cover sits well inside, so it needs
        // no clip.
        const bool artNeedsLayer = artAlphaEff < 0.99f || (m.mask && islandResizing_);
        ID2D1Layer* artLayer = artNeedsLayer ? AcquireLayer() : nullptr;
        if (artLayer) {
            // Bounded to the cover, so the layer surface is cover-sized, not stage-sized.
            target_->PushLayer(
                D2D1::LayerParameters(artDrawRect, m.mask.Get(),
                                      D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(),
                                      std::clamp(artAlphaEff, 0.0f, 1.0f), nullptr,
                                      D2D1_LAYER_OPTIONS_NONE),
                artLayer);
        }
        cover_.DrawAlbumArt(*state.media, artDrawRect, now, artDrawRadius);
        if (const float dim = cover_.PausedArtDim(pauseScale, morphForDim); dim > 0.005f) {
            FillRound(artDrawRect, artDrawRadius, IslandUI::Black(dim));
        }
        if (artLayer) {
            target_->PopLayer();
        }
    }
    if (!m.player.drawsCover && m.player.title.by > 0.0f) {
        media_.DrawSongText(state, m.rect, now, m.player.lyricsPaneMix, 0.0f, m.player.title, false, true);
    }
}
