// The island with music: the pill, the open island, and the cover and title on their way between the two.

// The small cover sits a little in from the pill's rounded end, with more room beside it than above.
constexpr float kPillCoverPadX = 10.0f, kPillCoverPadY = 8.0f, kPillCoverRadius = 7.0f;
constexpr float kPillCoverSize = Journey::kPillHeight - kPillCoverPadY * 2.0f;

// What the steps below share, for one frame.
struct Renderer::MusicFrame {
    D2D1_RECT_F rect{};
    float height = 0.0f;
    bool beside = false;                        // on the small pill, with room for the cover and the waveform only
    float openAlpha = 0.0f, pillAlpha = 0.0f;   // of the open island's content, and of the pill's
    ComPtr<ID2D1Geometry> mask;                 // the island's shape
    bool onMediaTab = false;
    Media::MediaPillMetrics clock;                     // the pill's clock, if it shows one
    D2D1_RECT_F pillCover{};                    // the cover's place on the pill
    Media::PillText text{};                     // what the pill says
    PlayerFrame player;
};

D2D1_RECT_F Between(const D2D1_RECT_F& a, const D2D1_RECT_F& b, float t) {
    return D2D1::RectF(a.left + (b.left - a.left) * t, a.top + (b.top - a.top) * t, a.right + (b.right - a.right) * t, a.bottom + (b.bottom - a.bottom) * t);
}

void Renderer::DrawMusicIsland(const AppState& state, D2D1_RECT_F rect, const Settings& settings, double now, bool beside) {
    MusicFrame m{.rect = rect, .height = rect.bottom - rect.top, .beside = beside};
    m.openAlpha = Clamp((m.height - MediaLayout::kExpandedMinHeight) / 60.0f, 0.0f, 1.0f);
    m.pillAlpha = Clamp((80.0f - m.height) / 30.0f, 0.0f, 1.0f);
    m.mask = GetShapeGeometry(rect, ContentIslandRadius(m.height));
    hitsEnabled_ = m.height > MediaLayout::kExpandedMinHeight;
    // 0 = normal player, 1 = lyrics pane open (always 0 unless the Lyrics button setting is on).
    m.player.lyricsPaneMix = media_.UpdateLyricsPaneMix(state, settings, m.height);
    PlaceCover(m, settings);
    PlaceTitle(m, state, settings, now);
    DrawOpenMusic(m, state, settings, now);
    DrawClosedMusic(m, state, settings, now);
    DrawTravellingCover(m, state, now);
}

// Where the cover is
//
// One art element that morphs between the collapsed geometry (small circle
// on the left) and the expanded geometry (64px rounded square) as the island
// grows or shrinks, instead of cross-fading two different shapes.
// artMorph: 0 = collapsed pill, 1 = in its place in the player (see Journey). Once the expanded layer is opaque it
// draws the cover itself, wherever it is on its way.
void Renderer::PlaceCover(MusicFrame& m, const Settings& settings) {
    // It only travels on the Media tab.
    m.onMediaTab = CurrentTab(settings) == Tab::Media;
    m.player.artMorph = artTrip_.To(m.height, m.onMediaTab);
    m.player.drawsCover = artTrip_.grown;

    // The source badge fades in as the cover lands.
    if (m.player.drawsCover && m.player.artMorph > 0.9f) {
        cover_.artBadgeAlpha_.Ramp(1.0f, 0.20f);
    } else {
        cover_.artBadgeAlpha_ = 0.0f;
    }
    // Without the clock its section is 0 wide. Beside an alert there is only room for the cover and the waveform.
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
    // A small rounded square, in the pill too.
    const float cardRadius = 12.0f + (6.0f - 12.0f) * m.player.lyricsPaneMix;
    m.player.expandedArtRadius = kPillCoverRadius + (cardRadius - kPillCoverRadius) * m.player.artMorph;
}

