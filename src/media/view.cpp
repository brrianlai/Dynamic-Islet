// The media player: collapsed pill, expanded card, and the switch between player and lyrics.
namespace Media {

class View : public Lyrics::View {
   public:
    explicit View(RenderCore& core) : Lyrics::View(core) {}
    // On another song or source, the old times fade out as the new ones come in, with the title.
    struct Times { std::wstring elapsed, left; };

    // The collapsed pill, with the optional clock, in content space. Measured with the widest digits, so the width does
    // not wobble.
    MediaPillMetrics MeasureMediaPill(const Settings& settings) {
        MediaPillMetrics metrics{.shown = ClockShown(settings)};
        if (metrics.shown <= 0.0f && !settings.mediaPillClock) return metrics;

        const ClockRoom goal = RoomForClock(settings);
        metrics.clockWidth = Stepped(pillTime_.room) ? pillTime_.room.value : goal.time;
        metrics.fullWidth = goal.all;
        metrics.wideNow = Stepped(pillWide_) ? pillWide_.value : goal.all;
        metrics.sectionWidth = metrics.wideNow * metrics.shown;
        return metrics;
    }
    struct ClockRoom { float time, all; };   // the time alone, and with what goes around it and the divider
    ClockRoom RoomForClock(const Settings& settings) {
        core_.EnsureTextFormats(settings);
        const std::wstring widest = WidestDigitForm(CollapsedTime(LocalTimeNow(), settings));
        const float time = core_.MeasureTextWidthCached(widest, core_.idleTextFormat_.Get(), core_.widths_.clock, settings.secondsCollapsed);
        const float all = MediaPillLayout::kClockPadLeft + time + MediaPillLayout::kSlotGap + MediaPillLayout::kDividerWidth;
        return {time, std::ceil(all / MediaPillLayout::kWidthQuantum) * MediaPillLayout::kWidthQuantum};
    }
    // Once a frame. All that is measured and drawn in it goes by the same value.
    void StepClock(const Settings& settings) {
        const bool comes = pillClock_.room.value <= 0.0f;
        if (pillClock_.Room(settings.mediaPillClock) <= 0.0f) return;
        // Another format: the time fades, and all that is after it glides to its new place.
        const ClockRoom goal = RoomForClock(settings);
        const std::wstring time = CollapsedTime(LocalTimeNow(), settings);
        if (comes) {
            pillTime_.Rest(goal.time);
            pillTime_.text = time;
            pillWide_ = goal.all;
        }
        pillTime_.Tell(time, settings.secondsCollapsed, g_frame.now);
        pillTime_.room.To(goal.time, Springs::kSlide, 0.05f);
        pillWide_.To(goal.all, Springs::kSlide, 0.05f);
    }
    static bool Stepped(const Animated& value) { return value.seen.frame != 0 && value.seen.frame + 1 >= g_frame.number; }
    float ClockShown(const Settings& settings) const {
        return Stepped(pillClock_.room) ? std::max(0.0f, pillClock_.room.value) : settings.mediaPillClock ? 1.0f : 0.0f;
    }

    // For a title or a line of the lyrics.
    float PillTextRoom(const Settings& settings) {
        const MediaPillMetrics clock = MeasureMediaPill(settings);
        return RoomWith(clock.wideNow, clock.shown);
    }
    // `clock`: its width, and `much`: how much of it there is, 0..1.
    static float RoomWith(float clock, float much) {
        return std::lerp(kCollapsedLyricsWidth, MediaLayout::kExpandedWidth - clock, much) - MediaPillLayout::kTextLeft - MediaPillLayout::kTextRight;
    }
    float PillTitleLength(const AppState& state, const Settings& settings) {
        core_.EnsureTextFormats(settings);
        return core_.MeasureTextWidthCached(state.media->title, core_.textFormat_.Get(), core_.widths_.title);
    }
    PillText PillTextAt(const AppState& state, const Settings& settings, double now) {
        const float overflow = PillTitleLength(state, settings) - PillTextRoom(settings);
        if (const double ends = PillTitleEnds(state, settings, overflow); now < ends) DrawAgainAt(ends);
        return PillTextNow(state, settings, overflow, now);
    }

    // As wide as the title needs. Lyrics take all the room, already while the title of a song that may have them is up.
    // With the clock, that is the open island's width, so opening only grows it downward.
    float PillWidth(const AppState& state, const Settings& settings, double now) {
        const PillText text = PillTextAt(state, settings, now);
        const MediaPillMetrics clock = MeasureMediaPill(settings);
        // The pill goes ahead when the clock comes, and waits when it goes, so the cover never pushes the title out.
        const float much = settings.mediaPillClock && clock.fullWidth > 0.0f ? 1.0f : clock.shown > 0.0f ? pillClock_.Takes() : 0.0f, room = RoomWith(clock.fullWidth, much);
        const bool lyrics = text == PillText::Lyrics ||
                            (text == PillText::Title && settings.collapsedLyrics &&
                             (Lyrics::HasSyncedLyrics(state) || (state.media->FromMusicPlayer() && !settings.keepPillTitle)));
        const float width = text == PillText::None ? 0.0f : lyrics ? room : std::min(std::ceil(PillTitleLength(state, settings)) + 2.0f, room);
        const float words = MediaPillLayout::kTextLeft + width + MediaPillLayout::kTextRight;
        const float without = text == PillText::None ? MediaPillLayout::kBaseWidth : std::max(MediaPillLayout::kBaseWidth, words);
        return std::lerp(without, clock.fullWidth + (text == PillText::None ? MediaPillLayout::kClockedWidth : words), much);
    }

