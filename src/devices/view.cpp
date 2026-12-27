// The quick toggles tab: a card for Wi-Fi, Bluetooth, and the microphone, one for the display, and one for the sound.
// The microphone and the sound have a menu with their devices. Their icons mute.
namespace Devices {

class View {
   public:
    explicit View(RenderCore& core) : core_(core) {}
    RenderCore& core_;
    void Draw(const AppState& state, D2D1_RECT_F rect, const Settings& settings, double now) {
        if (rect.right - rect.left <= 1.0f || rect.bottom - rect.top <= 1.0f) return;
        const double again = LookAgainAt(state);
        if (now >= g_toggles.askedAt + kRefreshSec || (again > 0.0 && now >= again)) RefreshQuickToggles();
        // What was read asks for a frame only if it is news, and the next look comes with a frame.
        const double next = g_toggles.askedAt + kRefreshSec;
        DrawAgainAt(next > now ? next : now + kRefreshSec);   // still at the last one
        if (again > now) DrawAgainAt(again);
        if (!seen_.Here(1.0)) Brightness::Refresh();

        const RenderCore::CardSpace card(core_.target_.Get(), rect);
        IslandUI::Ui& ui = core_.IslandUiFor(settings, 1.0f);
        DrawToggles(state, ui);
    }

   private:
    // @testing
   public:   // the tests look at how it moves
    // @end testing
    static constexpr Box kPage{IslandSpacing::kEdge, IslandSpacing::kEdge, kIslandWidth - IslandSpacing::kEdge, kIslandHeight - IslandSpacing::kEdge};
    static constexpr float kGap = 8.0f, kRadius = kCardRound, kInset = 5.0f;   // kInset: of the rows in their card
    Presence seen_;
    std::unordered_map<int, Animated> hover_, press_;
    float Hover(int id) {
        return std::clamp(PointerMotion::Hover(hover_[id], id == g_store.pointer.Hovered(HitKind::Toggle)), 0.0f, 1.0f);
    }
    float Press(int id) {
        return std::clamp(PointerMotion::Press(press_[id], id == g_store.pointer.Pressed(HitKind::Toggle)), 0.0f, 1.0f);
    }