// Where the title is on the pill, or was before it opened. The pill counts at its own size, however far it has grown.
void Renderer::PlaceTitle(MusicFrame& m, const AppState& state, const Settings& settings, double now) {
    m.text = m.beside ? Media::PillText::None : media_.PillTextAt(state, settings, now);
    if (!m.onMediaTab || !textFormat_) return;
    TitleTrip& title = m.player.title;
    const bool comes = m.text == Media::PillText::Title && !Media::g_ui.idle && !islandHiding_;
    if (m.player.artMorph > 0.001f && !(m.player.drawsCover && m.player.artMorph == 1.0f)) titleTrips_.To(comes ? 1.0f : 0.0f, 0.20f);
    else titleTrips_ = comes ? 1.0f : 0.0f;
    const float room = media_.PillTextRoom(settings), length = media_.PillTitleLength(state, settings);
    const float wide = std::min(m.rect.right - m.rect.left, 1.03f * media_.PillWidth(state, settings, now));
    const float mid = (m.pillCover.right + 10.0f + m.rect.left + wide - 52.0f) * 0.5f;
    const float line = textFormat_->GetFontSize() * 1.33f;
    title.by = m.player.artMorph > 0.001f ? Clamp(titleTrips_, 0.0f, 1.0f) : 0.0f;
    title.at = m.player.artMorph;
    title.length = length;
    title.left = mid - std::min(length, room) * 0.5f;
    title.right = length > room ? mid + room * 0.5f : title.left + length + 4.0f;
    title.top = m.rect.top + (std::min(m.height, 1.03f * Journey::kPillHeight) - line) * 0.5f;
    title.opacity = state.media->playing.Shown() ? 0.90f : 0.45f;
}