    // 0 the player .. 1 the lyrics pane. With the setting off, the pane closes, and stays closed.
    float UpdateLyricsPaneMix(const AppState& state, const Settings& settings, float height) {
        // Back to the player for a browser, a song without lyrics, or when nothing was found for long. LRCLIB can take
        // minutes not to answer.
        if (g_ui.lyricsOpen) {
            const double now = g_frame.now;
            const bool waits = height >= 52.0f && !Lyrics::HasLyrics(state);
            if (!waits) lyricsAwaited_.reset();
            else if (!lyricsAwaited_ || lyricsAwaited_->title != state.media->title) lyricsAwaited_ = {state.media->title, now};
            const bool tooLong = lyricsAwaited_ && now - lyricsAwaited_->since >= kLyricsPatience;
            if (lyricsAwaited_) DrawAgainAt(lyricsAwaited_->since + kLyricsPatience);
            if (!state.media->FromMusicPlayer() || Lyrics::NoLyricsFor(state) || tooLong) g_ui.lyricsOpen = false;
        }
        if (!settings.lyricsButton) g_ui.lyricsOpen = false;
        if (!g_ui.lyricsOpen) lyricsAwaited_.reset();

        const float target = g_ui.lyricsOpen ? 1.0f : 0.0f;

        // Collapsed: keep the choice, so the next expand opens straight into the same view.
        if (height < 52.0f) {
            lyricsPaneMixLin_ = target;
            lyricsPaneMixLin_.Forget();
            return target;
        }

        // The cross-fade, the cover, and the controls all follow this one value.
        return std::clamp(lyricsPaneMixLin_.To(target, Springs::kOpen), 0.0f, 1.0f);
    }

    // One round slot per source, the shown one on a soft circle. `left` is the row's left edge, `cy` its center line.
    void DrawSourceDock(const AppState& state, float left, float cy, bool clickable) {
        const int liveIdx = ActiveMediaSourceIndex(state);
        const DockSlots slots = ComputeDockSlots(static_cast<int>(state.mediaSources->size()), liveIdx);
        if (slots.count < 2) return;
        const auto slotCenter = [&](float slot) { return D2D1::Point2F(left + MediaLayout::DockSlotCenter(slot), cy); };
        if (clickable) {
            // Click areas tile the row, with boundaries in the middle of the gaps.
            constexpr float kHalfW = (MediaLayout::kDockSlot + MediaLayout::kDockGap) * 0.5f;
            constexpr float kHalfH = MediaLayout::kDockHeight * 0.5f;
            for (int i = 0; i < slots.count; ++i) {
                const float x = slotCenter(static_cast<float>(i)).x;
                core_.AddHit(HitKind::SourceSlot, i, Around(D2D1::Point2F(x, cy), kHalfW, kHalfH), 1);
            }
        }

        int targetSlot = 0;
        for (int i = 0; i < slots.count; ++i) {
            if (liveIdx >= 0 && slots.sourceIndex[i] == liveIdx) targetSlot = i;
        }

        if (std::exchange(dockSlotCount_, slots.count) != slots.count) {   // another set of apps: nothing to slide from
            dockAt_.Forget();
            for (DockSlot& slot : dock_) slot.hover.Forget(), slot.press.Forget(), slot.dot.Forget();
        }
        const float dockAt = dockAt_.To(static_cast<float>(targetSlot), Springs::kPick);   // slides over with a small settle
        const int hovered = g_store.pointer.Hovered(HitKind::SourceSlot);
        const int pressed = g_store.pointer.Pressed(HitKind::SourceSlot);
        for (int i = 0; i < slots.count; ++i) {
            PointerMotion::Hover(dock_[i].hover, i == hovered);
            PointerMotion::Press(dock_[i].press, i == pressed);
            const int src = slots.sourceIndex[i];
            const bool dotOn = src >= 0 && (*state.mediaSources)[src].playing;
            dock_[i].dot.To(dotOn ? 1.0f : 0.0f, dotOn ? Springs::kPop : Springs::kFocus);
        }

        // The playing app sits on a soft circle that slides to the new app; hovered apps get a fainter one.
        const float indR = MediaLayout::kDockSlot * 0.5f + 1.0f;
        for (int i = 0; i < slots.count; ++i) {
            const float hov = dock_[i].hover * (1.0f - std::clamp(1.0f - std::fabs(dockAt - static_cast<float>(i)), 0.0f, 1.0f));
            if (hov > 0.003f) {
                core_.FillCircle(slotCenter(static_cast<float>(i)), indR, IslandUI::White(0.08f * hov));
            }
        }
        core_.FillCircle(slotCenter(dockAt), indR, IslandUI::White(Fill::kButton));

        for (int i = 0; i < slots.count; ++i) {
            const D2D1_POINT_2F c = slotCenter(static_cast<float>(i));
            const float active = std::clamp(1.0f - std::fabs(dockAt - static_cast<float>(i)), 0.0f, 1.0f);
            const float lit = std::max(active, dock_[i].hover.value);
            const float opacity = 0.45f + 0.55f * lit;  // dim when idle, full when active / hovered
            const float s = 1.0f - 0.10f * std::clamp<float>(dock_[i].press, 0.0f, 1.0f);
            const D2D1_RECT_F slotRect = Around(c, 13.0f);

            const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(s, s, c));

            const int srcIdx = slots.sourceIndex[i];
            const float dot = srcIdx < 0 ? 0.0f : std::max(0.0f, dock_[i].dot.value);
            const D2D1_POINT_2F corner = D2D1::Point2F(c.x + 9.5f, c.y + 9.5f);
            if (dot > 0.01f) core_.FillCircle(corner, 3.5f * dot, SystemColor::A(SystemColor::kGreen, std::min(1.0f, dot * 2.0f)));
            const RenderCore::CutOut gap(core_, Around(corner, 5.0f * dot), 5.0f * dot);   // keeps the dot clear of the icon
            if (srcIdx < 0) {
                const std::wstring more = std::format(L"+{}", slots.overflow);
                IslandUI::Text(core_.Kit(), more, 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, slotRect, SystemColor::A(SystemColor::kSecondaryLabel, 0.55f + 0.45f * lit),
                               DWRITE_TEXT_ALIGNMENT_CENTER);
            } else {
                const SourceInfo& src = (*state.mediaSources)[srcIdx];
                if (src.icon) {
                    core_.images_.DrawCircularBitmapPixels(*src.icon, c, MediaLayout::kDockIcon * 0.5f,
                                             dock_[i].icon, opacity);
                } else {
                    IslandUI::Text(core_.Kit(), src.badge, 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, slotRect, SystemColor::A(SystemColor::kLabel, opacity),
                                   DWRITE_TEXT_ALIGNMENT_CENTER);
                }
            }
        }
    }

    ID2D1Geometry* ShapeOf(const Icons::Outline& icon) {
        ComPtr<ID2D1PathGeometry>& shape = shapes_[&icon];
        if (!shape) shape = core_.glyphs_.BuildSvgGlyph(icon.path, icon.scale, icon.dx);
        return shape.Get();
    }