    void DrawToggles(const AppState& state, IslandUI::Ui& ui) {
        const AudioState& audio = *state.audio;
        const State& devices = *state.devices;
        const bool muted = audio.muted.Shown();
        const int states[3] = {devices.wifi.Shown(), devices.bluetooth.Shown(), audio.micMuted.Shown()};
        // The first reading shows at once: nothing was turned on or off.
        const bool first = std::exchange(read_, devices.read) != devices.read;
        for (int i = 0; i < 3; ++i) {
            const float on = states[i] > 0 ? 1.0f : 0.0f;
            if (first) on_[i] = on;
            else on_[i].To(on, PointerMotion::kHover);
            if (first) status_[i].seen.Forget();
        }
        if (first) status_[ToggleHit::kSound].seen.Forget();
        on_[ToggleHit::kSound].To(muted ? 1.0f : 0.0f, PointerMotion::kHover);
        speaker_.Update(std::clamp(audio.level.Shown(), 0.0f, 1.0f), muted);

        const auto [left, right] = Columns(kPage, {Share(), Share()}, kGap);
        const auto [display, sound] = Rows(right, {Share(), Share()}, kGap);
        for (const Box& card : {left, display, sound}) core_.FillRound(card, kRadius, IslandUI::White(Fill::kCard));
        for (int i = 0; i < 3; ++i) DrawToggle(state, ui, left, i, states[i]);
        DrawDisplay(devices, ui, display);
        DrawSound(audio, ui, sound);
    }
    static std::wstring Connection(const State& devices, int on, const std::wstring& to) {
        return !devices.read ? L"" : on < 0 ? L"Unavailable" : on == 0 ? L"Off" : to.empty() ? L"On" : to;
    }
    static std::wstring DeviceIn(bool muted, const std::wstring& name, const wchar_t* none) { return muted ? L"Muted" : name.empty() ? none : name; }
    // One row of the card on the left. `on`: -1 when it isn't there.
    void DrawToggle(const AppState& state, IslandUI::Ui& ui, const Box& card, int i, int on) {
        using namespace ToggleHit;
        const AudioState& audio = *state.audio;
        const State& devices = *state.devices;
        const bool present = on >= 0, known = present || !devices.read;   // not known yet, it isn't dimmed as if there were none
        const float shown = std::clamp<float>(on_[i], 0.0f, 1.0f);
        const Box row = Cell(card.Inset(kInset, kInset), 1, 3, i, 0.0f);
        const D2D1_POINT_2F round{row.left + 21.0f, row.Center().y};
        const float lit = present ? Hover(i) + 0.4f * Press(i) : 0.0f;
        if (lit > 0.003f) core_.FillRound(row, kRadius - kInset, IslandUI::White(Fill::kHover * lit));

        // Blue is on, red is muted. The microphone's icon is a button of its own.
        const float own = i == kMic ? Hover(kMicMute) : 0.0f, size = i == kMic ? 1.0f - PointerMotion::kSink * Press(kMicMute) : 1.0f - 0.5f * PointerMotion::kSink * Press(i);
        core_.FillCircle(round, 14.0f * size, present ? IslandUI::Mix(IslandUI::White(Fill::kButton + Fill::kHover * own), i == kMic ? SystemColor::kRed : SystemColor::kBlue, shown) : IslandUI::White(0.06f));
        const float slash = !present ? 0.0f : i == kMic ? shown : 1.0f - shown, solid = present ? 1.0f : 0.35f;
        const int signal = devices.wifiSignal;
        if (i == kWifi && present && slash <= 0.0f && signal >= 0) DrawWifiBars(round, signal >= 75 ? 4 : signal >= 50 ? 3 : signal >= 25 ? 2 : 1);
        else DrawToggleGlyph(i, round, solid, slash, size);

        static constexpr const wchar_t* kNames[3] = {L"Wi-Fi", L"Bluetooth", L"Microphone"};
        // The arrow says that the microphone has a menu.
        const bool menu = i == kMic && present;
        const D2D1_POINT_2F arrow{card.right - kArrowIn, row.Center().y};
        const Box words{row.left + 44.0f, row.top, menu ? arrow.x - 7.0f : row.right - 6.0f, row.bottom};
        IslandUI::Text(ui, kNames[i], 13, DWRITE_FONT_WEIGHT_SEMI_BOLD, words.Moved(0.0f, -7.5f), IslandUI::White(known ? Ink::kPrimary : 0.45f));
        const std::wstring status = i == kWifi ? Connection(devices, on, devices.wifiName) : i == kBluetooth ? Connection(devices, on, devices.bluetoothName)
                                  : present ? DeviceIn(on > 0, audio.inputs.Name(), L"No microphone") : devices.read ? L"No microphone" : L"";
        DrawStatus(ui, i, status, shown > 0.5f, words.Moved(0.0f, 8.0f), SystemColor::kSecondaryLabel);
        if (menu) DrawChevron(arrow, IslandUI::Mix(SystemColor::kSecondaryLabel, IslandUI::White(Ink::kPrimary), std::clamp(lit, 0.0f, 1.0f)));
        if (present) core_.AddHit(HitKind::Toggle, i, row, 0, RenderCore::Whole(row, kRadius - kInset));
        if (i == kMic && present) core_.AddHit(HitKind::Toggle, kMicMute, Around(round, 17.0f), 0, RenderCore::Round(round, 14.0f));
    }
    // Of the display and the sound: the name, and the room beside it and for the slider.
    struct Parts { Box head, slider; };
    static Parts DrawName(IslandUI::Ui& ui, const Box& card, const wchar_t* name) {
        const Box in{card.left + 12.0f, card.top + 9.0f, card.right - 12.0f, card.bottom - 10.0f}, head = in.Top(18.0f);
        IslandUI::Text(ui, name, 13, DWRITE_FONT_WEIGHT_SEMI_BOLD, head, IslandUI::White(Ink::kPrimary));
        return {head, in.Bottom(22.0f)};
    }
    void DrawDisplay(const State& devices, IslandUI::Ui& ui, const Box& card) {
        const float level = devices.brightness.Shown() / 100.0f;
        if (std::exchange(brightnessRead_, devices.brightnessRead) != devices.brightnessRead) brightnessShown_.Snap(level);   // the first reading
        brightnessShown_.Glide(level, devices.brightnessDrag);
        const float bright = std::clamp<float>(brightnessShown_.shown, 0.0f, 1.0f);
        DrawSlider(ui, ToggleHit::kBrightness, DrawName(ui, card, L"Display").slider, bright, 0.93f, [&](D2D1_POINT_2F c, const D2D1_COLOR_F& ink) { DrawSun(c, bright, ink); });
    }
    void DrawSound(const AudioState& audio, IslandUI::Ui& ui, const Box& sound) {
        using namespace ToggleHit;
        const bool muted = audio.muted.Shown();
        volumeShown_.Glide(std::clamp(audio.level.Shown(), 0.0f, 1.0f), audio.dragging);
        const float loud = std::clamp<float>(volumeShown_.shown, 0.0f, 1.0f);
        const float dim = std::clamp(volumeMuted_.To(muted || audio.outputs.Name().empty() ? 1.0f : 0.0f, Springs::kCross.response), 0.0f, 1.0f);   // without an output, there is no volume either

        // What stands beside a name is smaller, and on the same baseline.
        const float drop = IslandUI::BaselineFromMiddle(ui, 13, DWRITE_FONT_WEIGHT_SEMI_BOLD) - IslandUI::BaselineFromMiddle(ui, 11, DWRITE_FONT_WEIGHT_NORMAL);
        const auto [soundHead, volume] = DrawName(ui, sound, L"Sound");
        const float name = IslandUI::WidthOf(ui, L"Sound", 13, DWRITE_FONT_WEIGHT_SEMI_BOLD), lit = Hover(kSound) + 0.4f * Press(kSound);
        const Box output{sound.left + 5.0f, sound.top + 5.0f, sound.right - 5.0f, soundHead.bottom + 4.0f};
        if (lit > 0.003f) core_.FillRound(output, output.H() * 0.5f, IslandUI::White(Fill::kHover * lit));
        const D2D1_COLOR_F quiet = IslandUI::Mix(SystemColor::kSecondaryLabel, IslandUI::White(Ink::kPrimary), std::clamp(lit, 0.0f, 1.0f));
        const Box says = Box{soundHead.left + name + 8.0f, soundHead.top, soundHead.right - 10.0f, soundHead.bottom}.Moved(0.0f, drop);
        DrawStatus(ui, kSound, DeviceIn(muted, audio.outputs.Name(), L"No output"), muted, says, quiet, DWRITE_TEXT_ALIGNMENT_TRAILING);
        DrawChevron({sound.right - kArrowIn, soundHead.Center().y + drop}, quiet);
        core_.AddHit(HitKind::Toggle, kSound, output, 0, RenderCore::Whole(output, output.H() * 0.5f));
        const float size = 1.0f - PointerMotion::kSink * Press(kMute);
        DrawSlider(ui, kVolume, volume, loud, 0.93f - 0.54f * dim, [&](D2D1_POINT_2F c, const D2D1_COLOR_F& ink) {
            speaker_.Draw(core_, c, 15.0f / 24.0f * size, 1.0f, ink);
        });
        // A click on the speaker mutes; a drag moves the slider.
        const D2D1_POINT_2F speaker = IconOn(volume);
        core_.AddHit(HitKind::Toggle, kMute, Around(speaker, 11.0f), 0, RenderCore::Round(speaker, 11.0f));
    }
    bool read_ = false, brightnessRead_ = false;   // as in the state, when it was drawn last
    Animated on_[4], volumeMuted_;   // the microphone and the sound are on when they are muted
    SliderGlide brightnessShown_, volumeShown_;
    static constexpr float kIcon = 16.0f;
    static constexpr float kFiguresPx = 10.0f;
    static constexpr float kArrowIn = 15.0f;   // from the right edge of its card

