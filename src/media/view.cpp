// The media player: collapsed pill and expanded card, transport controls, cover, spectrum,
// source dock and the player/lyrics switch.
namespace Media {

class View : public Lyrics::View {
   public:
    explicit View(RenderCore& core) : Lyrics::View(core) {}
    // The two times beside it. On another song or source the old ones fade out as the new ones come in, with the title.
    struct Times { std::wstring elapsed, left; };

    // Collapsed media pill, with the optional clock. Returns content-space
    // sizes; the loop multiplies by the scale like every other collapsed
    // width. Measured in the widest-digit form so the width does not wobble as
    // the digits change.
    MediaPillMetrics MeasureMediaPill(const Settings& settings) {
        MediaPillMetrics metrics{.shown = ClockShown(settings)};
        if (metrics.shown <= 0.0f && !settings.mediaPillClock) return metrics;

        core_.EnsureTextFormats(settings);
        IDWriteTextFormat* fmt = core_.idleTextFormat_.Get();

        SYSTEMTIME local = {};
        GetLocalTime(&local);
        const std::wstring clock = CollapsedTime(local, settings);
        metrics.clockWidth =
            core_.MeasureTextWidthCached(WidestDigitForm(clock), fmt, core_.idleClockWidthCache_);

        float section = MediaPillLayout::kClockPadLeft + metrics.clockWidth +
                        MediaPillLayout::kSlotGap + MediaPillLayout::kDividerWidth;
        section = std::ceil(section / MediaPillLayout::kWidthQuantum) * MediaPillLayout::kWidthQuantum;
        metrics.fullWidth = section;
        metrics.sectionWidth = section * metrics.shown;
        return metrics;
    }
    // Once a frame, with the settings themselves. All that is measured and drawn in it goes by the same value.
    void StepClock(const Settings& settings) {
        const bool here = clockSeen_.Here();
        if (!here || ReduceMotion()) {
            pillClock_ = settings.mediaPillClock ? 1.0f : 0.0f;
        } else {   // on the springs that the pill grows and shrinks on, so they move as one
            const bool on = settings.mediaPillClock;
            if (pillClock_.Step(on ? 1.0f : 0.0f, g_frame.dt, on ? Springs::kGrow.response : 0.36f, on ? Springs::kGrow.damping : 1.0f, 0.0005f)) KeepAnimating();
        }
    }
    float ClockShown(const Settings& settings) const {
        const bool stepped = clockSeen_.frame != 0 && clockSeen_.frame + 1 >= g_frame.number;
        return stepped ? std::max(0.0f, pillClock_.value) : settings.mediaPillClock ? 1.0f : 0.0f;
    }

    // The most room the collapsed pill has for a title or a line of the lyrics.
    float PillTextRoom(const Settings& settings) {
        const MediaPillMetrics clock = MeasureMediaPill(settings);
        return RoomWith(clock, clock.shown);
    }
    // `much`: how much of the clock there is, 0..1.
    static float RoomWith(const MediaPillMetrics& clock, float much) {
        return Between(kCollapsedLyricsWidth, MediaLayout::kExpandedWidth - clock.fullWidth, much) - MediaPillLayout::kTextLeft - MediaPillLayout::kTextRight;
    }
    float PillTitleLength(const AppState& state, const Settings& settings) {
        core_.EnsureTextFormats(settings);
        return core_.MeasureTextWidthCached(state.media->title, core_.textFormat_.Get(), core_.pillTitleWidthCache_);
    }
    PillText PillTextAt(const AppState& state, const Settings& settings, double now) {
        const float overflow = PillTitleLength(state, settings) - PillTextRoom(settings);
        if (const double ends = PillTitleEnds(state, settings, overflow); now < ends) DrawAgainAt(ends);
        return PillTextNow(state, settings, overflow, now);
    }

    // As wide as the title needs. For lyrics it takes all its room, already while the title of a song that may have
    // them is up. With the clock that is the open island's width, so opening only grows it downward.
    float PillWidth(const AppState& state, const Settings& settings, double now) {
        const PillText text = PillTextAt(state, settings, now);
        const MediaPillMetrics clock = MeasureMediaPill(settings);
        // The pill goes ahead when the clock comes, and waits when it goes: so the cover never pushes the title out of it.
        const float much = settings.mediaPillClock && clock.fullWidth > 0.0f ? 1.0f : clock.shown, room = RoomWith(clock, much);
        const bool lyrics = text == PillText::Lyrics ||
                            (text == PillText::Title && settings.collapsedLyrics &&
                             (Lyrics::HasSyncedLyrics(state) || (state.media->FromMusicPlayer() && !settings.keepPillTitle)));
        const float width = text == PillText::None ? 0.0f : lyrics ? room : std::min(std::ceil(PillTitleLength(state, settings)) + 2.0f, room);
        const float words = MediaPillLayout::kTextLeft + width + MediaPillLayout::kTextRight;
        const float without = text == PillText::None ? MediaPillLayout::kBaseWidth : std::max(MediaPillLayout::kBaseWidth, words);
        return Between(without, clock.fullWidth + (text == PillText::None ? MediaPillLayout::kClockedWidth : words), much);
    }

