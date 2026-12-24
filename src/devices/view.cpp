// The quick toggles tab: a card each for Wi-Fi, Bluetooth, the microphone and the sound, and tall sliders for the
// brightness and the volume. The microphone and sound cards have
// a menu with the devices to choose from, and their round icons mute.
namespace Devices {

class View {
   public:
    explicit View(RenderCore& core) : core_(core) {}
    RenderCore& core_;
    void Draw(const AppState& state, D2D1_RECT_F rect, const Settings& settings, double now) {
        if (rect.right - rect.left <= 1.0f || rect.bottom - rect.top <= 1.0f) return;
        const double again = LookAgainAt(state);
        if (now - g_toggles.refreshedAt.load() > 2.0 || (again > 0.0 && now >= again)) RefreshQuickToggles();
        else if (again > 0.0) DrawAgainAt(again);
        if (!seen_.Here(1.0)) Brightness::Refresh();   // read the level again

        const RenderCore::CardSpace card(core_.target_.Get(), rect);
        IslandUI::Ui& ui = core_.IslandUiFor(settings, 1.0f);
        DrawToggles(state, ui);
    }


   private:
    static constexpr Box kPage{IslandSpacing::kEdge, IslandSpacing::kEdge, 380.0f - IslandSpacing::kEdge, 184.0f - IslandSpacing::kEdge};
    static constexpr float kGap = 8.0f, kRadius = 18.0f;
    Presence seen_;
    std::unordered_map<int, Animated> hover_, press_;
    float Hover(int id) {
        return Clamp(PointerMotion::Hover(hover_[id], id == g_store.pointer.Hovered(HitKind::Toggle)), 0.0f, 1.0f);
    }
    float Press(int id) {
        return Clamp(PointerMotion::Press(press_[id], id == g_store.pointer.Pressed(HitKind::Toggle)), 0.0f, 1.0f);
    }