void Renderer::DrawOpenMusic(const MusicFrame& m, const AppState& state, const Settings& settings, double now) {
    if (m.openAlpha <= 0.01f || !m.mask) return;
    ID2D1Layer* layer = AcquireLayer();
    if (!layer) return;
    const bool expandedClip = PushContentClip(m.rect, m.mask.Get(), m.openAlpha, layer);
    hitsEnabled_ = hitsEnabled_ && m.openAlpha > 0.5f;

    const std::vector<Tab> activeTabs = TabList(settings);

    // Same settings object as the list above, so the index can't be
    // normalised against a tab set that no longer matches.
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

    // Music idle: the pill turns into the clock strip, cross-fading in place.
    const float idle = SmoothStep01(idleMix_.Ramp(Media::g_ui.idle ? 1.0f : 0.0f, 0.30f));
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

// All but the cover, which DrawTravellingCover draws.
void Renderer::DrawMusicPill(const MusicFrame& m, const AppState& state, const Settings& settings, double now) {
    const float cy = (m.rect.top + m.rect.bottom) * 0.5f;

    D2D1_RECT_F waveRect = D2D1::RectF(m.rect.right - 42.0f, cy - 10.0f,
                                       m.rect.right - 14.0f, cy + 10.0f);
    wave_.Draw(state.media->playing.Shown(), cover_.Colours(), waveRect, true);

    const float ringLeft = waveRect.left;

    // The title or the lyrics between the cover and the waveform. It is laid out for all the room there can be,
    // so it stays put while the pill grows and shrinks around it, and fades with the room it has.
    if (settings.collapsedLyrics) Lyrics::LyricsOnScreen(state, now);
    const float shown = pillText_.To(m.text != Media::PillText::None ? 1.0f : 0.0f, m.text != Media::PillText::None ? 0.35f : 0.22f);
    if (m.text != Media::PillText::None) pillSaysTitle_ = m.text == Media::PillText::Title;   // what leaves stays what it was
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

    // Clock + divider on the left, same face, size and time format as the
    // idle strip. On hover the collapsed layer fades out and the normal
    // player shows.
    if (m.clock.sectionWidth > 0.0f) {
        SYSTEMTIME local = {};
        GetLocalTime(&local);
        const std::wstring clockText = CollapsedTime(local, settings);
        // It comes in from the left behind the cover that makes way for it, and is seen once there is room for it.
        const float seen = SmoothStep01(m.clock.shown * 2.0f - 1.0f), clockLeft = m.rect.left + MediaPillLayout::kClockPadLeft - 0.35f * (m.clock.fullWidth - m.clock.sectionWidth);
        IslandUI::PillText(IslandUiFor(settings, 1.0f), clockText, D2D1::RectF(clockLeft, m.rect.top, clockLeft + m.clock.clockWidth, m.rect.bottom),
                           SystemColor::A(SystemColor::kLabel, 0.96f * seen));

        if (ID2D1SolidColorBrush* divider =
                AcquireBrush(SystemColor::A(SystemColor::kSeparator, seen))) {
            const float divX = clockLeft + m.clock.clockWidth + MediaPillLayout::kSlotGap;
            const float divW = MediaPillLayout::kDividerWidth, divH = Journey::kPillHeight * 0.5f - MediaPillLayout::kDividerInsetY;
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
// Drawn once, outside both cross-fading layers, at full opacity, so the cover
// morphs smoothly in position, size and corner radius while the island
// resizes. Once the expanded layer is opaque it takes over (see drawsCover).
// Alpha is eased so switching tabs can't make it pop in.
void Renderer::DrawTravellingCover(const MusicFrame& m, const AppState& state, double now) {
    // While the pill is the clock there is no cover on it: on its way there or back it fades with the way.
    const float clock = SmoothStep01(idleMix_);
    const float targetAlpha = m.onMediaTab ? 1.0f - clock * (1.0f - SmoothStep01(m.player.artMorph)) : m.pillAlpha * (1.0f - clock);

    // Off the Media tab the art has no business following a slow ease; it
    // fades exactly with the collapsed pill's contents.
    if (m.player.drawsCover || !m.onMediaTab) {
        artOuterAlpha_ = targetAlpha;
    } else {
        artOuterAlpha_.To(targetAlpha, 0.18f);
    }

    // While the island is hiding, the art follows the pill: it shrinks
    // toward the pill's centre and fades, instead of staying 32px and
    // sticking out until the window stops painting.
    float hideS = 1.0f;
    if (islandHiding_) {
        const float needW = m.clock.sectionWidth + kPillCoverPadX * 2.0f + kPillCoverSize;
        const float curW = m.rect.right - m.rect.left;
        hideS = SmoothStep01(std::min(m.height / Journey::kPillHeight, curW / needW));
    }
    // On the Media tab the cover grows into its place in the player. On any other tab it stays small, in the middle of
    // the pill's height like all else on it, however tall the pill still is.
    const float cy = (m.rect.top + m.rect.bottom) * 0.5f;
    D2D1_RECT_F artBaseRect = m.onMediaTab ? m.player.expandedArtRect
                                           : D2D1::RectF(m.pillCover.left, cy - kPillCoverSize * 0.5f, m.pillCover.right, cy + kPillCoverSize * 0.5f);
    float artBaseRadius = m.onMediaTab ? m.player.expandedArtRadius : kPillCoverRadius;
    // Paused, the cover shrinks and darkens. The same spring drives the collapsed cover, the morph and the
    // expanded card, so a pause or play mid-expand carries straight through the handover.
    {
        const float target = state.media->playing.Shown() ? 1.0f : cover_.kArtPausedScale;
        const bool growing = target > cover_.artPause_.value;
        cover_.artPause_.To(target, growing ? 0.42f : 0.50f, growing ? 0.68f : 0.92f, 0.0005f);
    }
    const float pauseScale = cover_.artPause_.value;
    const float morphForDim = m.onMediaTab ? m.player.artMorph : 0.0f;
    {
        const float s = pauseScale;
        const float acx = (artBaseRect.left + artBaseRect.right) * 0.5f;
        const float acy = (artBaseRect.top + artBaseRect.bottom) * 0.5f;
        const float hw = (artBaseRect.right - artBaseRect.left) * 0.5f * s;
        const float hh = (artBaseRect.bottom - artBaseRect.top) * 0.5f * s;
        artBaseRect = D2D1::RectF(acx - hw, acy - hh, acx + hw, acy + hh);
        artBaseRadius *= s;
    }

    D2D1_RECT_F artDrawRect = artBaseRect;
    float artDrawRadius = artBaseRadius;
    if (hideS < 1.0f) {
        const float pcx = (m.rect.left + m.rect.right) * 0.5f;
        const float pcy = (m.rect.top + m.rect.bottom) * 0.5f;
        const float acx = (artBaseRect.left + artBaseRect.right) * 0.5f;
        const float acy = (artBaseRect.top + artBaseRect.bottom) * 0.5f;
        const float ncx = pcx + (acx - pcx) * hideS;
        const float ncy = pcy + (acy - pcy) * hideS;
        const float hw = (artBaseRect.right - artBaseRect.left) * 0.5f * hideS;
        const float hh = (artBaseRect.bottom - artBaseRect.top) * 0.5f * hideS;
        artDrawRect = D2D1::RectF(ncx - hw, ncy - hh, ncx + hw, ncy + hh);
        artDrawRadius = artBaseRadius * hideS;
    }
    const float artAlphaEff = artOuterAlpha_ * hideS;

    if (!m.player.drawsCover && artAlphaEff > 0.01f) {
        // Clipped to the island's silhouette, so the cover can never poke
        // past the pill's rounded ends while the island grows or shrinks.
        // At rest and opaque the cover sits well inside the pill, so it needs neither.
        const bool artNeedsLayer = artAlphaEff < 0.99f || (m.mask && islandResizing_);
        ID2D1Layer* artLayer = artNeedsLayer ? AcquireLayer() : nullptr;
        if (artLayer) {
            // Bounded to the cover, so the layer surface is cover-sized, not stage-sized.
            target_->PushLayer(
                D2D1::LayerParameters(artDrawRect, m.mask.Get(),
                                      D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(),
                                      Clamp(artAlphaEff, 0.0f, 1.0f), nullptr,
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