    // Eased 0..1 mix between the player and the lyrics pane. Always 0 when the setting is off.
    float UpdateLyricsPaneMix(const AppState& state, const Settings& settings, float height) {
        // Back to the player when a browser took over, or there turn out to be no lyrics. One that has nothing to show for
        // long goes as well: LRCLIB can take minutes not to answer.
        if (g_ui.lyricsOpen) {
            const double now = g_frame.now;
            const bool waits = height >= 52.0f && !Lyrics::HasLyrics(state);
            if (!waits) lyricsAwaited_.reset();
            else if (!lyricsAwaited_ || lyricsAwaited_->title != state.media->title) lyricsAwaited_ = {state.media->title, now};
            const bool tooLong = lyricsAwaited_ && now - lyricsAwaited_->since >= kLyricsPatience;
            if (lyricsAwaited_) DrawAgainAt(lyricsAwaited_->since + kLyricsPatience);
            if (!state.media->FromMusicPlayer() || Lyrics::NoLyricsFor(state) || tooLong) g_ui.lyricsOpen = false;
        }
        if (!g_ui.lyricsOpen) lyricsAwaited_.reset();
        // Option off: the feature is fully inert, and the saved choice is cleared.
        if (!settings.lyricsButton) {
            if (g_ui.lyricsOpen) {
                g_ui.lyricsOpen = false;
            }
            lyricsPaneMixLin_ = 0.0f;
            lyricsPaneMixLin_.Forget();
            return 0.0f;
        }

        const float target = g_ui.lyricsOpen ? 1.0f : 0.0f;

        // Collapsed: keep the choice, and pre-set the mix so the next expand opens
        // straight into the same view (no fade, no flash of the normal player).
        if (height < 52.0f) {
            lyricsPaneMixLin_ = target;
            lyricsPaneMixLin_.Forget();
            return target;
        }

        // Player <-> lyrics on a critically damped spring: the cross-fade,
        // the cover shrinking to the header and the controls moving aside all
        // follow this one value.
        return Clamp(lyricsPaneMixLin_.To(target, 0.42f), 0.0f, 1.0f);
    }