    // A button's pointer feedback. The speaker comes after the player's own (kSpeaker).
    struct Feel { Animated hover, press; };
    Feel& FeelOf(Button button) { return feels_[static_cast<size_t>(button)]; }
    void UpdateMediaButtonAnimations(double now, bool playing) {
        const int pressed = g_store.pointer.Pressed(HitKind::Transport), hovered = g_store.pointer.Hovered(HitKind::Transport);
        for (int i = 0; i <= kSpeaker; ++i) {
            PointerMotion::Press(feels_[static_cast<size_t>(i)].press, pressed == i);
            PointerMotion::Hover(feels_[static_cast<size_t>(i)].hover, hovered == i);
        }
        const bool onScrubber = g_store.pointer.Hovered(HitKind::Scrubber) == 0 || g_store.pointer.scrubbing || KeysOn({HitKind::Scrubber, 0});
        scrubGrow_.To(onScrubber ? 1.0f : 0.0f, Springs::kSwell);

        // Play/pause swap: the old glyph shrinks away and the new one springs up. A stale player (just opened) snaps.
        if (!mediaSeen_.Here()) {
            playIcon_ = playing;
            playIconAt_ = -1.0;
        } else if (playing != playIcon_) {
            playIcon_ = playing;
            playIconAt_ = now;
        }
        if (playIconAt_ >= 0.0 && MotionSince(playIconAt_, now) < 0.7f) KeepAnimating();
    }
    static bool KeysOn(const Spot& spot) { return g_store.keys.browsing && g_store.keys.on == spot; }
    // The keyboard light on a button is as large as its halo, so all of a kind have the same.
    static RenderCore::Outline Ring(D2D1_POINT_2F c, float halo) { return RenderCore::Round(c, halo - KeyLight::kReach); }
    static constexpr float kThinBar = 2.5f, kThickBar = 4.25f;   // half of the timeline's thickness, at rest and under the pointer or the keys
    void StepSeekMix() {
        seekMix_.To(seekButtons_ ? 1.0f : 0.0f, Springs::kChange);
    }

    // Previous or next, or 10 seconds back and forward for a browser video. Switching sources cross-fades the two.
    void DrawSkipIcon(D2D1_POINT_2F center, bool forward, float opacity, float press) {
        const float m = std::clamp<float>(seekMix_, 0.0f, 1.0f), base = 1.0f - PointerMotion::kSink * press;
        if (m < 0.996f) {
            core_.glyphs_.FillTransportGlyph(ShapeOf(forward ? Icons::kNext : Icons::kPrevious), center, base * (1.0f - 0.25f * m), opacity * (1.0f - m));
        }
        if (m > 0.004f) {
            core_.glyphs_.FillTransportGlyph(ShapeOf(forward ? Icons::kSeekForward : Icons::kSeekBack), center, base * (0.75f + 0.25f * m), opacity * m);
        }
    }

    // Dim when off; lit, over a soft round fill, when on. Fades in and out as the source gains or loses support.
    // Returns how large and how solid the icon is.
    struct ModeButton { Animated on, shown; };
    struct ModeLook { float scale = 0.0f, opacity = 0.0f; };
    ModeLook DrawModeButton(D2D1_POINT_2F c, Button button, ModeButton& mode, bool supported, bool on) {
        const float m = mode.on.To(on ? 1.0f : 0.0f, PointerMotion::kHover);
        const float vis = std::clamp(mode.shown.To(supported ? 1.0f : 0.0f, PointerMotion::kHover), 0.0f, 1.0f);
        if (vis < 0.004f) return {};
        const float hover = FeelOf(button).hover, press = FeelOf(button).press;
        const float grow = 0.7f + 0.3f * vis;
        DrawHalo(c, MediaLayout::kSmallHaloRadius * grow, std::max(Fill::kButton * m, HaloOf(hover, press)), press, vis);
        const float rest = PointerMotion::AtRest(hover);
        return {grow * (1.0f - PointerMotion::kSink * press), (rest + (1.0f - rest) * m) * vis};
    }

    static float HaloOf(float hover, float press) { return std::max(Fill::kCard * hover, MediaLayout::kPressedHalo * press); }
    void DrawHalo(D2D1_POINT_2F c, float radius, float strength, float press, float shown = 1.0f) {
        if (strength > 0.003f) core_.FillCircle(c, radius * (1.0f - PointerMotion::kSink * press), IslandUI::White(strength * shown));
    }

