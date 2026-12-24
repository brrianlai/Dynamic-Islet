// Alerts that go by themselves: a new song, notifications, the audio output and Caps Lock.
namespace Alerts {

// The battery on the closed island, for its alert to carry on from. Places are from the middle of the pill.
struct ClosedBattery {
    float icon = 0.0f, text = 0.0f;   // the middle of each
    int percent = 0;
    bool plugged = false;
    D2D1_COLOR_F color{};
};
// How far a battery alert has come, 0..1. The battery stays on the right all the way, or grows there if there was none.
struct Arrival {
    float way = 1.0f;
    std::optional<ClosedBattery> from;

    float At(float closed, float open) const { return closed + (open - closed) * way; }
    float Words() const { return SmoothStep01((way - 0.4f) / 0.5f); }
    float Rise() const { return Shift(6.0f) * (1.0f - Clamp(way, 0.0f, 1.0f)); }
    float Seen() const { return from ? 1.0f : Words(); }   // one that wasn't there waits for the clock to go
    float Swell() const { return from ? 1.0f : At(0.6f, 1.0f); }
};

class View {
   public:
    explicit View(RenderCore& core) : core_(core) {}
    RenderCore& core_;
    // Notification banner in the island: the app icon as a squircle on the
    // left, the title in semibold with how long ago it came at the right, and the message in
    // grey underneath. Long lines fade out.
    void DrawNotification(const AppState& state, D2D1_RECT_F rect) {
        if (rect.bottom - rect.top < 48.0f || rect.right - rect.left < 120.0f) return;
        const auto settings = CurrentSettings();
        IslandUI::Ui& ui = core_.IslandUiFor(*settings, 1.0f);
        const NotificationSnapshot& n = state.alerts->notification;

        const float h = rect.bottom - rect.top;
        const float cy = (rect.top + rect.bottom) * 0.5f;
        const float iconSz = std::min(38.0f, h - 20.0f);
        const float inset = (h - iconSz) * 0.5f;   // same gap above, below and to the left
        const D2D1_RECT_F icon = D2D1::RectF(rect.left + inset, cy - iconSz * 0.5f,
                                             rect.left + inset + iconSz, cy + iconSz * 0.5f);
        const float iconR = iconSz * 0.2237f;      // app-icon corner ratio

        if (n.icon) {
            core_.cover_.DrawRoundedBitmapPixels(*n.icon, icon, iconR, core_.notificationIconBitmap_, notificationIconGeneration_, 1.0f);
        } else {
            core_.FillRound(icon, iconR, IslandUI::White(Fill::kButton));
            core_.glyphs_.DrawIcon(FluentGlyphs::kReminder, D2D1::Point2F((icon.left + icon.right) * 0.5f, cy), iconSz * 0.58f,
                           IslandUI::White(Ink::kPrimary));
        }

        // One that is fading out is drawn from an older state, beside the one that takes its place.
        const float since = n.shownAt < noteShownAt_ ? 10.0f : StepNote(n);
        const float gone = SmoothStep01(since / 0.14f), come = SmoothStep01((since - 0.10f) / 0.24f);

        // Folded stack: the count in a red badge on the icon's corner. It pops as the count goes up.
        if (n.count > 1) {
            const float pop = since < 0.8f ? (n.count == 2 ? 0.0f : 0.72f) + (n.count == 2 ? 1.0f : 0.28f) * SpringCurve(since, Springs::kPop) : 1.0f;
            const Transformed popped(core_.target_.Get(), D2D1::Matrix3x2F::Scale(std::max(pop, 0.01f), std::max(pop, 0.01f), {icon.right - 2.0f, icon.top + 2.0f}));
            const std::wstring label = n.count > 99 ? L"99+" : std::to_wstring(n.count);
            const float bh = 16.0f, bw = std::max(bh, 7.0f + 6.5f * static_cast<float>(label.size()));
            const D2D1_RECT_F badge = D2D1::RectF(icon.right - bw * 0.5f - 2.0f, icon.top - bh * 0.5f + 2.0f,
                                                  icon.right + bw * 0.5f - 2.0f, icon.top + bh * 0.5f + 2.0f);
            if (ID2D1SolidColorBrush* ring = core_.AcquireBrush(IslandUI::Black(1.0f))) {
                const D2D1_RECT_F outer = D2D1::RectF(badge.left - 1.5f, badge.top - 1.5f, badge.right + 1.5f, badge.bottom + 1.5f);
                core_.target_->FillRoundedRectangle(D2D1::RoundedRect(outer, bh * 0.5f + 1.5f, bh * 0.5f + 1.5f), ring);
            }
            core_.FillRound(badge, bh * 0.5f, SystemColor::kRed);
            IslandUI::Text(ui, label, 11, DWRITE_FONT_WEIGHT_SEMI_BOLD, badge, IslandUI::White(1.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        }

        // Title: the sender or subject, falling back to the app's name. The
        // message line falls back to the app's name when there is no body.
        const Words now = WordsOf(n);
        const float tx = icon.right + 12.0f;
        const float right = rect.right - 18.0f;
        constexpr float kStampW = 30.0f;
        const float titleTop = now.body.empty() ? cy - 10.0f : cy - 19.0f;
        IslandUI::Text(ui, NotificationAge(n.arrivedAt > 0.0 ? n.shownAt - n.arrivedAt : 0.0), 13, DWRITE_FONT_WEIGHT_NORMAL,
                    D2D1::RectF(right - kStampW, titleTop, right, titleTop + 20.0f), SystemColor::kSecondaryLabel,
                    DWRITE_TEXT_ALIGNMENT_TRAILING);
        const auto words = [&](const Words& w, float alpha, float dy) {
            if (alpha <= 0.003f) return;
            const float top = (w.body.empty() ? cy - 10.0f : cy - 19.0f) + dy;
            IslandUI::Text(ui, w.title, 15, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(tx, top, right - kStampW - 6.0f, top + 20.0f), IslandUI::White(alpha));
            if (!w.body.empty()) IslandUI::Text(ui, w.body, 14, DWRITE_FONT_WEIGHT_NORMAL, D2D1::RectF(tx, cy + 1.0f + dy, right, cy + 20.0f + dy), SystemColor::A(SystemColor::kSecondaryLabel, alpha));
        };
        words(wordsBefore_, 1.0f - gone, 0.0f);
        words(now, come, Shift(3.0f) * (1.0f - come));
    }
    // The two lines of a notification.
    struct Words {
        std::wstring title, body;
        bool operator==(const Words&) const = default;
    };
    static Words WordsOf(const NotificationSnapshot& n) {
        return {!n.title.empty() ? n.title : !n.app.empty() ? n.app : L"Notification", !n.body.empty() ? n.body : !n.title.empty() ? n.app : std::wstring()};
    }
    // Several from one app share a banner: the words of the last one fade into the next one's. How long ago that was.
    float StepNote(const NotificationSnapshot& n) {
        Words now = WordsOf(n);
        if (std::exchange(noteShownAt_, n.shownAt) != n.shownAt) {
            noteCount_ = n.count;
            words_ = std::move(now);
            wordsAt_ = -10.0;
        } else if (n.count != noteCount_ || now != words_) {
            noteCount_ = n.count;
            wordsBefore_ = std::exchange(words_, std::move(now));
            wordsAt_ = g_frame.now;
        }
        const float since = MotionSince(wordsAt_, g_frame.now);
        if (since < 0.8f) KeepAnimating();
        return since;
    }

    // The default output changed: the speaker glyph pops in, the device's name
    // rises in beside it, the way a newly connected device is announced.
    ComPtr<ID2D1PathGeometry> outputPillGlyph_;
    void DrawOutputPill(const AppState& state, D2D1_RECT_F rect) {
        if (rect.bottom - rect.top < 24.0f || rect.right - rect.left < 110.0f) return;
        if (!outputPillGlyph_) outputPillGlyph_ = core_.glyphs_.BuildSvgGlyph(SharedGlyphs::kOutput, 0.30f, 0.0f);
        const float age = MotionSince(state.alerts->output.changedAt, g_frame.now);
        if (age < 0.8f) KeepAnimating();   // keep frames coming through the entrance
        const float cy = (rect.top + rect.bottom) * 0.5f;
        const float appear = SmoothStep01(Clamp(age / 0.16f, 0.0f, 1.0f));
        const float pop = 0.55f + 0.45f * SpringCurve(age, Springs::kPop);
        core_.glyphs_.FillTransportGlyph(outputPillGlyph_.Get(), D2D1::Point2F(rect.left + 26.0f, cy), pop, 0.96f * appear);

        const float st = age - 0.08f;
        const float textAlpha = SmoothStep01(Clamp(st / 0.20f, 0.0f, 1.0f));
        const float rise = 6.0f * (1.0f - SpringCurve(st, Springs::kPick));
        IslandUI::NameInPill(core_.IslandUiFor(*CurrentSettings(), 1.0f), state.alerts->output.name, rect, rise, 0.95f * textAlpha);
    }

    // Fluent keyboard_shift_uppercase's arrow, in the icon's 24-unit grid, y up.
    static constexpr const char* kSvgCapsArrow = "M 13.321 -2.603 C 12.623 -1.799 11.375 -1.799 10.677 -2.603 L 2.432 -12.107 C 1.449 -13.24 2.253 -15.004 3.753 -15.004 L 6.999 -15.004 L 6.999 -17.251 C 6.999 -18.217 7.783 -19.001 8.749 -19.001 L 15.249 -19.001 C 16.216 -19.001 16.999 -18.217 16.999 -17.251 L 16.999 -15.004 L 20.244 -15.004 C 21.744 -15.004 22.549 -13.24 21.566 -12.107 L 13.321 -2.603 Z";
    // Caps Lock: the key glyph that pops in on a
    // spring, lifts (on) or drops (off), and fills or empties; the status word
    // rises in just after it.
    void DrawCapsLock(const AppState& state, D2D1_RECT_F rect) {
        if (rect.bottom - rect.top < 24.0f || rect.right - rect.left < 110.0f) return;
        const bool isOn = state.alerts->capsLock.capsOn;
        const double nowS = g_frame.now;
        const float shown = MotionSince(state.alerts->capsLock.shownAt, nowS);    // the pop-in, once
        const float cy = (rect.top + rect.bottom) * 0.5f;
        const float appear = SmoothStep01(Clamp(shown / 0.16f, 0.0f, 1.0f));

        // On/off is one spring that carries on from wherever it is, so fast presses
        // just turn it around: nothing restarts or jumps. A new pill starts from the
        // other state and fills (or empties) in.
        if (state.alerts->capsLock.shownAt != capsShownAt_) {
            capsShownAt_ = state.alerts->capsLock.shownAt;
            capsFill_ = isOn ? 0.0f : 1.0f;
        }
        const float fill = Clamp(capsFill_.To(isOn ? 1.0f : 0.0f, Springs::kChange), 0.0f, 1.0f);
        if (shown < 0.6f) KeepAnimating();

        // Glyph. The arrow lifts with the fill's speed, so it hops as it turns on and
        // dips as it turns off, then settles.
        const float pop = 0.55f + 0.45f * SpringCurve(shown, Springs::kPop);
        const float hop = Clamp(-0.45f * capsFill_.velocity, -4.0f, 4.0f);
        const float g = 18.0f * pop;
        const float gx = rect.left + 24.0f;
        const float gy = cy;
        const D2D1_COLOR_F ink = IslandUI::White((0.62f + 0.34f * fill) * appear);
        {
            // An arrow over a bar; the arrow carries the hop. The arrow is built once in unit
            // space (a unit is the glyph's size) and placed with a transform.
            if (!capsArrow_) capsArrow_ = core_.glyphs_.BuildSvgGlyph(kSvgCapsArrow, 0.96f / 21.10f, 0.0f);
            if (capsArrow_ && g > 0.01f) {
                const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Translation(0.0f, -0.12f) * D2D1::Matrix3x2F::Scale(g, g) * D2D1::Matrix3x2F::Translation(gx, gy + hop));
                if (ID2D1SolidColorBrush* b = core_.AcquireBrush(core_.WithAlpha(ink, ink.a * fill))) {
                    core_.target_->FillGeometry(capsArrow_.Get(), b);
                }
                if (ID2D1SolidColorBrush* b = core_.AcquireBrush(ink)) {
                    core_.target_->DrawGeometry(capsArrow_.Get(), b, 1.6f / g);
                }
            }
            const D2D1_RECT_F bar = D2D1::RectF(gx - 0.22f * g, gy + 0.36f * g, gx + 0.22f * g, gy + 0.50f * g);
            if (ID2D1SolidColorBrush* b = core_.AcquireBrush(ink)) {
                core_.target_->FillRoundedRectangle(D2D1::RoundedRect(bar, 1.0f, 1.0f), b);
            }
        }

        // Status: "On" in system green and "Off" in secondary grey cross-fade in place
        // with the same spring, so a press mid-change just turns the fade around.
        DrawOnOff(L"Caps Lock", rect, fill, SystemColor::kGreen, appear, SmoothStep01(Clamp((shown - 0.08f) / 0.20f, 0.0f, 1.0f)));
    }

    // The name of what is on or off, beside its glyph, and which of the two it is. `on`: 0..1 while it changes.
    void DrawOnOff(const wchar_t* name, D2D1_RECT_F rect, float on, D2D1_COLOR_F color, float nameIn, float statusIn) {
        // Text, its capitals centred on the glyph: the layout box puts the cap
        // centre at ascent - cap / 2 from its top.
        const RenderCore::CapMetrics capM = core_.CapMetricsFor(core_.textFormat_.Get());
        const float textTop = (rect.top + rect.bottom) * 0.5f - (capM.ascent - 0.5f * capM.cap) * core_.textFormat_->GetFontSize();
        const float tx = rect.left + 44.0f;
        const auto text = [&](const wchar_t* label, D2D1_RECT_F box, D2D1_COLOR_F color) {
            IslandUI::Text(core_.Kit(), label, 14, DWRITE_FONT_WEIGHT_SEMI_BOLD, box, color, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        };
        text(name, D2D1::RectF(tx, textTop, rect.right - 46.0f, textTop + 24.0f), IslandUI::White(Ink::kPrimary * nameIn));
        const D2D1_RECT_F statusRect = D2D1::RectF(rect.right - 44.0f, textTop, rect.right - 12.0f, textTop + 24.0f);
        const float onA = statusIn * SmoothStep01(on), offA = statusIn * (1.0f - SmoothStep01(on));
        if (onA > 0.004f) text(L"On", statusRect, SystemColor::A(color, onA));
        if (offA > 0.004f) text(L"Off", statusRect, SystemColor::A(SystemColor::kSecondaryLabel, offA));
    }

    // A symbol, the title, and the detail on the right. Devices have only their name.
    void DrawStatusPill(const AppState& state, D2D1_RECT_F rect) {
        const StatusSnapshot& s = state.alerts->status;
        if (IsMode(s.kind)) return DrawMode(s, rect);
        if (IsBattery(s.kind)) return DrawBatteryAlert(state, rect);
        if (rect.bottom - rect.top < 24.0f || rect.right - rect.left < 110.0f) return;
        IslandUI::Ui& ui = core_.IslandUiFor(*CurrentSettings(), 1.0f);
        const float age = MotionSince(s.changedAt, g_frame.now);
        if (age < 0.8f) KeepAnimating();
        const float cy = (rect.top + rect.bottom) * 0.5f;
        const float appear = SmoothStep01(Clamp(age / 0.16f, 0.0f, 1.0f));
        const float pop = 0.55f + 0.45f * SpringCurve(age, Springs::kPop);
        const D2D1_POINT_2F gc = D2D1::Point2F(rect.left + 26.0f, cy);
        if (s.kind == StatusKind::Bluetooth) {
            if (!bluetoothGlyph_) {
                const SvgPath p = ParseSvgPath(FluentGlyphs::kBluetooth);
                bluetoothGlyph_ = core_.glyphs_.EmitSvgGlyph(p.cmds.data(), p.cmds.size(), p.cx, p.cy, 0.30f, 0.0f);
            }
            core_.glyphs_.FillTransportGlyph(bluetoothGlyph_.Get(), gc, pop, 0.96f * appear);
        } else {
            core_.glyphs_.DrawIcon(FluentGlyphs::kUsb, gc, 23.0f * pop, IslandUI::White(0.96f * appear));
        }
        const float st = age - 0.08f;
        const float textAlpha = SmoothStep01(Clamp(st / 0.20f, 0.0f, 1.0f));
        const float rise = 6.0f * (1.0f - SpringCurve(st, Springs::kPick));
        IslandUI::NameInPill(ui, s.detail, rect, rise, 0.95f * textAlpha);
    }

    // Do Not Disturb or airplane mode, turned on or off. It moves as Caps Lock does: one spring that turns around if it is changed back.
    void DrawMode(const StatusSnapshot& s, D2D1_RECT_F rect) {
        if (rect.bottom - rect.top < 24.0f || rect.right - rect.left < 110.0f) return;
        const float shown = MotionSince(s.changedAt, g_frame.now);
        if (shown < 0.6f) KeepAnimating();
        if (std::exchange(modeShownAt_, s.changedAt) != s.changedAt) modeOn_ = s.on ? 0.0f : 1.0f;
        const float on = Clamp(modeOn_.To(s.on ? 1.0f : 0.0f, Springs::kChange), 0.0f, 1.0f);
        const float appear = SmoothStep01(Clamp(shown / 0.16f, 0.0f, 1.0f)), pop = 0.55f + 0.45f * SpringCurve(shown, Springs::kPop);
        const float hop = Clamp(-0.45f * modeOn_.velocity, -4.0f, 4.0f);
        const bool moon = s.kind == StatusKind::DoNotDisturb;
        core_.glyphs_.DrawIcon(moon ? FluentGlyphs::kDoNotDisturb : FluentGlyphs::kAirplane, D2D1::Point2F(rect.left + 25.0f, (rect.top + rect.bottom) * 0.5f + hop),
                               20.0f * pop, IslandUI::White((0.62f + 0.34f * on) * appear));
        DrawOnOff(s.title.c_str(), rect, on, moon ? SystemColor::kPurple : SystemColor::kOrange, appear, SmoothStep01(Clamp((shown - 0.08f) / 0.20f, 0.0f, 1.0f)));
    }

    void DrawBatteryAlert(const AppState& state, D2D1_RECT_F rect, const Arrival& come = {}) {
        if (IsLow(state.alerts->status.kind)) DrawLowBattery(state, rect, come);
        else DrawCharging(state, rect, come);
    }

    // What happens on the left, and the battery with its charge on the right.
    void DrawCharging(const AppState& state, const Box& pill, const Arrival& come) {
        constexpr float kText = 14.0f, kIcon = 24.0f;
        const StatusSnapshot& s = state.alerts->status;
        IslandUI::Ui& ui = core_.IslandUiFor(*CurrentSettings(), 1.0f);
        const D2D1_POINT_2F middle = pill.Centre();
        const float width = IslandUI::WidthOf(ui, s.detail, kText, DWRITE_FONT_WEIGHT_SEMI_BOLD, true);
        const float textEnd = pill.right - 16.0f - width * 0.5f, iconEnd = pill.right - 16.0f - width - 17.0f;
        const float text = come.from ? come.At(middle.x + come.from->text, textEnd) : textEnd;
        const float icon = come.from ? come.At(middle.x + come.from->icon, iconEnd) : iconEnd;
        const float part = Clamp(come.way, 0.0f, 1.0f), seen = come.Seen();

        const bool plugged = s.kind == StatusKind::Charging;
        const D2D1_COLOR_F color = SystemColor::A(come.from ? IslandUI::Mix(come.from->color, SystemColor::kGreen, part) : SystemColor::kGreen, seen);
        const float bolt = !come.from || come.from->plugged == plugged ? (plugged ? 1.0f : 0.0f) : plugged ? part : 1.0f - part;
        const float size = come.At(come.from ? kPillBattery : kIcon, kIcon) * come.Swell();
        for (const bool with : {false, true}) {
            const float alpha = with ? bolt : 1.0f - bolt;
            if (alpha > 0.003f) core_.glyphs_.DrawBattery({icon, middle.y}, size, static_cast<float>(s.percent) / 100.0f, with, SystemColor::A(color, alpha));
        }

        // The charge grows from one size to the other as a picture, or its figures would twitch.
        const float zoom = come.from ? come.At(kPillTextPx / kText, 1.0f) : 1.0f;
        const float lift = come.from ? (1.0f - part) * IslandUI::FiguresBelowMiddle(ui, kPillTextPx, DWRITE_FONT_WEIGHT_SEMI_BOLD) : 0.0f;   // as on the closed island
        {
            const Transformed zoomed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(zoom, zoom, {text, middle.y}));
            IslandUI::Text(ui, s.detail, kText, DWRITE_FONT_WEIGHT_SEMI_BOLD, Around({text, middle.y - lift}, width * 0.5f + 4.0f, 10.0f),
                           SystemColor::A(come.from ? IslandUI::Mix(IslandUI::White(0.96f), SystemColor::kGreen, part) : SystemColor::kGreen, seen),
                           DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
        }

        const Box words = Box{pill.left + 20.0f, middle.y - 10.0f, icon - 14.0f, middle.y + 10.0f}.Moved(0.0f, come.Rise());
        IslandUI::Text(ui, s.title, kText, DWRITE_FONT_WEIGHT_SEMI_BOLD, words, IslandUI::White(Ink::kPrimary * come.Words()));
    }

    // A low battery: what is left and what to do about it, and the battery on a red glow. Only the ring around the fill moves.
    // With low power mode on it is a dark battery on yellow, also when that comes on while the alert is up.
    void DrawLowBattery(const AppState& state, D2D1_RECT_F rect, const Arrival& come) {
        const Box pill = rect;
        if (come.way >= 1.0f && (pill.H() < 50.0f || pill.W() < 200.0f)) return;
        const StatusSnapshot& s = state.alerts->status;
        IslandUI::Ui& ui = core_.IslandUiFor(*CurrentSettings(), 1.0f);
        const float age = static_cast<float>(g_frame.now - s.changedAt), appear = come.Words();
        beats_ = BeatsIn(state.alerts->times.toRead);
        if (age < kFirstBeat + kBeatEvery * beats_) KeepAnimating();

        const Box glow = pill.Right(23.0f + 77.0f).Left(77.0f).MiddleRow(50.0f);
        const Box words = Box{pill.left + 30.0f, pill.Centre().y - 19.0f, glow.left - 10.0f, pill.Centre().y + 19.0f}.Moved(0.0f, come.Rise());
        IslandUI::Text(ui, s.title, 15, DWRITE_FONT_WEIGHT_SEMI_BOLD, words.Top(20.0f), IslandUI::White(appear));
        const bool saver = s.kind == StatusKind::LowPower;
        if (age < 0.05f) lowPower_ = saver ? 1.0f : 0.0f;
        const float on = Clamp(lowPower_.To(saver ? 1.0f : 0.0f, 0.45f), 0.0f, 1.0f);
        if (!saver) lowDetail_ = s.detail;
        const auto detail = [&](const std::wstring& text, const D2D1_COLOR_F& color, float alpha) {
            if (alpha > 0.003f) IslandUI::Text(ui, text, 13, DWRITE_FONT_WEIGHT_NORMAL, words.Bottom(18.0f), SystemColor::A(color, alpha * appear));
        };
        detail(lowDetail_, SystemColor::kSecondaryLabel, 1.0f - SmoothStep01(on * 2.0f));
        if (saver) detail(s.detail, SystemColor::kYellow, SmoothStep01(on * 2.0f - 1.0f));

        // The small battery of the closed island turns into the large one on the way.
        const float large = come.from ? SmoothStep01((come.way - 0.15f) / 0.5f) : come.Seen();
        const D2D1_POINT_2F rest = glow.Centre(), at = {come.from ? come.At(pill.Centre().x + come.from->icon, rest.x) : rest.x, rest.y};
        if (come.from) {
            const float gone = 1.0f - SmoothStep01(come.way / 0.35f), text = pill.Centre().x + come.from->text;
            if (large < 1.0f) {
                core_.glyphs_.DrawBattery(at, come.At(kPillBattery, kLargeBattery), static_cast<float>(come.from->percent) / 100.0f, come.from->plugged,
                                          SystemColor::A(come.from->color, 1.0f - large));
            }
            if (gone > 0.003f) IslandUI::PillText(ui, std::format(L"{}%", come.from->percent), Around({text, rest.y}, 24.0f, 10.0f), IslandUI::White(0.96f * gone));
        }
        if (large <= 0.003f) return;
        const float zoom = come.from ? come.At(kPillBattery / kLargeBattery, 1.0f) : come.Swell();
        const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(zoom, zoom, rest) * D2D1::Matrix3x2F::Translation(at.x - rest.x, at.y - rest.y));
        DrawLargeBattery(glow, s.percent, on, large, come.way >= 1.0f ? age : 0.0f);
    }

    // On a red glow with a ring that beats, or dark on yellow in low power mode (`on`).
    void DrawLargeBattery(const Box& glow, int percent, float on, float alpha, float age) {
        const D2D1_COLOR_F red = SystemColor::A(SystemColor::kRed, alpha), light = IslandUI::White(alpha), yellow = SystemColor::A(SystemColor::kYellow, alpha);
        const D2D1_COLOR_F ink = IslandUI::Mix(SystemColor::A(red, 0.45f), IslandUI::Black(alpha), on);
        core_.FillRound(glow, glow.H() * 0.5f, IslandUI::Mix(SystemColor::A(red, 0.19f), yellow, on));
        const Box body = glow.Middle(39.0f, 21.0f).Moved(-1.0f, 0.0f), inner = body.Inset(3.5f, 3.5f);
        core_.FillRound(body, 6.0f, ink);
        core_.FillRound(Box{body.right + 1.8f, body.Centre().y - 3.7f, body.right + 4.2f, body.Centre().y + 3.7f}, 1.2f, ink);
        const Box fill = inner.Left(std::max(5.0f, inner.W() * Clamp(static_cast<float>(percent) / 100.0f, 0.0f, 1.0f)));
        core_.FillRound(fill, 2.6f, IslandUI::Mix(IslandUI::Mix(red, light, 0.42f), yellow, on));

        const Beat beat = ReduceMotion() ? Beat{} : LowBatteryBeat(age, beats_);
        if (beat.ring <= 0.0f || on >= 1.0f) return;
        const float out = 1.0f + 6.5f * beat.open;
        if (ID2D1SolidColorBrush* b = core_.AcquireBrush(SystemColor::A(IslandUI::Mix(red, light, 0.12f), beat.ring * (1.0f - on)))) {
            core_.target_->DrawRoundedRectangle(D2D1::RoundedRect(fill.Inset(-out, -out), 2.6f + out, 2.6f + out), b, 1.4f);
        }
    }

    static constexpr float kPillBattery = 21.0f;    // the icon on the closed island
    static constexpr float kLargeBattery = 47.0f;   // an icon as large as the one on the glow
    ComPtr<ID2D1PathGeometry> bluetoothGlyph_;
    Animated capsFill_, modeOn_;
    double modeShownAt_ = -1.0;
    float beats_ = 1.0f;       // of the low battery alert
    Animated lowPower_;        // the low battery alert: 1 with low power mode on
    std::wstring lowDetail_;   // what it said before that
    double capsShownAt_ = -1.0;
    ComPtr<ID2D1PathGeometry> capsArrow_;
    uint64_t notificationIconGeneration_ = 0;
    double noteShownAt_ = -1.0, wordsAt_ = -10.0;   // the notification that is up, and when its words last changed
    int noteCount_ = 1;
    Words words_, wordsBefore_;
};

}  // namespace Alerts