    // One round slot per source, the shown one on a soft circle. `left` is the row's left edge, `cy` its centre line.
    void DrawSourceDock(const AppState& state, float left, float cy, bool clickable) {
        const int liveIdx = ActiveMediaSourceIndex(state);
        const DockSlots slots = ComputeDockSlots(static_cast<int>(state.mediaSources->size()), liveIdx);
        if (slots.count < 2) return;
        const auto slotCentre = [&](float slot) { return D2D1::Point2F(left + MediaLayout::DockSlotCentre(slot), cy); };
        if (clickable) {
            // Click areas tile the row, with boundaries in the middle of the gaps.
            constexpr float kHalfW = (MediaLayout::kDockSlot + MediaLayout::kDockGap) * 0.5f;
            constexpr float kHalfH = MediaLayout::kDockHeight * 0.5f;
            for (int i = 0; i < slots.count; ++i) {
                const float x = slotCentre(static_cast<float>(i)).x;
                core_.AddHit(HitKind::SourceSlot, i, Around(D2D1::Point2F(x, cy), kHalfW, kHalfH), 1);
            }
        }

        int targetSlot = 0;
        for (int i = 0; i < slots.count; ++i) {
            if (liveIdx >= 0 && slots.sourceIndex[i] == liveIdx) targetSlot = i;
        }

        // Animation state
        if (std::exchange(dockSlotCount_, slots.count) != slots.count) {   // another set of apps: nothing to slide from
            dockAt_.Forget();
            for (int i = 0; i < MediaLayout::kDockMaxSlots; ++i) for (Animated* a : {&dockHover_[i], &dockPress_[i], &dockDot_[i]}) a->Forget();
        }
        const float dockAt = dockAt_.To(static_cast<float>(targetSlot), Springs::kPick);   // slides over with a small settle
        const int hovered = g_store.pointer.Hovered(HitKind::SourceSlot);
        const int pressed = g_store.pointer.Pressed(HitKind::SourceSlot);
        for (int i = 0; i < slots.count; ++i) {
            PointerMotion::Hover(dockHover_[i], i == hovered);
            PointerMotion::Press(dockPress_[i], i == pressed);
            // The playing dot pops in with a little overshoot and shrinks away when the app stops.
            const int src = slots.sourceIndex[i];
            const bool dotOn = src >= 0 && (*state.mediaSources)[src].playing;
            dockDot_[i].To(dotOn ? 1.0f : 0.0f, dotOn ? 0.38f : 0.26f, dotOn ? 0.60f : 1.0f);
        }

        // Drawing
        //
        // Bare app icons on the black island. The playing app sits on
        // a soft white circle that slides to the new app on a spring; hovered
        // apps get a fainter circle of their own, like the transport buttons.
        const float indR = MediaLayout::kDockSlot * 0.5f + 1.0f;
        for (int i = 0; i < slots.count; ++i) {
            const float hov = dockHover_[i] * (1.0f - Clamp(1.0f - std::fabs(dockAt - static_cast<float>(i)), 0.0f, 1.0f));
            if (hov > 0.003f) {
                core_.FillCircle(slotCentre(static_cast<float>(i)), indR, IslandUI::White(0.08f * hov));
            }
        }
        core_.FillCircle(slotCentre(dockAt), indR, IslandUI::White(Fill::kButton));

        for (int i = 0; i < slots.count; ++i) {
            const D2D1_POINT_2F c = slotCentre(static_cast<float>(i));
            const float active = Clamp(1.0f - std::fabs(dockAt - static_cast<float>(i)), 0.0f, 1.0f);
            const float lit = std::max(active, dockHover_[i].value);
            const float opacity = 0.45f + 0.55f * lit;  // dim when idle, full when active / hovered
            const float s = 1.0f - 0.10f * Clamp(dockPress_[i], 0.0f, 1.0f);
            const D2D1_RECT_F slotRect = Around(c, 13.0f);

            const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(s, s, c));

            const int srcIdx = slots.sourceIndex[i];
            if (srcIdx < 0) {
                const std::wstring more = std::format(L"+{}", slots.overflow);
                IslandUI::Text(core_.Kit(), more, 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, slotRect, SystemColor::A(SystemColor::kSecondaryLabel, 0.55f + 0.45f * lit),
                               DWRITE_TEXT_ALIGNMENT_CENTER);
            } else {
                const SourceInfo& src = (*state.mediaSources)[srcIdx];
                if (src.icon) {
                    core_.cover_.DrawCircularBitmapPixels(*src.icon, c, MediaLayout::kDockIcon * 0.5f,
                                             dockIconBitmap_[i], dockIconGen_[i], opacity);
                } else {
                    IslandUI::Text(core_.Kit(), src.badge, 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, slotRect, SystemColor::A(SystemColor::kLabel, opacity),
                                   DWRITE_TEXT_ALIGNMENT_CENTER);
                }

                if (const float k = std::max(0.0f, dockDot_[i].value); k > 0.01f) {
                    // Green dot, bottom-right, cut out of the black island.
                    const D2D1_POINT_2F d = D2D1::Point2F(c.x + 9.5f, c.y + 9.5f);
                    const float fade = std::min(1.0f, k * 2.0f);
                    core_.FillCircle(d, 5.0f * k, IslandUI::Black(fade));
                    core_.FillCircle(d, 3.5f * k, SystemColor::A(SystemColor::kGreen, fade));
                }
            }
        }
    }

    // The shape of an icon, built on first use and kept.
    ID2D1Geometry* ShapeOf(const Icons::Outline& icon) {
        ComPtr<ID2D1PathGeometry>& shape = shapes_[&icon];
        if (!shape) shape = core_.glyphs_.BuildSvgGlyph(icon.path, icon.scale, icon.dx);
        return shape.Get();
    }