    // The speaker button. Click: mute or unmute. Hover: the volume slider.
    void DrawMuteButton(const AudioState& audio, D2D1_POINT_2F c) {
        speaker_.Update(audio.level.Shown(), audio.muted.Shown());
        const Feel& feel = feels_[kSpeaker];
        const float hover = std::max(feel.hover.value, volume_.open > 0.5f ? 0.6f : 0.0f), press = feel.press;
        DrawHalo(c, MediaLayout::kSmallHaloRadius, HaloOf(hover, press), press);
        constexpr float kPxPerUnit = 0.73f;
        speaker_.Draw(core_, c, kPxPerUnit * (1.0f - PointerMotion::kSink * press), PointerMotion::AtRest(hover));
    }
    static constexpr float kButtonsGone = 0.40f;       // how far it has opened when the buttons it replaces are gone
    static constexpr double kVolumeRest = 0.15;        // seconds on the speaker before it opens
    static constexpr float kBarGap = 8.0f;             // from the timeline or the slider to the figures beside it
    // Hovering the speaker opens a slider across the controls row, with the percentage past its right end. The other
    // buttons leave first. It closes shortly after the pointer leaves.
    float StepVolumeSlider(const AudioState& audio, double now) {
        const bool dragging = audio.dragging;
        // The output menu (right-click) holds it open a moment, to show the new device's level.
        const bool held = now < g_store.pointer.volumeHoldUntil;
        const bool keys = KeysOn({HitKind::Volume, 0}) || (g_store.keys.volume && KeysOn({HitKind::Transport, kSpeaker}));
        if (std::exchange(volumeKeys_, keys) && !keys && g_store.keys.browsing) volume_.hotAt = -10.0;   // Tab never leaves by accident
        const bool hot = g_store.pointer.Hovered(HitKind::Volume) >= 0 || dragging || held || keys;
        if (held) KeepAnimating();
        const float open = volume_.Step(hot, g_store.pointer.Hovered(HitKind::Transport) == kSpeaker, kVolumeRest);
        const float level = std::clamp(audio.level.Shown(), 0.0f, 1.0f);
        volumeGrow_.To(g_store.pointer.Hovered(HitKind::Volume) >= 0 || dragging || KeysOn({HitKind::Volume, 0}) ? 1.0f : 0.0f, Springs::kSwell);
        volumeShown_.Glide(level, dragging, HoverReveal::kAway);
        volumeMuted_.To(audio.muted.Shown() ? 1.0f : 0.0f, Springs::kCross.response);   // along with the speaker's cross
        return open;
    }
    // The bar is right under the timeline, and as long.
    void DrawVolumeSlider(IslandUI::Ui& ui, float from, float trackL, float trackR, float cy, float open) {
        const float shown = SmoothStep01((open - kButtonsGone) / (1.0f - kButtonsGone));
        if (shown < 0.004f) return;
        constexpr float kFigures = 13.0f, kRoom = 40.0f;
        const float stretch = 0.80f + 0.20f * (ReduceMotion() ? 1.0f : shown), shownR = trackL + (trackR - trackL) * stretch;
        const float thick = 6.0f + 3.0f * std::clamp(static_cast<float>(volumeGrow_), 0.0f, 1.2f);
        const float level = std::clamp<float>(volumeShown_.shown, 0.0f, 1.0f);
        const float muted = volumeMuted_;
        const D2D1_RECT_F track = D2D1::RectF(trackL, cy - thick * 0.5f, shownR, cy + thick * 0.5f);
        core_.FillRound(track, thick * 0.5f, IslandUI::White(Fill::kButton * shown));
        const float fillR = trackL + (shownR - trackL) * level;
        if (fillR - trackL > 0.5f) {
            const float a = (0.92f - 0.54f * muted) * shown;
            core_.FillRound(D2D1::RectF(trackL, track.top, fillR, track.bottom), thick * 0.5f, IslandUI::White(a));
        }
        const std::wstring pct = std::to_wstring(static_cast<int>(std::lround(level * 100.0f))) + L"%";
        const float middle = cy - IslandUI::FiguresBelowMiddle(ui, kFigures, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        // Centered under the end time's digits, however wide they are. The minus before time left doesn't count.
        const auto wide = [&](const std::wstring& text) { return IslandUI::WidthOf(ui, text, 11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, true); };
        const float digits = 0.5f * (wide(times_.left) + (times_.left.starts_with(L'-') ? wide(L"-") : 0.0f));
        const float under = shownR + kBarGap + volumeUnder_.Travel(digits, Springs::kSlide, 0.05f);   // it glides to a new width
        IslandUI::Text(ui, pct, kFigures, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(under - 0.5f * kRoom, middle - 10.0f, under + 0.5f * kRoom, middle + 10.0f),
                       IslandUI::White((0.85f - 0.40f * muted) * shown), DWRITE_TEXT_ALIGNMENT_CENTER,
                       DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
        if (open > 0.5f) {
            core_.AddHit(HitKind::Volume, 0, D2D1::RectF(trackL, cy - 16.0f, trackR, cy + 16.0f), 0, RenderCore::Outline{D2D1::RectF(trackL, cy - 4.5f, trackR, cy + 4.5f), 4.5f});
            core_.AddHit(HitKind::Volume, 1, D2D1::RectF(trackR, cy - 16.0f, trackR + kBarGap + kRoom, cy + 16.0f));   // hover only
            core_.AddHit(HitKind::Volume, 1, D2D1::RectF(from, cy - 16.0f, trackL, cy + 16.0f));   // and the way over from the speaker
        }
    }

    // One size of halo for all three. A press shrinks the icon.
    void DrawMediaButton(D2D1_POINT_2F center, Button button) {
        const float press = FeelOf(button).press, hover = FeelOf(button).hover;
        DrawHalo(center, MediaLayout::kButtonHaloRadius, HaloOf(hover, press), press);
        if (button != Button::PlayPause) return DrawSkipIcon(center, button == Button::Next, 0.94f + 0.06f * hover, press);
        // The old icon shrinks for 0.1 s, then the new one springs up from 45%.
        const float st = playIconAt_ >= 0.0 ? MotionSince(playIconAt_, g_frame.now) : 10.0f;
        if (st < Fades::kGone.sec) {
            const float u = FadeIn(st, Fades::kGone);
            DrawPlayPauseIcon(center, playIcon_, 1.0f - 0.75f * u, press, 1.0f - 0.7f * u);
        } else {
            const float v = st - Fades::kGone.sec;
            const float grow = 0.45f + 0.55f * SpringCurve(v, Springs::Bouncy(0.30f));
            const float fade = 0.4f + 0.6f * FadeIn(v, Fades::kGone);
            DrawPlayPauseIcon(center, !playIcon_, fade, press, st >= 9.0f ? 1.0f : grow);
        }
    }
    void DrawPlayPauseIcon(D2D1_POINT_2F center, bool play, float opacity, float press, float scale) {
        core_.glyphs_.FillTransportGlyph(ShapeOf(play ? Icons::kPlay : Icons::kPause), center, scale * (1.0f - PointerMotion::kSink * press), opacity);
    }

    // The title over the artist, beside the cover. `mix` moves them from the player to the lyrics with the cover. The
    // title also makes the trip from the pill and back; `onItsWay` draws only that title, until the player is opaque.
    static constexpr float kPillTitleScale = 13.5f / 15.0f;
    static constexpr float kQuieter = 0.92f;   // the artist and the times, beside the title
    void DrawSongText(const AppState& state, D2D1_RECT_F rect, double now, float mix, float switcher, const TitleTrip& trip, bool drawsCover,
                      bool onItsWay = false) {
        const auto between = [mix](float player, float lyrics) { return player + (lyrics - player) * mix; };
        IDWriteTextFormat* titleFmt = core_.mediaTitleFormat_.Get();
        IDWriteTextFormat* artistFmt = core_.mediaArtistFormat_.Get();

        const float left = between(rect.left + MediaLayout::kArtInsetX + MediaLayout::kArtSize + IslandSpacing::kInlineGap,
                                   rect.left + LyricsPaneLayout::kHeaderTextLeft);
        const float right = between(rect.right - IslandSpacing::kEdge - MediaLayout::kWaveWidth - IslandSpacing::kInlineGap,
                                    rect.right - LyricsPaneLayout::kHeaderRightPad);
        // The pair is centered on the cover's middle by its ink: title cap top to artist baseline.
        const float mid = between(rect.top + MediaLayout::kArtInsetY + MediaLayout::kArtSize * 0.5f,
                                  rect.top + LyricsPaneLayout::kArtTop + LyricsPaneLayout::kArtSize * 0.5f);
        // Beside the small cover, both are a pixel smaller. A title without an artist is centered on the cover, and
        // makes room when the switcher opens under it.
        constexpr float kTitleLine = 21.0f, kArtistLine = 20.0f;
        const float titleScale = between(1.0f, 14.0f / 15.0f), artistScale = between(1.0f, 13.0f / 14.0f);
        const auto titleTop = [&](bool alone) {
            return mid + (alone ? between(-10.9f - 8.1f * switcher, -10.2f) : between(-19.0f, -17.6f));
        };
        const float artistTop = mid + between(2.0f, 1.0f);

        const bool travels = trip.by > 0.5f && trip.at != 1.0f;
        const auto along = [&](float pill, float player) { return travels ? pill + (player - pill) * trip.at : player; };
        // 1 for a text that is too long for its room, 0 for one that fits, and in between on the way from one to the
        // other. It counts the room as it will be once the island is open.
        constexpr float kPlayerRoom = MediaLayout::kExpandedWidth - 2.0f * IslandSpacing::kEdge - MediaLayout::kArtSize - MediaLayout::kWaveWidth -
                                      2.0f * IslandSpacing::kInlineGap;
        constexpr float kLyricsRoom = MediaLayout::kExpandedWidth - LyricsPaneLayout::kHeaderTextLeft - LyricsPaneLayout::kHeaderRightPad;
        const auto tooLong = [&](float width, float lyricsScale) {
            return between(width > kPlayerRoom ? 1.0f : 0.0f, width * lyricsScale > kLyricsRoom ? 1.0f : 0.0f);
        };
        const float titleShown = onItsWay ? trip.by : drawsCover ? 1.0f : 1.0f - trip.by;

        const auto draw = [&](float left, float right, float top, float height, float scale, float dx,
                              D2D1_COLOR_F color, float opacity, float speed, MarqueeLayoutCache& cache, const ScrollingText::MarqueeLook& look) {
            ID2D1SolidColorBrush* brush = opacity > 0.01f ? core_.AcquireBrush(SystemColor::A(color, opacity)) : nullptr;
            if (!brush) return;
            // What will fit in the end isn't cut off on the way there either.
            const float all = left + (cache.metrics.widthIncludingTrailingWhitespace + 4.0f) * scale;
            right += std::max(0.0f, all - right) * (1.0f - look.scrolls);
            const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(scale, scale) * D2D1::Matrix3x2F::Translation(left + dx, top));
            core_.titles_.DrawMarqueeText(D2D1::RectF(0.0f, 0.0f, (right - left) / scale, height), brush, now, speed, cache, look);
        };
        const auto pair = [&](const std::wstring& title, const std::wstring& artist, float alpha, float dx,
                              MarqueeLayoutCache& titleCache, MarqueeLayoutCache& artistCache, bool leaving) {
            using Marquee = ScrollingText::Marquee;
            const float titleSize = along(kPillTitleScale, titleScale), titleLeft = along(trip.left, left);
            const float titleHome = titleTop(artist.empty()), titleY = along(trip.top, titleHome);
            const float titleWidth = core_.titles_.MeasureMarquee(title, titleFmt, kTitleLine, titleCache);
            const float scrolls = std::clamp(along(trip.length > trip.right - trip.left ? 1.0f : 0.0f, tooLong(titleWidth, 14.0f / 15.0f)), 0.0f, 1.0f);
            draw(titleLeft, along(trip.right, right), titleY, kTitleLine, titleSize, dx, SystemColor::kLabel, along(trip.opacity, 0.96f) * alpha * titleShown, 28.0f,
                 titleCache, {scrolls, along(1.0f / kPillTitleScale, 1.0f), leaving ? Marquee::Frozen : Marquee::Title});
            if (onItsWay) return;
            // The switcher opens in the artist's place. On the way from the pill, the artist keeps to the title.
            if (artist.empty()) return;
            const float artistWidth = core_.titles_.MeasureMarquee(artist, artistFmt, kArtistLine, artistCache);
            draw(titleLeft, right, artistTop + titleY - titleHome, kArtistLine, artistScale, dx, SystemColor::kSecondaryLabel,
                 kQuieter * (1.0f - switcher) * alpha, 24.0f, artistCache, {tooLong(artistWidth, 13.0f / 14.0f), 1.0f, leaving ? Marquee::Frozen : Marquee::Own});
        };

        // On a song change, the old pair slides out and the new one slides in, in the direction of the skip. Without a
        // title, it is the app's name.
        const auto app = std::ranges::find(*state.mediaSources, state.media->sourceAppUserModelId, &SourceInfo::aumid);
        const std::wstring title = !state.media->title.empty() ? state.media->title : app != state.mediaSources->end() && !app->name.empty() ? app->name : L"Unknown";
        const SongSwap& swap = core_.titles_.UpdateSongSwap(*state.media, now);
        ScrollingText::SongTextMotion motion;
        const bool moving = core_.titles_.SongTextMotionAt(now, motion, between(10.0f, 8.0f));
        // Only if the previous song was on show here (the island may have been closed).
        if (moving && !core_.titles_.marqueeTitleOld_.text.empty() && (swap.prevTitle.empty() || core_.titles_.marqueeTitleOld_.text == swap.prevTitle)) {
            pair(core_.titles_.marqueeTitleOld_.text, core_.titles_.marqueeArtistOld_.text, motion.outA, motion.outDx, core_.titles_.marqueeTitleOld_,
                 core_.titles_.marqueeArtistOld_, true);
        }
        pair(title, state.media->artist, motion.inA, motion.inDx, core_.titles_.marqueeTitleCache_, core_.titles_.marqueeArtistCache_, false);
    }

    // The expanded player (the Media tab), from the cover down to the buttons. The lyrics take the middle of it.
    void DrawPlayerCard(const AppState& state, const D2D1_RECT_F& rect, const Settings& settings, double now, const PlayerFrame& f) {
        core_.AddHit(HitKind::MediaArt, 0, f.expandedArtRect, 0, RenderCore::Outline{f.expandedArtRect, f.expandedArtRadius});   // the cover opens the playing app
        DrawCoverAndTitle(state, rect, settings, now, f);
        const float volumeOpen = StepVolumeSlider(*state.audio, now);
        DrawTimeline(state, rect, settings, now, f.lyricsPaneMix, volumeOpen);
        DrawButtonRow(state, rect, settings, now, f.lyricsPaneMix, volumeOpen);
    }

   private:
    // While the volume slider is open, the rest of its row fades and drifts right.
    struct MakesWay {
        float away, push;
        explicit MakesWay(float volumeOpen) : away(SmoothStep01(volumeOpen / kButtonsGone)), push(ReduceMotion() ? 0.0f : 18.0f * away) {}
    };

    // While the island is still small, DrawMusicIsland draws the cover: it is never drawn twice.
    void DrawCover(const AppState& state, double now, const PlayerFrame& f, float switcher) {
        const Box art(f.expandedArtRect);
        // Paused, it shrinks and dims a little.
        const float size = core_.cover_.artPause_.value, radius = f.expandedArtRadius * size, dim = CoverArt::PausedArtDim(size, f.artMorph);
        const D2D1_RECT_F shown = Around(art.Center(), art.W() * 0.5f * size, art.H() * 0.5f * size);
        core_.cover_.DrawAlbumArt(*state.media, shown, now, radius);
        if (dim > 0.005f) core_.FillRound(shown, radius, IslandUI::Black(dim));
        core_.cover_.DrawSourceBadge(*state.media, {art.right - MediaLayout::kBadgeInsetX, art.bottom - MediaLayout::kBadgeInsetY},
                                     MediaLayout::kBadgeRadius + 1.2f * switcher, std::clamp(1.0f - 4.0f * f.lyricsPaneMix, 0.0f, 1.0f), now);
    }
    void DrawCoverAndTitle(const AppState& state, const D2D1_RECT_F& rect, const Settings& settings, double now, const PlayerFrame& f) {
        // With two or more sources, pointing at the app's icon opens the switcher.
        const bool canSwitch = state.mediaSources->size() >= 2 && f.lyricsPaneMix < 0.5f;
        const float switcher = sources_.Step(canSwitch && (g_store.pointer.Hovered(HitKind::SourceBadge) >= 0 || g_store.pointer.Hovered(HitKind::SourceSlot) >= 0));
        if (f.drawsCover) DrawCover(state, now, f, switcher);

        const Box art{rect.left + MediaLayout::kArtInsetX, rect.top + MediaLayout::kArtInsetY,
                      rect.left + MediaLayout::kArtInsetX + MediaLayout::kArtSize, rect.top + MediaLayout::kArtInsetY + MediaLayout::kArtSize};
        {
            const RenderCore::Fade fade(core_, 1.0f - f.lyricsPaneMix);
            if (f.lyricsPaneMix < 0.999f) {
                const float right = rect.right - IslandSpacing::kEdge;
                core_.wave_.Draw(state.media->playing.Shown(), core_.cover_.Colors(),
                                 D2D1::RectF(right - MediaLayout::kWaveWidth, art.Center().y - 10.0f, right, art.Center().y + 10.0f));
                if (canSwitch) DrawSwitcher(state, art, switcher);
            }
        }
        DrawLyricsPane(state, rect, settings, now, f.lyricsPaneMix);
        DrawSongText(state, rect, now, f.lyricsPaneMix, switcher, f.title, f.drawsCover);
    }

    // The other sources slide out from the cover. The first icon lines up with the title.
    void DrawSwitcher(const AppState& state, const Box& art, float open) {
        using namespace MediaLayout;
        const float y = art.bottom - kBadgeInsetY, left = art.right + IslandSpacing::kInlineGap - kDockPad - (kDockSlot - kDockIcon) * 0.5f;
        core_.AddHit(HitKind::SourceBadge, 0, D2D1::RectF(art.right - kBadgeHit, art.bottom - kBadgeHit, art.right, art.bottom), 1);
        const bool clickable = open > 0.5f;
        if (clickable) {
            // One area from the icon to the row's end, so the way across doesn't close it.
            const float width = DockWidth(ComputeDockSlots(static_cast<int>(state.mediaSources->size()), 0).count);
            core_.AddHit(HitKind::SourceBadge, 0, D2D1::RectF(art.right - kBadgeHit, y - kDockHeight * 0.5f, left + width, y + kDockHeight * 0.5f), 1);
        }
        if (open <= 0.004f) return;
        const RenderCore::Fade fade(core_, open);
        DrawSourceDock(state, left - 12.0f * (1.0f - open), y, clickable);
    }

    // 0..1, gliding to a skip or a click. `seconds`: without the glide.
    float StepProgress(const State& media, double duration, double& seconds) {
        seconds = std::clamp(ShownPositionSec(media), 0.0, duration);
        const bool dragged = g_store.pointer.scrubbing;
        float progress = duration > 0.0 ? static_cast<float>(seconds / duration) : 0.0f;
        if (dragged) {
            progress = std::clamp<float>(g_store.pointer.scrubDragFraction, 0.0f, 1.0f);
            seconds = duration * progress;
        }
        const bool grabbed = !std::exchange(scrubHeld_, dragged) && dragged;
        const bool leaped = !dragged && std::fabs(progress - scrubLast_) * duration > 0.7;
        scrubLast_ = progress;
        return scrubShown_.Ride(progress, grabbed || leaped);
    }
    void DrawTimeline(const AppState& state, const D2D1_RECT_F& rect, const Settings& settings, double now, float mix, float volumeOpen) {
        if (state.media->playing.Shown()) KeepAnimatingGently();
        const double duration = std::max(0.0, SecondsOf(state.media->endTicks));
        double seconds = 0.0;
        const float progress = StepProgress(*state.media, duration, seconds);

        const float y = rect.top + std::lerp(MediaLayout::kScrubberY, LyricsPaneLayout::kRowY, mix);
        const float inset = std::lerp(MediaLayout::kScrubMargin + MediaLayout::kScrubBarLeftInset, LyricsPaneLayout::kBarInset, mix);
        const float left = rect.left + inset, right = rect.right - inset;
        const MakesWay way(volumeOpen);
        const float shown = 1.0f - way.away * mix;   // beside the lyrics it is on the speaker's row
        const RenderCore::Fade fade(core_, shown);
        if (shown > 0.5f && state.media->CanSeek()) {   // elsewhere it only shows the time
            core_.AddHit(HitKind::Scrubber, 0, D2D1::RectF(left - MediaLayout::kScrubHitPadX, y - MediaLayout::kScrubHitHalfHeight,
                                                           right + MediaLayout::kScrubHitPadX, y + MediaLayout::kScrubHitHalfHeight),
                         0, RenderCore::Outline{D2D1::RectF(left, y - kThickBar, right, y + kThickBar), kThickBar});
        }
        if (core_.hitsEnabled_) {
            core_.frameScrubL_ = core_.ToClient(left, y).x;
            core_.frameScrubR_ = core_.ToClient(right, y).x;
            core_.frameScrubValid_ = true;
        }
        const Transformed pushed(core_.target_.Get(), D2D1::Matrix3x2F::Translation(way.push * mix, 0.0f));

        const auto written = [](int64_t s) { return std::format(L"{}:{:02}", s / 60, s % 60); };
        const TrackTimes times = ShownTrackTimes(seconds, duration);
        Times shownTimes{written(times.elapsed), settings.showTotalTime ? written(times.total) : L"-" + written(times.left)};
        timeLeft_.Step(shownTimes.left, settings.showTotalTime);
        DrawTimes(std::move(shownTimes), left, right, y, now);

        // No thumb: it gets thicker under the pointer and while it is dragged.
        const float grown = scrubGrow_, half = kThinBar + (kThickBar - kThinBar) * grown;
        const D2D1_RECT_F track = D2D1::RectF(left, y - half, right, y + half);
        core_.FillRound(track, half, IslandUI::White(0.20f + 0.06f * grown));
        const float end = left + (right - left) * progress;
        if (end - left <= 0.5f) return;
        core_.target_->PushAxisAlignedClip(D2D1::RectF(left - 1.0f, track.top - 1.0f, end, track.bottom + 1.0f), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        core_.FillRound(track, half, IslandUI::White(0.92f + 0.08f * grown));
        core_.target_->PopAxisAlignedClip();
    }

    void DrawTimes(Times shown, float left, float right, float y, double now) {
        const bool here = timesSeen_.Here();
        if (const double at = core_.titles_.songSwap_.at; at != timesSwapAt_) {
            timesSwapAt_ = at;
            timesBefore_ = here ? times_ : Times{};
        }
        times_ = std::move(shown);
        ScrollingText::SongTextMotion change;
        if (!core_.titles_.SongTextMotionAt(now, change) || timesBefore_.elapsed.empty()) change = {};
        constexpr float kRoom = 52.0f;   // room for the times of a song of an hour or more
        const auto draw = [&](const Times& t, float alpha, bool rolls) {
            if (alpha <= 0.01f) return;
            const auto time = [&](const std::wstring& text, float from, DWRITE_TEXT_ALIGNMENT side, float seen = 1.0f, float dy = 0.0f) {
                const float low = IslandUI::FiguresBelowMiddle(core_.Kit(), 11, DWRITE_FONT_WEIGHT_SEMI_BOLD);
                IslandUI::Text(core_.Kit(), text, 11, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(from, y + dy - low - 10.0f, from + kRoom, y + dy - low + 10.0f),
                               SystemColor::A(SystemColor::kSecondaryLabel, kQuieter * alpha * seen), side, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
            };
            time(t.elapsed, left - kBarGap - kRoom, DWRITE_TEXT_ALIGNMENT_TRAILING);
            const auto last = [&](const std::wstring& text, float seen, float dy) { time(text, right + kBarGap, DWRITE_TEXT_ALIGNMENT_LEADING, seen, dy); };
            if (rolls) timeLeft_.Draw(11.0f, last);
            else last(t.left, 1.0f, 0.0f);
        };
        if (change.outA > 0.0f) draw(timesBefore_, change.outA, false);
        draw(times_, change.inA, true);
    }

    // Under the volume slider, only the keys get to a button, and that closes the slider.
    void RowHit(HitKind kind, int index, D2D1_POINT_2F c, float reach, float halo, bool covered) {
        if (HitRegion* hit = core_.AddHit(kind, index, Around(c, reach), 0, Ring(c, halo))) hit->outOfSight = covered;
    }

    // `live`: they can be clicked, unless they are covered.
    void DrawPlayButtons(const State& media, D2D1_POINT_2F at, float spacing, bool live, bool covered, double now) {
        UpdateMediaButtonAnimations(now, media.playing.Shown());
        for (const Button button : {Button::Previous, Button::PlayPause, Button::Next}) {
            DrawMediaButton({at.x + spacing * static_cast<float>(static_cast<int>(button) - 1), at.y}, button);
        }
        constexpr float kRadii[] = {MediaLayout::kNavButtonRadius, MediaLayout::kPlayButtonRadius, MediaLayout::kNavButtonRadius};
        for (int i = 0; i < 3 && live; ++i) {
            const D2D1_POINT_2F c{at.x + spacing * static_cast<float>(i - 1), at.y};
            RowHit(HitKind::Transport, i, c, std::min(kRadii[i] + MediaLayout::kControlHitPad, spacing * 0.5f), MediaLayout::kButtonHaloRadius, covered);
        }
    }
    void DrawModeButtons(const State& media, float x, float y, bool live, bool covered) {
        constexpr float kReach = MediaLayout::kToggleRadius + MediaLayout::kToggleHitPad;
        const D2D1_POINT_2F shuffle{x - MediaLayout::kToggleOffset, y}, repeat{x + MediaLayout::kToggleOffset, y};
        const int mode = media.repeat.Shown();
        const ModeLook a = DrawModeButton(shuffle, Button::Shuffle, shuffle_, media.shuffleSupported, media.shuffle.Shown());
        core_.glyphs_.FillTransportGlyph(ShapeOf(Icons::kShuffle), shuffle, a.scale, a.opacity);
        const ModeLook b = DrawModeButton(repeat, Button::Repeat, repeat_, media.repeatSupported, mode != 0);
        const float one = std::clamp(repeatOneMix_.To(mode == 1 ? 1.0f : 0.0f, PointerMotion::kHover), 0.0f, 1.0f);
        if (one < 0.996f) core_.glyphs_.FillTransportGlyph(ShapeOf(Icons::kRepeat), repeat, b.scale, b.opacity * (1.0f - one));
        if (one > 0.004f) core_.glyphs_.FillTransportGlyph(ShapeOf(Icons::kRepeatOne), repeat, b.scale, b.opacity * one);
        const auto hit = [&](Button button, D2D1_POINT_2F at) { RowHit(HitKind::Transport, static_cast<int>(button), at, kReach, MediaLayout::kSmallHaloRadius, covered); };
        if (media.shuffleSupported && live) hit(Button::Shuffle, shuffle);
        if (media.repeatSupported && live) hit(Button::Repeat, repeat);
    }

    // Beside the lyrics, the play buttons are next to the title: they fade out here and in there. The speaker and the
    // lyrics button keep their places.
    void DrawButtonRow(const AppState& state, const D2D1_RECT_F& rect, const Settings& settings, double now, float mix, float volumeOpen) {
        using namespace LyricsPaneLayout;
        const State& media = *state.media;
        const float y = rect.top + std::lerp(MediaLayout::kControlsY, kRowY, mix), middle = (rect.left + rect.right) * 0.5f;
        const float here = 1.0f - SmoothStep01(mix / 0.4f), there = SmoothStep01((mix - 0.55f) / 0.45f);
        const bool covered = volumeOpen >= 0.5f;
        seekButtons_ = UsesSeekButtons(media);
        StepSeekMix();
        if (there > 0.004f) {
            const D2D1_POINT_2F at{rect.right - kPlayInsetRight, rect.top + kArtTop + kArtSize * 0.5f};
            const RenderCore::Fade fade(core_, there);
            const Transformed smaller(core_.target_.Get(), D2D1::Matrix3x2F::Scale(kPlayScale, kPlayScale, at));
            DrawPlayButtons(media, at, kPlaySpacing / kPlayScale, true, false, now);
        }
        {
            const MakesWay way(volumeOpen);
            const RenderCore::Fade row(core_, 1.0f - way.away);
            const Transformed pushed(core_.target_.Get(), D2D1::Matrix3x2F::Translation(way.push, 0.0f));
            if (here > 0.004f) {
                const RenderCore::Fade fade(core_, here);
                DrawPlayButtons(media, {middle, y}, MediaLayout::kControlSpacing, here > 0.5f, covered, now);
                DrawModeButtons(media, middle, y, here > 0.5f, covered);
            }
            {
                const D2D1_POINT_2F at{rect.right - kBtnInsetRight - kBtnRadius, y};
                // Only for a song that has lyrics. While they are looked for, it stays as it was, or it would come and
                // go with every song.
                const bool wanted = settings.lyricsButton && media.FromMusicPlayer();
                if (wanted) Lyrics::LyricsOnScreen(state, now);
                if (Lyrics::HasLyrics(state)) songHasLyrics_ = true;
                else if (Lyrics::NoLyricsFor(state)) songHasLyrics_ = false;
                const bool offered = wanted && (songHasLyrics_ || g_ui.lyricsOpen);   // the way back from them is always there
                DrawLyricsButton(at, mix, g_ui.lyricsOpen, offered);
                if (offered) RowHit(HitKind::LyricsButton, 0, at, kBtnRadius + kBtnHitPad, MediaLayout::kSmallHaloRadius, covered);
            }
        }
        constexpr float kReach = kBtnRadius + kBtnHitPad, kBarIn = MediaLayout::kScrubMargin + MediaLayout::kScrubBarLeftInset;
        const D2D1_POINT_2F speaker{rect.left + MediaLayout::kOutputInsetLeft + kBtnRadius, y};
        DrawMuteButton(*state.audio, speaker);
        core_.AddHit(HitKind::Transport, kSpeaker, Around(speaker, kReach), 0, Ring(speaker, MediaLayout::kSmallHaloRadius));
        DrawVolumeSlider(core_.IslandUiFor(settings, 1.0f), speaker.x + kReach, rect.left + kBarIn, rect.right - kBarIn, y, volumeOpen);
    }

   public:
    PillSlot pillClock_;
    ChangingText pillTime_;                 // the time in it
    Animated pillWide_{0.0f, kForever};     // its width with the divider
    SliderGlide scrubShown_;
    float scrubLast_ = 0.0f;        // to notice a jump
    bool scrubHeld_ = false;
    static constexpr double kLyricsPatience = 12.0;   // seconds that the pane stays open with nothing to show
    struct Awaited { std::wstring title; double since = 0.0; };
    std::optional<Awaited> lyricsAwaited_;
    bool songHasLyrics_ = true;     // as far as is known
    Times times_, timesBefore_;
    RollingText timeLeft_;          // the one at the right, which a setting changes to the song's length
    double timesSwapAt_ = -10.0;    // the change they were last kept for
    Presence timesSeen_;
    HoverReveal volume_;
    bool volumeKeys_ = false;   // the keys were on it
    Animated volumeGrow_{0.0f, HoverReveal::kAway};
    Animated volumeMuted_;
    Animated volumeUnder_;       // from the slider to the middle of the percentage
    SliderGlide volumeShown_;
    Animated lyricsPaneMixLin_ = 0.0f;   // 0 the player .. 1 the lyrics
    std::unordered_map<const Icons::Outline*, ComPtr<ID2D1PathGeometry>> shapes_;
    std::array<Feel, kSpeaker + 1> feels_;
    bool seekButtons_ = false;   // this frame's player shows skip 10 instead of previous / next
    Animated seekMix_;           // 0 previous / next .. 1 skip 10
    ModeButton shuffle_, repeat_;
    Animated repeatOneMix_;      // 0 the list .. 1 this song
    SpeakerIcon speaker_;
    Animated scrubGrow_;
    bool playIcon_ = false;      // as the play button shows it or is about to
    double playIconAt_ = -1.0;   // when that changed, -1: a while ago
    Presence mediaSeen_;
    HoverReveal sources_;
    int dockSlotCount_ = 0;
    Animated dockAt_;   // the slot the circle is on
    struct DockSlot {
        Animated hover, press;
        Animated dot;   // 0 hidden .. 1
        CachedBitmap icon;
    };
    std::array<DockSlot, MediaLayout::kDockMaxSlots> dock_;
};

}