    void DrawToggles(const AppState& state, IslandUI::Ui& ui) {
        using namespace ToggleHit;
        const AudioState& audio = *state.audio;
        const State& devices = *state.devices;
        const bool muted = audio.muted.Shown();
        const float level = Clamp(audio.level.Shown(), 0.0f, 1.0f);
        const int states[3] = {devices.wifi.Shown(), devices.bluetooth.Shown(), audio.micMuted.Shown()};
        for (int i = 0; i < 3; ++i) on_[i].To(states[i] > 0 ? 1.0f : 0.0f, PointerMotion::kHover);
        on_[kSound].To(muted ? 1.0f : 0.0f, PointerMotion::kHover);
        speaker_.Update(level, muted);

        Box cards = kPage;
        const Box volume = cards.CutRight(40.0f, kGap), brightness = cards.CutRight(40.0f, kGap);
        const auto connected = [](int on, const std::wstring& to) { return on < 0 ? L"Unavailable" : on == 0 ? L"Off" : to.empty() ? L"On" : to; };
        const auto device = [](bool off, const std::wstring& name) { return off ? L"Muted" : name.empty() ? L"None" : name; };
        for (int i = 0; i < 4; ++i) {
            const bool present = i == kSound || states[i] >= 0;
            const float on = Clamp(on_[i], 0.0f, 1.0f), sink = Press(i);
            const Box card = Cell(cards, 2, 2, i, kGap);
            const D2D1_POINT_2F round{card.left + 25.0f, card.Centre().y};
            D2D1_MATRIX_3X2_F old;
            core_.target_->GetTransform(&old);
            core_.target_->SetTransform(D2D1::Matrix3x2F::Scale(1.0f - 0.5f * PointerMotion::kSink * sink, 1.0f - 0.5f * PointerMotion::kSink * sink, card.Centre()) * old);
            core_.FillRound(card, kRadius, IslandUI::White(Fill::kCard + (present ? Fill::kHover * Hover(i) : 0.0f)));

            // The round part: blue is on, red is muted. On those two cards it is a button of its own.
            const int mute = i == kSound ? kMute : i == kMic && present ? kMicMute : -1;
            const float own = mute >= 0 ? Hover(mute) : 0.0f, size = mute >= 0 ? 1.0f - PointerMotion::kSink * Press(mute) : 1.0f;
            const D2D1_COLOR_F lit = i >= kMic ? SystemColor::kRed : SystemColor::kBlue;
            core_.FillCircle(round, 15.0f * size, present ? IslandUI::Mix(IslandUI::White(Fill::kButton + Fill::kHover * own), lit, on) : IslandUI::White(0.06f));
            const float slash = !present ? 0.0f : i == kMic ? on : 1.0f - on, solid = present ? 1.0f : 0.35f;
            const int signal = devices.wifiSignal;
            if (i == kSound) speaker_.Draw(core_, round, kIcon / 24.0f * size, 1.0f);
            else if (i == kWifi && present && slash <= 0.0f && signal >= 0) DrawWifiBars(round, signal >= 75 ? 4 : signal >= 50 ? 3 : signal >= 25 ? 2 : 1);
            else DrawToggleGlyph(i, round, solid, slash, size);

            static constexpr const wchar_t* kNames[4] = {L"Wi-Fi", L"Bluetooth", L"Mic", L"Sound"};
            const Box words{card.left + 48.0f, card.top, card.right - 6.0f, card.bottom};
            IslandUI::Text(ui, kNames[i], 13, DWRITE_FONT_WEIGHT_SEMI_BOLD, words.Moved(0.0f, -8.0f), IslandUI::White(present ? Ink::kPrimary : 0.45f));
            const std::wstring status = i == kWifi ? connected(states[i], devices.wifiName) : i == kBluetooth ? connected(states[i], devices.bluetoothName)
                                      : i == kMic ? (present ? device(states[i] > 0, audio.inputs.Name()) : L"No mic") : device(muted, audio.outputs.Name());
            DrawStatus(ui, i, status, on > 0.5f, words.Moved(0.0f, 9.0f), SystemColor::kSecondaryLabel);
            core_.target_->SetTransform(old);
            if (present) core_.AddHit(HitKind::Toggle, i, card, 0, RenderCore::Outline{card, kRadius});
            if (mute >= 0) core_.AddHit(HitKind::Toggle, mute, Around(round, 19.0f));
        }

        brightnessShown_.Glide(devices.brightness.Shown() / 100.0f, devices.brightnessDrag);
        volumeShown_.Glide(level, audio.dragging);
        const float bright = Clamp(brightnessShown_.shown, 0.0f, 1.0f), dim = Clamp(volumeMuted_.To(muted ? 1.0f : 0.0f, 0.36f), 0.0f, 1.0f);
        DrawSlider(ui, kBrightness, brightness, bright, 0.93f, [&](D2D1_POINT_2F c, const D2D1_COLOR_F& ink) { DrawSun(c, bright, ink); });
        DrawSlider(ui, kVolume, volume, Clamp(volumeShown_.shown, 0.0f, 1.0f), 0.93f - 0.54f * dim,
                   [&](D2D1_POINT_2F c, const D2D1_COLOR_F& ink) { speaker_.Draw(core_, c, 18.0f / 24.0f, 1.0f, ink); });
    }
    Animated on_[4], volumeMuted_;   // the microphone and the sound are on when they are muted
    SliderGlide brightnessShown_, volumeShown_;
    static constexpr float kIcon = 17.0f;