    // What the pointer does to a button. The speaker has the place after the player's own (kSpeaker).
    struct Feel { Animated hover, press; };
    Feel& FeelOf(Button button) { return feels_[static_cast<size_t>(button)]; }
    void UpdateMediaButtonAnimations(double now, bool playing) {
        const int pressed = g_store.pointer.Pressed(HitKind::Transport), hovered = g_store.pointer.Hovered(HitKind::Transport);
        for (int i = 0; i <= kSpeaker; ++i) {
            PointerMotion::Press(feels_[static_cast<size_t>(i)].press, pressed == i);
            PointerMotion::Hover(feels_[static_cast<size_t>(i)].hover, hovered == i);
        }
        const bool onScrubber = g_store.pointer.Hovered(HitKind::Scrubber) == 0 || g_store.pointer.scrubbing || KeysOn({HitKind::Scrubber, 0});
        scrubGrow_.To(onScrubber ? 1.0f : 0.0f, Springs::kSwell);   // grows with a touch of give

        // Play/pause swap: the old glyph shrinks away and the
        // new one springs up from small. A stale player (just opened) snaps.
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
    // The keys' light on a button is as large as its halo, so all of a kind have the same.
    static RenderCore::Outline Ring(D2D1_POINT_2F c, float halo) { return RenderCore::Round(c, halo - KeyLight::kReach); }
    static constexpr float kThinBar = 2.5f, kThickBar = 4.25f;   // half of how thick the timeline is, and under the pointer or the keys
    void StepSeekMix() {
        seekMix_.To(seekButtons_ ? 1.0f : 0.0f, Springs::kChange);
    }

    // Previous or next, or back and forward by 10 seconds for a browser video. Switching between a music app and one, the old
    // icons shrink and fade as the new ones grow in.
    void DrawSkipIcon(D2D1_POINT_2F center, bool forward, float opacity, float press) {
        const float m = Clamp(seekMix_, 0.0f, 1.0f), base = 1.0f - PointerMotion::kSink * press;
        if (m < 0.996f) {
            core_.glyphs_.FillTransportGlyph(ShapeOf(forward ? Icons::kNext : Icons::kPrevious), center, base * (1.0f - 0.25f * m), opacity * (1.0f - m));
        }
        if (m > 0.004f) {
            core_.glyphs_.FillTransportGlyph(ShapeOf(forward ? Icons::kSeekForward : Icons::kSeekBack), center, base * (0.75f + 0.25f * m), opacity * m);
        }
    }

    // Shuffle and repeat: a dim bare icon when off; when on, full white over a soft round fill. It eases, and fades in and out
    // as the source gains or loses support. Returns how large and how solid the icon is; not at all once it has gone.
    struct ModeButton { Animated on, shown; };
    struct ModeLook { float scale = 0.0f, opacity = 0.0f; };
    ModeLook DrawModeButton(D2D1_POINT_2F c, Button button, ModeButton& mode, bool supported, bool on) {
        const float m = mode.on.To(on ? 1.0f : 0.0f, PointerMotion::kHover);
        const float vis = Clamp(mode.shown.To(supported ? 1.0f : 0.0f, PointerMotion::kHover), 0.0f, 1.0f);
        if (vis < 0.004f) return {};
        const float hover = FeelOf(button).hover, press = FeelOf(button).press;
        const float grow = 0.7f + 0.3f * vis;   // appears and leaves with a scale as well as a fade
        DrawHalo(c, MediaLayout::kSmallHaloRadius * grow, std::max(Fill::kButton * m, HaloOf(hover, press)), press, vis);
        const float rest = 0.60f + 0.25f * hover;
        return {grow * (1.0f - PointerMotion::kSink * press), (rest + (1.0f - rest) * m) * vis};
    }

    // The soft circle behind a button, which the pointer brings up.
    static float HaloOf(float hover, float press) { return std::max(Fill::kCard * hover, MediaLayout::kPressedHalo * press); }
    void DrawHalo(D2D1_POINT_2F c, float radius, float strength, float press, float shown = 1.0f) {
        if (strength > 0.003f) core_.FillCircle(c, radius * (1.0f - PointerMotion::kSink * press), IslandUI::White(strength * shown));
    }

    // The speaker button at the left end of the row. Click: mute or unmute. Hover: the volume slider.
    void DrawMuteButton(const AudioState& audio, D2D1_POINT_2F c) {
        speaker_.Update(audio.level.Shown(), audio.muted.Shown());
        const Feel& feel = feels_[kSpeaker];
        const float hover = std::max(feel.hover.value, volume_.open > 0.5f ? 0.6f : 0.0f), press = feel.press;
        DrawHalo(c, MediaLayout::kSmallHaloRadius, HaloOf(hover, press), press);
        constexpr float kPxPerUnit = 0.73f;   // matches shuffle and repeat
        speaker_.Draw(core_, c, kPxPerUnit * (1.0f - PointerMotion::kSink * press), 0.60f + 0.25f * hover);
    }
    static constexpr float kButtonsGone = 0.40f;       // how far it has opened when the buttons it replaces are gone
    static constexpr double kVolumeRest = 0.15;        // seconds on the speaker before it opens
    static constexpr float kBarGap = 8.0f;             // from the timeline or the slider to the figures beside it
    // Hovering the speaker opens a slider across the controls row, with the level as a percentage at the right end. The
    // transport drifts aside and is gone before the slider comes in, stretching out from the speaker as one piece. It
    // stays open while the pointer is on the speaker or the slider, and closes shortly after it leaves.
    float StepVolumeSlider(const AudioState& audio, double now) {
        const bool dragging = audio.dragging;
        // The output menu (right-click) holds it open a moment after a pick, so the new device's level glides in.
        const bool held = now < g_store.pointer.volumeHoldUntil;
        const bool keys = KeysOn({HitKind::Volume, 0}) || (g_store.keys.volume && KeysOn({HitKind::Transport, kSpeaker}));
        if (std::exchange(volumeKeys_, keys) && !keys && g_store.keys.browsing) volume_.hotAt = -10.0;   // Tab never leaves by accident
        const bool hot = g_store.pointer.Hovered(HitKind::Volume) >= 0 || dragging || held || keys;
        if (held) KeepAnimating();
        const float open = volume_.Step(hot, g_store.pointer.Hovered(HitKind::Transport) == kSpeaker, kVolumeRest);
        const float level = Clamp(audio.level.Shown(), 0.0f, 1.0f);
        volumeGrow_.To(g_store.pointer.Hovered(HitKind::Volume) >= 0 || dragging || KeysOn({HitKind::Volume, 0}) ? 1.0f : 0.0f, Springs::kSwell);
        volumeShown_.Glide(level, dragging, HoverReveal::kAway);
        volumeMuted_.To(audio.muted.Shown() ? 1.0f : 0.0f, 0.36f);   // along with the speaker's cross
        return open;
    }
    // The bar is right under the timeline, as long as that, with the figures under the time that is left.
    void DrawVolumeSlider(IslandUI::Ui& ui, float from, float trackL, float trackR, float cy, float open) {
        const float shown = SmoothStep01((open - kButtonsGone) / (1.0f - kButtonsGone));
        if (shown < 0.004f) return;
        constexpr float kFigures = 13.0f, kRoom = 40.0f;
        const float stretch = 0.80f + 0.20f * (ReduceMotion() ? 1.0f : shown), shownR = trackL + (trackR - trackL) * stretch;
        const float thick = 6.0f + 3.0f * Clamp(static_cast<float>(volumeGrow_), 0.0f, 1.2f);
        const float level = Clamp(volumeShown_.shown, 0.0f, 1.0f);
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
        IslandUI::Text(ui, pct, kFigures, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(shownR + kBarGap, middle - 10.0f, shownR + kBarGap + kRoom, middle + 10.0f),
                       IslandUI::White((0.85f - 0.40f * muted) * shown), DWRITE_TEXT_ALIGNMENT_LEADING,
                       DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
        if (open > 0.5f) {
            core_.AddHit(HitKind::Volume, 0, D2D1::RectF(trackL, cy - 16.0f, trackR, cy + 16.0f), 0, RenderCore::Outline{D2D1::RectF(trackL, cy - 4.5f, trackR, cy + 4.5f), 4.5f});
            core_.AddHit(HitKind::Volume, 1, D2D1::RectF(trackR, cy - 16.0f, trackR + kBarGap + kRoom, cy + 16.0f));   // hover only
            core_.AddHit(HitKind::Volume, 1, D2D1::RectF(from, cy - 16.0f, trackL, cy + 16.0f));   // and the way over from the speaker
        }
    }

    // Previous, play and next: bare white icons, with one size of halo for all three. A press shrinks the icon.
    void DrawMediaButton(D2D1_POINT_2F center, Button button) {
        const float press = FeelOf(button).press, hover = FeelOf(button).hover;
        DrawHalo(center, MediaLayout::kButtonHaloRadius, HaloOf(hover, press), press);
        if (button != Button::PlayPause) return DrawSkipIcon(center, button == Button::Next, 0.94f + 0.06f * hover, press);
        // Swap: 0.1 s for the old icon to shrink and dim, then the new one springs up from 45% with a touch of overshoot.
        const float st = playIconAt_ >= 0.0 ? MotionSince(playIconAt_, g_frame.now) : 10.0f;
        constexpr float kOut = 0.10f;
        if (st < kOut) {
            const float u = SmoothStep01(st / kOut);
            DrawPlayPauseIcon(center, playIcon_, 1.0f - 0.75f * u, press, 1.0f - 0.7f * u);   // the one that goes
        } else {
            const float v = st - kOut;
            const float grow = 0.45f + 0.55f * SpringCurve(v, 0.30f, 0.70f);
            const float fade = 0.4f + 0.6f * SmoothStep01(Clamp(v / 0.12f, 0.0f, 1.0f));
            DrawPlayPauseIcon(center, !playIcon_, fade, press, st >= 9.0f ? 1.0f : grow);
        }
    }
    void DrawPlayPauseIcon(D2D1_POINT_2F center, bool play, float opacity, float press, float scale) {
        core_.glyphs_.FillTransportGlyph(ShapeOf(play ? Icons::kPlay : Icons::kPause), center, scale * (1.0f - PointerMotion::kSink * press), opacity);
    }

    // The title over the artist, beside the cover. There is one of each for the player and the lyrics, and `mix` takes them
    // from the one place to the other along with the cover. The title also makes the trip from the pill and back. Until the
    // player is opaque it does so outside of it: `onItsWay` draws that title and nothing else.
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
        // The middle of the cover, on its way too. The pair is centred on it by its ink: title cap top to artist baseline.
        const float mid = between(rect.top + MediaLayout::kArtInsetY + MediaLayout::kArtSize * 0.5f,
                                  rect.top + LyricsPaneLayout::kArtTop + LyricsPaneLayout::kArtSize * 0.5f);
        // Beside the small cover both are a pixel smaller. A title without an artist, as browsers often have, is centred on
        // the cover, and makes room when the switcher opens under it.
        constexpr float kTitleLine = 21.0f, kArtistLine = 20.0f;
        const float titleScale = between(1.0f, 14.0f / 15.0f), artistScale = between(1.0f, 13.0f / 14.0f);
        const auto titleTop = [&](bool alone) {
            return mid + (alone ? between(-10.9f - 8.1f * switcher, -10.2f) : between(-19.0f, -17.6f));
        };
        const float artistTop = mid + between(2.0f, 1.0f);

        const bool travels = trip.by > 0.5f && trip.at != 1.0f;
        const auto along = [&](float pill, float player) { return travels ? pill + (player - pill) * trip.at : player; };
        // 1 for a text that is too long for its room, and in between while it goes from a place where it is to one where it
        // isn't. The room counts as it will be, however narrow the island still is.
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
            // What isn't going to be cut off isn't cut off on the way there either.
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
            const float scrolls = Clamp(along(trip.length > trip.right - trip.left ? 1.0f : 0.0f, tooLong(titleWidth, 14.0f / 15.0f)), 0.0f, 1.0f);
            draw(titleLeft, along(trip.right, right), titleY, kTitleLine, titleSize, dx, SystemColor::kLabel, along(trip.opacity, 0.96f) * alpha * titleShown, 28.0f,
                 titleCache, {scrolls, along(1.0f / kPillTitleScale, 1.0f), leaving ? Marquee::Frozen : Marquee::Title});
            if (onItsWay) return;
            // The switcher opens in the artist's place. On the way from the pill the artist keeps to the title.
            if (artist.empty()) return;
            const float artistWidth = core_.titles_.MeasureMarquee(artist, artistFmt, kArtistLine, artistCache);
            draw(titleLeft, right, artistTop + titleY - titleHome, kArtistLine, artistScale, dx, SystemColor::kSecondaryLabel,
                 kQuieter * (1.0f - switcher) * alpha, 24.0f, artistCache, {tooLong(artistWidth, 13.0f / 14.0f), 1.0f, leaving ? Marquee::Frozen : Marquee::Own});
        };

        // On a song change the old pair slides out and fades while the new one slides in, in the direction of the skip.
        // One without a title has the app's name.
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
    static float Between(float player, float lyrics, float mix) { return player + (lyrics - player) * mix; }
    // While the volume slider is open the rest of its row fades and drifts right, out of its way.
    struct MakesWay {
        float away, push;
        explicit MakesWay(float volumeOpen) : away(SmoothStep01(volumeOpen / kButtonsGone)), push(ReduceMotion() ? 0.0f : 18.0f * away) {}
    };

    // While the island is still small, DrawMusicIsland draws the cover: it is never drawn twice.
    void DrawCover(const AppState& state, double now, const PlayerFrame& f, float switcher) {
        const Box art(f.expandedArtRect);
        // Paused, it sinks back and dims a little.
        const float size = core_.cover_.artPause_.value, radius = f.expandedArtRadius * size, dim = CoverArt::PausedArtDim(size, f.artMorph);
        const D2D1_RECT_F shown = Around(art.Centre(), art.W() * 0.5f * size, art.H() * 0.5f * size);
        core_.cover_.DrawAlbumArt(*state.media, shown, now, radius);
        if (dim > 0.005f) core_.FillRound(shown, radius, IslandUI::Black(dim));
        // The playing app's icon on its corner.
        core_.cover_.DrawSourceBadge(*state.media, {art.right - MediaLayout::kBadgeInsetX, art.bottom - MediaLayout::kBadgeInsetY},
                                     MediaLayout::kBadgeRadius + 1.2f * switcher, Clamp(1.0f - 4.0f * f.lyricsPaneMix, 0.0f, 1.0f), now);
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
                core_.wave_.Draw(state.media->playing.Shown(), core_.cover_.Colours(),
                                 D2D1::RectF(right - MediaLayout::kWaveWidth, art.Centre().y - 10.0f, right, art.Centre().y + 10.0f));
                if (canSwitch) DrawSwitcher(state, art, switcher);
            }
        }
        DrawLyricsPane(state, rect, settings, now, f.lyricsPaneMix);
        DrawSongText(state, rect, now, f.lyricsPaneMix, switcher, f.title, f.drawsCover);
    }

    // The other sources, in a row that slides out from the cover as it fades in. Its first icon lines up with the title.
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

    // Where the song is, from 0 to 1, gliding to a skip or a click. `seconds`: the same to be read, without the glide.
    float StepProgress(const State& media, double duration, double& seconds) {
        seconds = std::clamp(ShownPositionSec(media), 0.0, duration);
        const bool dragged = g_store.pointer.scrubbing;
        float progress = duration > 0.0 ? static_cast<float>(seconds / duration) : 0.0f;
        if (dragged) {
            progress = Clamp(g_store.pointer.scrubDragFraction, 0.0f, 1.0f);
            seconds = duration * progress;
        }
        const bool grabbed = !std::exchange(scrubHeld_, dragged) && dragged;
        const bool leapt = !dragged && std::fabs(progress - scrubLast_) * duration > 0.7;
        scrubLast_ = progress;
        return scrubShown_.Ride(progress, grabbed || leapt);
    }
    void DrawTimeline(const AppState& state, const D2D1_RECT_F& rect, const Settings& settings, double now, float mix, float volumeOpen) {
        if (state.media->playing.Shown()) KeepAnimatingGently();
        const double duration = std::max(0.0, static_cast<double>(state.media->endTicks) / 10000000.0);
        double seconds = 0.0;
        const float progress = StepProgress(*state.media, duration, seconds);

        const float y = rect.top + Between(MediaLayout::kScrubberY, LyricsPaneLayout::kRowY, mix);
        const float inset = Between(MediaLayout::kScrubMargin + MediaLayout::kScrubBarLeftInset, LyricsPaneLayout::kBarInset, mix);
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
        DrawTimes({written(times.elapsed), settings.showTotalTime ? written(times.total) : L"-" + written(times.left)}, left, right, y, now);

        // White on a clear track, without a thumb. It gets thicker under the pointer and while it is dragged.
        const float grown = scrubGrow_, half = kThinBar + (kThickBar - kThinBar) * grown;
        const D2D1_RECT_F track = D2D1::RectF(left, y - half, right, y + half);
        core_.FillRound(track, half, IslandUI::White(0.20f + 0.06f * grown));
        const float end = left + (right - left) * progress;
        if (end - left <= 0.5f) return;
        core_.target_->PushAxisAlignedClip(D2D1::RectF(left - 1.0f, track.top - 1.0f, end, track.bottom + 1.0f), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        core_.FillRound(track, half, IslandUI::White(0.92f + 0.08f * grown));
        core_.target_->PopAxisAlignedClip();
    }

    // What has played and what is left, on either side of the timeline.
    void DrawTimes(Times shown, float left, float right, float y, double now) {
        const bool here = timesSeen_.Here();
        if (const double at = core_.titles_.songSwap_.at; at != timesSwapAt_) {
            timesSwapAt_ = at;
            timesBefore_ = here ? times_ : Times{};
        }
        times_ = std::move(shown);
        ScrollingText::SongTextMotion change;
        if (!core_.titles_.SongTextMotionAt(now, change) || timesBefore_.elapsed.empty()) change = {};
        const auto draw = [&](const Times& t, float alpha) {
            if (alpha <= 0.01f) return;
            const auto time = [&](const std::wstring& text, float from, DWRITE_TEXT_ALIGNMENT side) {
                constexpr float kRoom = 52.0f;   // it can grow towards the edge, for a song of an hour or more
                const float low = IslandUI::FiguresBelowMiddle(core_.Kit(), 11, DWRITE_FONT_WEIGHT_NORMAL);
                IslandUI::Text(core_.Kit(), text, 11, DWRITE_FONT_WEIGHT_NORMAL, D2D1::RectF(from, y - low - 10.0f, from + kRoom, y - low + 10.0f),
                               SystemColor::A(SystemColor::kSecondaryLabel, kQuieter * alpha), side, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
            };
            time(t.elapsed, left - kBarGap - 52.0f, DWRITE_TEXT_ALIGNMENT_TRAILING);
            time(t.left, right + kBarGap, DWRITE_TEXT_ALIGNMENT_LEADING);
        };
        if (change.outA > 0.0f) draw(timesBefore_, change.outA);
        draw(times_, change.inA);
    }

    // A button of the row. Under the volume slider only the keys get to it, and that closes the slider.
    void RowHit(HitKind kind, int index, D2D1_POINT_2F c, float reach, float halo, bool covered) {
        if (HitRegion* hit = core_.AddHit(kind, index, Around(c, reach), 0, Ring(c, halo))) hit->outOfSight = covered;
    }

    // Previous, play and next. `live`: they can be clicked, unless they are covered.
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
        const float one = Clamp(repeatOneMix_.To(mode == 1 ? 1.0f : 0.0f, PointerMotion::kHover), 0.0f, 1.0f);
        if (one < 0.996f) core_.glyphs_.FillTransportGlyph(ShapeOf(Icons::kRepeat), repeat, b.scale, b.opacity * (1.0f - one));
        if (one > 0.004f) core_.glyphs_.FillTransportGlyph(ShapeOf(Icons::kRepeatOne), repeat, b.scale, b.opacity * one);
        const auto hit = [&](Button button, D2D1_POINT_2F at) { RowHit(HitKind::Transport, static_cast<int>(button), at, kReach, MediaLayout::kSmallHaloRadius, covered); };
        if (media.shuffleSupported && live) hit(Button::Shuffle, shuffle);
        if (media.repeatSupported && live) hit(Button::Repeat, repeat);
    }

    // Each button records its click area as it is drawn. Beside the lyrics the play buttons are next to the title: they fade
    // out here and in there. The speaker and the lyrics button keep their places.
    void DrawButtonRow(const AppState& state, const D2D1_RECT_F& rect, const Settings& settings, double now, float mix, float volumeOpen) {
        using namespace LyricsPaneLayout;
        const State& media = *state.media;
        const float y = rect.top + Between(MediaLayout::kControlsY, kRowY, mix), middle = (rect.left + rect.right) * 0.5f;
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
            if (settings.lyricsButton) {
                const D2D1_POINT_2F at{rect.right - kBtnInsetRight - kBtnRadius, y};
                // Only for a song that has them. While they are looked for it stays as it was, or it would come and go with
                // every song.
                if (media.FromMusicPlayer()) Lyrics::LyricsOnScreen(state, now);
                if (Lyrics::HasLyrics(state)) songHasLyrics_ = true;
                else if (Lyrics::NoLyricsFor(state)) songHasLyrics_ = false;
                const bool there = media.FromMusicPlayer() && (songHasLyrics_ || g_ui.lyricsOpen);   // the way back from them is always there
                DrawLyricsButton(at, mix, there);
                if (there) RowHit(HitKind::LyricsButton, 0, at, kBtnRadius + kBtnHitPad, MediaLayout::kSmallHaloRadius, covered);
            }
        }
        constexpr float kReach = kBtnRadius + kBtnHitPad, kBarIn = MediaLayout::kScrubMargin + MediaLayout::kScrubBarLeftInset;
        const D2D1_POINT_2F speaker{rect.left + MediaLayout::kOutputInsetLeft + kBtnRadius, y};
        DrawMuteButton(*state.audio, speaker);
        core_.AddHit(HitKind::Transport, kSpeaker, Around(speaker, kReach), 0, Ring(speaker, MediaLayout::kSmallHaloRadius));
        DrawVolumeSlider(core_.IslandUiFor(settings, 1.0f), speaker.x + kReach, rect.left + kBarIn, rect.right - kBarIn, y, volumeOpen);
    }

   public:
    SpringFloat pillClock_;         // 1 while the closed pill has a clock, and a little past that as it arrives
    Presence clockSeen_;
    // The timeline.
    SliderGlide scrubShown_;        // the timeline glides to a click, a skip or a new song
    float scrubLast_ = 0.0f;        // the position it was at, to notice a jump
    bool scrubHeld_ = false;
    // The lyrics.
    static constexpr double kLyricsPatience = 12.0;   // seconds that the pane stays open with nothing to show
    struct Awaited { std::wstring title; double since = 0.0; };
    std::optional<Awaited> lyricsAwaited_;
    bool songHasLyrics_ = true;     // as far as is known
    Times times_, timesBefore_;
    double timesSwapAt_ = -10.0;    // the change they were last kept for
    Presence timesSeen_;
    // The volume slider.
    HoverReveal volume_;
    bool volumeKeys_ = false;   // the keys were on it
    Animated volumeGrow_{0.0f, HoverReveal::kAway};    // track thickening on hover / drag
    Animated volumeMuted_;                             // 1 while muted: the level dims
    SliderGlide volumeShown_;
    Animated lyricsPaneMixLin_ = 0.0f;   // 0 the player .. 1 the lyrics
    // The buttons.
    std::unordered_map<const Icons::Outline*, ComPtr<ID2D1PathGeometry>> shapes_;
    std::array<Feel, kSpeaker + 1> feels_;
    bool seekButtons_ = false;   // this frame's player shows skip 10 instead of previous / next
    Animated seekMix_;           // 0 previous / next .. 1 skip 10; crossfades when the source changes
    ModeButton shuffle_, repeat_;
    Animated repeatOneMix_;      // 0 the list .. 1 this song
    SpeakerIcon speaker_;
    Animated scrubGrow_;         // the timeline thickens on hover and while it is dragged
    bool playIcon_ = false;      // whether it plays, as the play button shows it or is about to
    double playIconAt_ = -1.0;   // when that changed, -1: a while ago
    Presence mediaSeen_;
    // The switcher of sources.
    HoverReveal sources_;             // the switcher beside the cover's app icon
    int dockSlotCount_ = 0;
    Animated dockAt_;   // the slot the white circle is on
    Animated dockHover_[MediaLayout::kDockMaxSlots];
    Animated dockPress_[MediaLayout::kDockMaxSlots];
    Animated dockDot_[MediaLayout::kDockMaxSlots];   // playing dot size, 0 hidden .. 1
    ComPtr<ID2D1Bitmap> dockIconBitmap_[MediaLayout::kDockMaxSlots];
    uint64_t dockIconGen_[MediaLayout::kDockMaxSlots] = {};
};

}  // namespace Media