    // The icon on a slider, and how far the fill reaches: at 0 it still surrounds the icon.
    static constexpr float kIconIn = 14.0f;
    static D2D1_POINT_2F IconOn(const Box& track) { return {track.left + kIconIn, track.Center().y}; }
    static float FillTo(const Box& track, float level) { return track.left + 2.0f * kIconIn + (track.W() - 2.0f * kIconIn) * level; }
    // A capsule that fills from the left, with its icon at that end and the level at the other. The figures stand
    // out from the fill and from the empty part, also when the fill ends in the middle of one.
    template <typename Icon>
    void DrawSlider(IslandUI::Ui& ui, int id, const Box& track, float level, float strength, const Icon& icon) {
        const float radius = track.H() * 0.5f, to = FillTo(track, level);
        core_.FillRound(track, radius, IslandUI::White(Fill::kButton + Fill::kHover * Hover(id)));
        core_.FillRound(Box{track.left, track.top, to, track.bottom}, radius, IslandUI::White(strength));
        icon(IconOn(track), IslandUI::Black(0.8f));
        const std::wstring figures = std::format(L"{}%", std::lround(level * 100.0f));
        const Box says = Box{track.left, track.top, track.right - (kIconIn - kIcon * 0.5f) - 2.0f, track.bottom}.Moved(0.0f, -IslandUI::FiguresBelowMiddle(ui, kFiguresPx, DWRITE_FONT_WEIGHT_NORMAL));
        const auto put = [&](float from, float until, const D2D1_COLOR_F& ink) {
            if (until <= from) return;
            core_.target_->PushAxisAlignedClip(D2D1::RectF(from, track.top, until, track.bottom), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            IslandUI::Text(ui, figures, kFiguresPx, DWRITE_FONT_WEIGHT_NORMAL, says, ink, DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
            core_.target_->PopAxisAlignedClip();
        };
        put(track.left, to, IslandUI::Black(0.8f));
        put(to, track.right, SystemColor::kSecondaryLabel);
        core_.AddHit(HitKind::Toggle, id, track, 0, RenderCore::Outline{track, radius});
    }
    // The back arrow, turned around. One shape, so its transparency is even.
    void DrawChevron(D2D1_POINT_2F c, const D2D1_COLOR_F& ink) {
        const Transformed turned(core_.target_.Get(), D2D1::Matrix3x2F::Scale(-1.0f, 1.0f, c));
        core_.glyphs_.DrawIcon(FluentGlyphs::kChevronLeft, c, 13.0f, ink);
    }
    // The rays are dots at 0, and grow with the level.
    void DrawSun(D2D1_POINT_2F c, float level, const D2D1_COLOR_F& ink) {
        const float disc = 3.3f + 0.7f * level, from = disc + 2.1f, to = from + 0.05f + 1.4f * level;
        core_.FillCircle(c, disc, ink);
        ID2D1SolidColorBrush* b = core_.AcquireBrush(ink);
        for (int i = 0; b && i < 8; ++i) {
            const float a = static_cast<float>(i) * 0.78539816f, x = std::cos(a), y = std::sin(a);
            core_.target_->DrawLine(D2D1::Point2F(c.x + x * from, c.y + y * from), D2D1::Point2F(c.x + x * to, c.y + y * to), b, 1.3f, core_.RoundEnds());
        }
    }

    // The line under a card's name. New words come up from below when turned on, and from above when turned off.
    struct Status {
        std::wstring text, before;
        double at = -10.0;
        float way = 1.0f;
        Presence seen;
    } status_[4];
    void DrawStatus(IslandUI::Ui& ui, int card, const std::wstring& word, bool on, const Box& box, const D2D1_COLOR_F& color, DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING) {
        Status& n = status_[card];
        const bool here = n.seen.Here();
        if (n.text != word) {
            n.at = here ? g_frame.now : -10.0;
            n.way = on ? 1.0f : -1.0f;
            n.before = std::exchange(n.text, word);
        }
        const auto put = [&](const std::wstring& text, float dy, float alpha) {
            IslandUI::Text(ui, text, 11, DWRITE_FONT_WEIGHT_NORMAL, box.Moved(0.0f, dy), SystemColor::A(color, alpha), align);
        };
        const float el = MotionSince(n.at, g_frame.now);
        if (el >= TextTurn::kSec) return put(word, 0.0f, 1.0f);
        KeepAnimating();
        const TextTurn turn = TextTurn::At(el, 11.0f, n.way);
        put(n.before, turn.goneDy, turn.goneAlpha);
        put(word, turn.dy, turn.alpha);
    }
    SpeakerIcon speaker_;

    // The slash through an icon that is off: its ends, half its width, and half the gap it cuts, in the icon's own
    // units.
    struct Slash { float x0, y0, x1, y1, half, gap; };
    static constexpr Slash kSlash = {2.75f, -2.75f, 21.25f, -21.25f, 0.75f, 1.6f};
    static constexpr Slash kBluetoothSlash = {3.17f, 65.86f, 52.56f, 16.47f, 2.2f, 4.66f};
    static constexpr float kPxPerUnit = kIcon / 24.0f, kBluetoothPxPerUnit = 0.26f;

    struct ToggleGlyph {
        ComPtr<ID2D1Geometry> base;        // in SVG units about its center, y down
        D2D1_POINT_2F s0{}, s1{};          // the slash's ends, same space
        float half = 0.0f, gap = 0.0f;
        float cutT = -1.0f;                // the slash progress `cut` was made for
        ComPtr<ID2D1PathGeometry> cut;     // base minus the slash's gap at cutT
    };
    ToggleGlyph glyphs_[3];
    ComPtr<ID2D1Geometry> wifiBars_[4];   // the middle arc, the inner one, the outer one, and the dot, about the icon's center

    void DrawWifiBars(D2D1_POINT_2F c, int lit) {
        if (!wifiBars_[0]) {
            const std::string_view all = FluentGlyphs::kWifi;
            const SvgPath whole = ParseSvgPath(FluentGlyphs::kWifi);
            size_t start = 0;
            for (int k = 0; k < 4; ++k) {
                size_t end = all.find(" Z", start);
                end = end == std::string_view::npos ? all.size() : end + 2;
                const std::string part(all.substr(start, end - start));
                const SvgPath sub = ParseSvgPath(part.c_str());
                wifiBars_[k] = core_.glyphs_.EmitSvgGlyph(sub.cmds.data(), sub.cmds.size(), whole.cx, whole.cy, 1.0f, 0.0f);
                start = end + 1;
            }
        }
        const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(kPxPerUnit, kPxPerUnit) * D2D1::Matrix3x2F::Translation(c.x, c.y));
        static constexpr int kReach[4] = {2, 1, 3, 0};   // the signal each needs
        for (int k = 0; k < 4; ++k) {
            ID2D1SolidColorBrush* ink = core_.AcquireBrush(IslandUI::White(kReach[k] < lit ? 1.0f : 0.35f));
            if (ink && wifiBars_[k]) core_.target_->FillGeometry(wifiBars_[k].Get(), ink);
        }
    }

    // A polyline stroked `width` wide with round ends, as a fillable outline.
    ComPtr<ID2D1PathGeometry> StrokedOutline(const D2D1_POINT_2F* pts, UINT32 count, float width) {
        ComPtr<ID2D1PathGeometry> line, outline;
        ComPtr<ID2D1GeometrySink> sink;
        if (!core_.d2dFactory_ || FAILED(core_.d2dFactory_->CreatePathGeometry(&line)) || FAILED(line->Open(&sink))) return nullptr;
        sink->BeginFigure(pts[0], D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddLines(pts + 1, count - 1);
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        sink->Close();
        sink.Reset();
        if (FAILED(core_.d2dFactory_->CreatePathGeometry(&outline)) || FAILED(outline->Open(&sink))) return nullptr;
        line->Widen(width, core_.RoundEnds(), nullptr, D2D1_DEFAULT_FLATTENING_TOLERANCE * 0.05f, sink.Get());
        sink->Close();
        return outline;
    }

    ToggleGlyph* Glyph(int i) {
        ToggleGlyph& g = glyphs_[i];
        if (g.base) return &g;
        const SvgPath path = ParseSvgPath(i == 0 ? FluentGlyphs::kWifi : i == 1 ? FluentGlyphs::kBluetooth : FluentGlyphs::kMic);
        const Slash& sl = i == 1 ? kBluetoothSlash : kSlash;
        g.base = core_.glyphs_.EmitSvgGlyph(path.cmds.data(), path.cmds.size(), path.cx, path.cy, 1.0f, 0.0f);
        g.s0 = D2D1::Point2F(sl.x0 - path.cx, path.cy - sl.y0);
        g.s1 = D2D1::Point2F(sl.x1 - path.cx, path.cy - sl.y1);
        g.half = sl.half;
        g.gap = sl.gap;
        return g.base ? &g : nullptr;
    }

    // Icon i (0 Wi-Fi, 1 Bluetooth, 2 microphone) at c. `slash`: 0 -> 1 draws the slash from the top left, cutting its
    // gap as it goes.
    void DrawToggleGlyph(int i, D2D1_POINT_2F c, float alpha, float slash, float size) {
        const float scale = (i == 1 ? kBluetoothPxPerUnit : kPxPerUnit) * size;
        ToggleGlyph* g = Glyph(i);
        ID2D1SolidColorBrush* ink = core_.AcquireBrush(IslandUI::White(std::clamp(alpha, 0.0f, 1.0f)));
        if (!g || !ink) return;
        slash = std::clamp(slash, 0.0f, 1.0f);
        if (slash < 0.002f) slash = 0.0f;
        if (slash > 0.998f) slash = 1.0f;
        const D2D1_POINT_2F end = D2D1::Point2F(g->s0.x + (g->s1.x - g->s0.x) * slash, g->s0.y + (g->s1.y - g->s0.y) * slash);
        if (slash > 0.0f && std::fabs(slash - g->cutT) > 1e-4f) {
            g->cut.Reset();
            g->cutT = slash;
            const D2D1_POINT_2F seg[] = {g->s0, end};
            ComPtr<ID2D1PathGeometry> band = StrokedOutline(seg, 2, g->gap * 2.0f);
            ComPtr<ID2D1GeometrySink> sink;
            if (band && SUCCEEDED(core_.d2dFactory_->CreatePathGeometry(&g->cut)) && SUCCEEDED(g->cut->Open(&sink))) {
                g->base->CombineWithGeometry(band.Get(), D2D1_COMBINE_MODE_EXCLUDE, nullptr,
                                             D2D1_DEFAULT_FLATTENING_TOLERANCE * 0.05f, sink.Get());
                sink->Close();
            } else {
                g->cut.Reset();
            }
        }
        const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(scale, scale) * D2D1::Matrix3x2F::Translation(c.x, c.y));
        core_.target_->FillGeometry(slash > 0.0f && g->cut ? static_cast<ID2D1Geometry*>(g->cut.Get()) : g->base.Get(), ink);
        if (slash > 0.0f) core_.target_->DrawLine(g->s0, end, ink, g->half * 2.0f, core_.RoundEnds());
    }
};

}