    // A capsule that fills from the bottom. The icon is dark over the fill and light over the track, also while the
    // fill's edge is behind it.
    template <typename Icon>
    void DrawSlider(IslandUI::Ui& ui, int id, const Box& track, float level, float strength, const Icon& icon) {
        const float radius = track.W() * 0.5f, edge = track.bottom - track.H() * level;
        core_.FillRound(track, radius, IslandUI::White(Fill::kButton + Fill::kHover * Hover(id)));
        const D2D1_POINT_2F c{track.Centre().x, track.bottom - radius};
        const std::wstring percent = std::format(L"{}%", std::lround(level * 100.0f));
        const auto part = [&](float top, float bottom, const D2D1_COLOR_F& ink, const D2D1_COLOR_F& quiet, bool filled) {
            if (bottom - top < 0.05f) return;
            core_.target_->PushAxisAlignedClip(D2D1::RectF(track.left, top, track.right, bottom), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            if (filled) core_.FillRound(track, radius, IslandUI::White(strength));
            icon(c, ink);
            IslandUI::Text(ui, percent, 11.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, Around({c.x, track.top + 18.0f}, track.W() * 0.5f, 8.0f), quiet,
                           DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
            core_.target_->PopAxisAlignedClip();
        };
        part(track.top, edge, IslandUI::White(0.9f), SystemColor::kSecondaryLabel, false);
        part(edge, track.bottom, IslandUI::Black(0.8f), IslandUI::Black(SystemColor::kSecondaryLabel.a), true);
        core_.AddHit(HitKind::Toggle, id, track, 0, RenderCore::Outline{track, radius});
    }
    // Its rays are dots at 0 and grow with the level, and the disc a little with them.
    void DrawSun(D2D1_POINT_2F c, float level, const D2D1_COLOR_F& ink) {
        const float disc = 3.7f + 0.9f * level, from = disc + 2.35f, to = from + 0.05f + 1.95f * level;
        core_.FillCircle(c, disc, ink);
        ID2D1SolidColorBrush* b = core_.AcquireBrush(ink);
        for (int i = 0; b && i < 8; ++i) {
            const float a = static_cast<float>(i) * 0.78539816f, x = std::cos(a), y = std::sin(a);
            core_.target_->DrawLine(D2D1::Point2F(c.x + x * from, c.y + y * from), D2D1::Point2F(c.x + x * to, c.y + y * to), b, 1.4f, core_.RoundEnds());
        }
    }

    // What a card says under its name. Turned on, the new words come up from below and the old ones leave at the top; turned off, back down.
    struct Status {
        std::wstring text, before;
        double at = -10.0;
        float way = 1.0f;
        Presence seen;
    } status_[4];
    void DrawStatus(IslandUI::Ui& ui, int card, const std::wstring& word, bool on, const Box& box, const D2D1_COLOR_F& color) {
        Status& n = status_[card];
        const bool here = n.seen.Here();
        if (n.text != word) {
            n.at = here ? g_frame.now : -10.0;
            n.way = on ? 1.0f : -1.0f;
            n.before = std::exchange(n.text, word);
        }
        const auto put = [&](const std::wstring& text, float dy, float alpha) {
            IslandUI::Text(ui, text, 11, DWRITE_FONT_WEIGHT_NORMAL, box.Moved(0.0f, dy), SystemColor::A(color, alpha));
        };
        const float el = MotionSince(n.at, g_frame.now);
        if (el >= 0.5f) return put(word, 0.0f, 1.0f);
        KeepAnimating();
        const float travel = Shift(6.0f) * n.way, slid = SpringCurve(el, Springs::kSlide);
        put(n.before, -travel * slid, 1.0f - SmoothStep01(el / 0.14f));
        put(word, travel * (1.0f - slid), SmoothStep01((el - 0.04f) / 0.18f));
    }
    SpeakerIcon speaker_;

    // The line through an icon that is off: its ends, half its width, and half the gap it cuts, in the icon's own units.
    struct Slash { float x0, y0, x1, y1, half, gap; };
    static constexpr Slash kSlash = {2.75f, -2.75f, 21.25f, -21.25f, 0.75f, 1.6f};
    static constexpr Slash kBluetoothSlash = {3.17f, 65.86f, 52.56f, 16.47f, 2.2f, 4.66f};
    static constexpr float kPxPerUnit = kIcon / 24.0f, kBluetoothPxPerUnit = 0.26f;

    struct ToggleGlyph {
        ComPtr<ID2D1Geometry> base;        // in SVG units about its centre, y down
        D2D1_POINT_2F s0{}, s1{};          // the slash's ends, same space
        float half = 0.0f, gap = 0.0f;
        float cutT = -1.0f;                // the slash progress `cut` was made for
        ComPtr<ID2D1PathGeometry> cut;     // base minus the slash's gap at cutT
    };
    ToggleGlyph glyphs_[3];
    ComPtr<ID2D1Geometry> wifiBars_[4];   // the middle arc, the inner one, the outer one and the dot, about the whole icon's centre

    // The arcs the signal doesn't reach are dimmed.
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
        static constexpr int kReach[4] = {2, 1, 3, 0};   // how much signal each needs
        for (int k = 0; k < 4; ++k) {
            ID2D1SolidColorBrush* ink = core_.AcquireBrush(IslandUI::White(kReach[k] < lit ? 1.0f : 0.35f));
            if (ink && wifiBars_[k]) core_.target_->FillGeometry(wifiBars_[k].Get(), ink);
        }
    }

    // An open polyline stroked `width` wide with round ends, as a fillable outline.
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

    // Icon i (0 Wi-Fi, 1 Bluetooth, 2 microphone) at c. As
    // `slash` goes 0 -> 1 the slash draws across from the top left, cutting its gap
    // through the glyph as it goes.
    void DrawToggleGlyph(int i, D2D1_POINT_2F c, float alpha, float slash, float size) {
        const float scale = (i == 1 ? kBluetoothPxPerUnit : kPxPerUnit) * size;
        ToggleGlyph* g = Glyph(i);
        ID2D1SolidColorBrush* ink = core_.AcquireBrush(IslandUI::White(Clamp(alpha, 0.0f, 1.0f)));
        if (!g || !ink) return;
        slash = Clamp(slash, 0.0f, 1.0f);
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

}  // namespace Devices
