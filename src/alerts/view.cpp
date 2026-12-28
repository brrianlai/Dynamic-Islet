// How the alerts look.
namespace Alerts {

// Where the closed island's battery is, for its alert to carry on from. Measured from the middle of the pill.
struct ClosedBattery {
    float icon = 0.0f, text = 0.0f;   // the middle of each
    int percent = 0;
    bool plugged = false;
    D2D1_COLOR_F color{};
};
// How far a battery alert has come, 0..1. The battery stays on the right, or grows there if there was none.
struct Arrival {
    float way = 1.0f;
    std::optional<ClosedBattery> from;

    float At(float closed, float open) const { return closed + (open - closed) * way; }
    float Words() const { return SmoothStep01((way - 0.4f) / 0.5f); }
    float Rise() const { return Shift(6.0f) * (1.0f - std::clamp(way, 0.0f, 1.0f)); }
    float Seen() const { return from ? 1.0f : Words(); }   // one that wasn't there waits for the clock to go
    float Swell() const { return from ? 1.0f : At(0.6f, 1.0f); }
};

class View {
   public:
    explicit View(RenderCore& core) : core_(core) {}
    RenderCore& core_;
    // Notification banner: the app icon on the left, the title with its age, and the message underneath. Long lines
    // fade out.
    void DrawNotification(const AppState& state, D2D1_RECT_F rect) {
        if (rect.bottom - rect.top < 48.0f || rect.right - rect.left < 120.0f) return;
        const auto settings = CurrentSettings();
        IslandUI::Ui& ui = core_.IslandUiFor(*settings, 1.0f);
        const NotificationSnapshot& n = state.alerts->notification;

        const float h = rect.bottom - rect.top;
        const float cy = (rect.top + rect.bottom) * 0.5f;
        const float iconSz = std::min(38.0f, h - 20.0f);
        const float inset = (h - iconSz) * 0.5f;   // same gap above, below, and to the left
        const D2D1_RECT_F icon = D2D1::RectF(rect.left + inset, cy - iconSz * 0.5f,
                                             rect.left + inset + iconSz, cy + iconSz * 0.5f);
        const float iconR = iconSz * 0.2237f;      // app-icon corner ratio

        // One that is fading out is drawn from an older state, beside its replacement.
        const bool leaving = n.shownAt < noteShownAt_;
        if (!leaving) StepNote(n);
        const TextTurn turn = leaving ? TextTurn{} : WordsTurn();

        // The count, in a red badge on the icon's corner. A gap in the icon keeps it clear.
        const float pop = leaving ? 1.0f : std::max(badge_.value, 0.01f);
        const D2D1_MATRIX_3X2_F popped = D2D1::Matrix3x2F::Scale(pop, pop, {icon.right - 2.0f, icon.top + 2.0f});
        const std::wstring label = n.count > 99 ? L"99+" : std::to_wstring(n.count);
        const float bh = 16.0f, bw = std::max(bh, 7.0f + 6.5f * static_cast<float>(label.size()));
        const D2D1_RECT_F badge = Around({icon.right - 2.0f, icon.top + 2.0f}, bw * 0.5f, bh * 0.5f);
        {
            constexpr float kGap = 1.5f;
            std::optional<RenderCore::CutOut> gap;
            if (n.count > 1) gap.emplace(core_, Around({icon.right - 2.0f, icon.top + 2.0f}, bw * 0.5f + kGap, bh * 0.5f + kGap), bh * 0.5f + kGap, popped);
            if (n.icon) {
                core_.images_.DrawRoundedBitmapPixels(*n.icon, icon, iconR, notificationIcon_, 1.0f);
            } else {
                core_.FillRound(icon, iconR, IslandUI::White(Fill::kButton));
                core_.glyphs_.DrawIcon(FluentGlyphs::kReminder, D2D1::Point2F((icon.left + icon.right) * 0.5f, cy), iconSz * 0.58f,
                               IslandUI::White(Ink::kPrimary));
            }
        }
        if (n.count > 1) {
            const Transformed placed(core_.target_.Get(), popped);
            core_.FillRound(badge, bh * 0.5f, SystemColor::kRed);
            IslandUI::Text(ui, label, 11, DWRITE_FONT_WEIGHT_SEMI_BOLD, badge, IslandUI::White(1.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
        }

        // Without a body, the app's name takes the message line.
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
        words(wordsBefore_, wordsFrom_.alpha * turn.goneAlpha, wordsFrom_.dy + turn.goneDy);
        words(now, turn.alpha, turn.dy);
    }
    struct Words {
        std::wstring title, body;
        bool operator==(const Words&) const = default;
    };
    static Words WordsOf(const NotificationSnapshot& n) {
        return {!n.title.empty() ? n.title : !n.app.empty() ? n.app : L"Notification", !n.body.empty() ? n.body : !n.title.empty() ? n.app : std::wstring()};
    }
    // Several from one app share a banner: the last one's words fade into the next one's, and the count hops.
    void StepNote(const NotificationSnapshot& n) {
        const float counted = n.count > 1 ? 1.0f : 0.0f;
        Words now = WordsOf(n);
        if (std::exchange(noteShownAt_, n.shownAt) != n.shownAt) {
            words_ = std::move(now);
            wordsAt_ = -10.0;
            badge_ = counted;
        } else if (n.count != noteCount_ || now != words_) {
            badge_.value = std::min(badge_.value, 0.72f);
            // One that comes while the words still change takes the place of those that aren't there yet, or else goes on
            // from those.
            const TextTurn turn = WordsTurn();
            if (wordsFrom_.alpha * turn.goneAlpha <= turn.alpha) {
                wordsBefore_ = words_;
                wordsFrom_ = turn;
                wordsAt_ = g_frame.now;
            }
            words_ = std::move(now);
        }
        noteCount_ = n.count;
        badge_.To(counted, Springs::kPop);
        if (MotionSince(wordsAt_, g_frame.now) < TextTurn::kSec) KeepAnimating();
    }
    TextTurn WordsTurn() const { return TextTurn::At(MotionSince(wordsAt_, g_frame.now), 15.0f); }

    // Still growing from nothing: no room to draw yet.
    static bool TooSmall(const D2D1_RECT_F& rect) { return rect.bottom - rect.top < 24.0f || rect.right - rect.left < 110.0f; }
    // An arriving icon's size, `age` seconds after.
    static float PopIn(float age) { return 0.55f + 0.45f * SpringCurve(age, Springs::kPop); }
    // A small alert arrives: its icon pops in, and the words rise after it.
    struct Entrance {
        float pop, icon, words, rise;   // `rise`: how far down the words still are
        explicit Entrance(double at) : Entrance(MotionSince(at, g_frame.now)) {
        }

       private:
        explicit Entrance(float age)
            : pop(PopIn(age)), icon(FadeIn(age, Fades::kOut)), words(FadeIn(age, Fades::kFollow)), rise(6.0f * (1.0f - SpringCurve(age - 0.08f, Springs::kPick))) {
            if (age < 0.8f) KeepAnimating();
        }
    };
    // One spring, so quick changes only turn it around. A new alert starts from the other state. The icon hops as it
    // turns on, and dips as it turns off.
    struct OnOff {
        float on = 0.0f, hop = 0.0f;
        float Ink() const { return 0.62f + 0.34f * on; }
        void To(bool turned, double shownAt) {
            if (std::exchange(shownAt_, shownAt) != shownAt) way_ = turned ? 0.0f : 1.0f;
            on = std::clamp(way_.To(turned ? 1.0f : 0.0f, Springs::kChange), 0.0f, 1.0f);
            hop = ReduceMotion() ? 0.0f : std::clamp(-0.45f * way_.velocity, -4.0f, 4.0f);
        }

       private:
        Animated way_;
        double shownAt_ = -1.0;
    };

    // The default output changed: the speaker pops in, and the device's name rises beside it.
    ComPtr<ID2D1PathGeometry> outputPillGlyph_;
    void DrawOutputPill(const AppState& state, D2D1_RECT_F rect) {
        if (TooSmall(rect)) return;
        if (!outputPillGlyph_) outputPillGlyph_ = core_.glyphs_.BuildSvgGlyph(SharedGlyphs::kOutput, 0.30f, 0.0f);
        const Entrance in(state.alerts->output.changedAt);
        core_.glyphs_.FillTransportGlyph(outputPillGlyph_.Get(), D2D1::Point2F(rect.left + 26.0f, (rect.top + rect.bottom) * 0.5f), in.pop, Ink::kPill * in.icon);
        IslandUI::NameInPill(core_.IslandUiFor(*CurrentSettings(), 1.0f), state.alerts->output.name, rect, in.rise, 0.95f * in.words);
    }

    // Fluent keyboard_shift_uppercase's arrow, in the icon's 24-unit grid, y up.
    static constexpr const char* kSvgCapsArrow = "M 13.321 -2.603 C 12.623 -1.799 11.375 -1.799 10.677 -2.603 L 2.432 -12.107 C 1.449 -13.24 2.253 -15.004 3.753 -15.004 L 6.999 -15.004 L 6.999 -17.251 C 6.999 -18.217 7.783 -19.001 8.749 -19.001 L 15.249 -19.001 C 16.216 -19.001 16.999 -18.217 16.999 -17.251 L 16.999 -15.004 L 20.244 -15.004 C 21.744 -15.004 22.549 -13.24 21.566 -12.107 L 13.321 -2.603 Z";
    // The Num Lock key, in a 24-unit grid, y up: the key itself, and the # that is cut out of it.
    static constexpr const char* kSvgNumKey =
        "M 6.25 -3 C 4.455 -3 3 -4.455 3 -6.25 L 3 -17.75 C 3 -19.545 4.455 -21 6.25 -21 L 17.75 -21 C 19.545 -21 21 "
        "-19.545 21 -17.75 L 21 -6.25 C 21 -4.455 19.545 -3 17.75 -3 L 6.25 -3 Z";
    static constexpr const char* kSvgNumSign =
        "M 13.436 -11 L 13.036 -13 L 10.565 -13 L 10.965 -11 L 13.436 -11 Z M 10.898 -7.515 C 11.304 -7.596 11.567 "
        "-7.991 11.486 -8.397 L 11.265 -9.5 L 13.736 -9.5 L 14.015 -8.103 C 14.097 -7.697 14.492 -7.433 14.898 -7.515 "
        "C 15.304 -7.596 15.567 -7.991 15.486 -8.397 L 15.265 -9.5 L 16.25 -9.5 C 16.664 -9.5 17 -9.836 17 -10.25 C "
        "17 -10.664 16.664 -11 16.25 -11 L 14.965 -11 L 14.565 -13 L 15.75 -13 C 16.164 -13 16.5 -13.336 16.5 -13.75 "
        "C 16.5 -14.164 16.164 -14.5 15.75 -14.5 L 14.265 -14.5 L 13.986 -15.898 C 13.904 -16.304 13.509 -16.567 "
        "13.103 -16.486 C 12.697 -16.404 12.434 -16.009 12.515 -15.603 L 12.735 -14.5 L 10.265 -14.5 L 9.986 -15.898 "
        "C 9.904 -16.304 9.509 -16.567 9.103 -16.486 C 8.697 -16.404 8.433 -16.009 8.515 -15.603 L 8.735 -14.5 L 7.75 "
        "-14.5 C 7.336 -14.5 7 -14.164 7 -13.75 C 7 -13.336 7.336 -13 7.75 -13 L 9.036 -13 L 9.436 -11 L 8.25 -11 C "
        "7.836 -11 7.5 -10.664 7.5 -10.25 C 7.5 -9.836 7.836 -9.5 8.25 -9.5 L 9.736 -9.5 L 10.015 -8.103 C 10.097 "
        "-7.697 10.492 -7.433 10.898 -7.515 Z";
    // Caps Lock and Num Lock: the key pops in, lifts (on) or drops (off), and fills or empties. The status word follows.
    void DrawLockKey(const AppState& state, D2D1_RECT_F rect) {
        if (TooSmall(rect)) return;
        const LockKeySnapshot& lock = state.alerts->lockKey;
        const Entrance in(lock.shownAt);
        OnOff& way = lockKeys_[static_cast<int>(lock.key)];
        way.To(lock.on, lock.shownAt);
        const float fill = way.on;
        const D2D1_COLOR_F ink = IslandUI::White(way.Ink() * in.icon);
        const D2D1_POINT_2F at = D2D1::Point2F(rect.left + 24.0f, (rect.top + rect.bottom) * 0.5f + way.hop);
        const bool caps = lock.key == LockKey::Caps;
        if (caps) DrawCapsKey(at, way.hop, in.pop, fill, ink);
        else DrawNumKey(at, in.pop, fill, ink);

        // "On" and "Off" cross-fade on the same spring, so a press halfway turns the fade around.
        DrawOnOff(caps ? L"Caps Lock" : L"Num Lock", rect, fill, SystemColor::kGreen, in.icon, in.words);
    }

    // An arrow over a bar. Built once in unit space and placed with a transform.
    void DrawCapsKey(D2D1_POINT_2F at, float hop, float pop, float fill, const D2D1_COLOR_F& ink) {
        const float g = 18.0f * pop;
        if (!capsArrow_) capsArrow_ = core_.glyphs_.BuildSvgGlyph(kSvgCapsArrow, 0.96f / 21.10f, 0.0f);
        if (capsArrow_ && g > 0.01f) {
            const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Translation(0.0f, -0.12f) * D2D1::Matrix3x2F::Scale(g, g) * D2D1::Matrix3x2F::Translation(at.x, at.y));
            if (ID2D1SolidColorBrush* b = core_.AcquireBrush(core_.WithAlpha(ink, ink.a * fill))) {
                core_.target_->FillGeometry(capsArrow_.Get(), b);
            }
            if (ID2D1SolidColorBrush* b = core_.AcquireBrush(ink)) {
                core_.target_->DrawGeometry(capsArrow_.Get(), b, 1.6f / g);
            }
        }
        // The bar stays put as the arrow hops.
        const float bottom = at.y - hop;
        const D2D1_RECT_F bar = D2D1::RectF(at.x - 0.22f * g, bottom + 0.36f * g, at.x + 0.22f * g, bottom + 0.50f * g);
        if (ID2D1SolidColorBrush* b = core_.AcquireBrush(ink)) {
            core_.target_->FillRoundedRectangle(D2D1::RoundedRect(bar, 1.0f, 1.0f), b);
        }
    }

    // A key with # on it: cut out of the key when it is full, drawn inside its outline when it is empty.
    void DrawNumKey(D2D1_POINT_2F at, float pop, float fill, const D2D1_COLOR_F& ink) {
        if (!numKey_) {
            const auto build = [&](const SvgPath& p) { return core_.glyphs_.EmitSvgGlyph(p.cmds.data(), p.cmds.size(), 12.0f, -12.0f, 1.0f, 0.0f); };
            const SvgPath key = ParseSvgPath(kSvgNumKey), sign = ParseSvgPath(kSvgNumSign);
            SvgPath cut = key;
            cut.cmds.insert(cut.cmds.end(), sign.cmds.begin(), sign.cmds.end());
            numKey_ = build(key), numSign_ = build(sign), numCutKey_ = build(cut);
        }
        if (!numKey_ || !numSign_ || !numCutKey_ || pop <= 0.01f) return;
        const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(pop, pop) * D2D1::Matrix3x2F::Translation(at.x, at.y));
        if (ID2D1SolidColorBrush* b = core_.AcquireBrush(core_.WithAlpha(ink, ink.a * fill))) {
            core_.target_->FillGeometry(numCutKey_.Get(), b);
        }
        if (ID2D1SolidColorBrush* b = core_.AcquireBrush(core_.WithAlpha(ink, ink.a * (1.0f - fill)))) {
            core_.target_->DrawGeometry(numKey_.Get(), b, 1.6f / pop);
            core_.target_->FillGeometry(numSign_.Get(), b);
        }
    }

    // The name of what is on or off, and its status. `on`: 0..1 while it changes.
    void DrawOnOff(const wchar_t* name, D2D1_RECT_F rect, float on, D2D1_COLOR_F color, float nameIn, float statusIn) {
        // The layout box puts the capitals' center at ascent - cap / 2 from its top.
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

    void DrawStatusPill(const AppState& state, D2D1_RECT_F rect) {
        const StatusSnapshot& s = state.alerts->status;
        if (IsMode(s.kind)) return DrawMode(s, rect);
        if (IsBattery(s.kind)) return DrawBatteryAlert(state, rect);
        if (TooSmall(rect)) return;
        IslandUI::Ui& ui = core_.IslandUiFor(*CurrentSettings(), 1.0f);
        const Entrance in(s.changedAt);
        const D2D1_POINT_2F gc = D2D1::Point2F(rect.left + 26.0f, (rect.top + rect.bottom) * 0.5f);
        if (s.kind == StatusKind::Bluetooth) {
            if (!bluetoothGlyph_) {
                const SvgPath p = ParseSvgPath(FluentGlyphs::kBluetooth);
                bluetoothGlyph_ = core_.glyphs_.EmitSvgGlyph(p.cmds.data(), p.cmds.size(), p.cx, p.cy, 0.30f, 0.0f);
            }
            core_.glyphs_.FillTransportGlyph(bluetoothGlyph_.Get(), gc, in.pop, Ink::kPill * in.icon);
        } else {
            core_.glyphs_.DrawIcon(FluentGlyphs::kUsb, gc, 23.0f * in.pop, IslandUI::White(Ink::kPill * in.icon));
        }
        IslandUI::NameInPill(ui, s.detail, rect, in.rise, 0.95f * in.words);
    }

    // Do Not Disturb or airplane mode. It moves as the lock keys do.
    void DrawMode(const StatusSnapshot& s, D2D1_RECT_F rect) {
        if (TooSmall(rect)) return;
        const Entrance in(s.changedAt);
        const bool moon = s.kind == StatusKind::DoNotDisturb;
        OnOff& way = modes_[moon ? 0 : 1];
        way.To(s.on, s.changedAt);
        core_.glyphs_.DrawIcon(moon ? FluentGlyphs::kDoNotDisturb : FluentGlyphs::kAirplane, D2D1::Point2F(rect.left + 25.0f, (rect.top + rect.bottom) * 0.5f + way.hop),
                               20.0f * in.pop, IslandUI::White(way.Ink() * in.icon));
        DrawOnOff(s.title.c_str(), rect, way.on, moon ? SystemColor::kPurple : SystemColor::kOrange, in.icon, in.words);
    }

    void DrawBatteryAlert(const AppState& state, D2D1_RECT_F rect, const Arrival& come = {}) {
        if (IsLow(state.alerts->status.kind)) DrawLowBattery(state, rect, come);
        else DrawCharging(state, rect, come);
    }

    void DrawCharging(const AppState& state, const Box& pill, const Arrival& come) {
        constexpr float kText = 14.0f, kIcon = 24.0f;
        const StatusSnapshot& s = state.alerts->status;
        IslandUI::Ui& ui = core_.IslandUiFor(*CurrentSettings(), 1.0f);
        const D2D1_POINT_2F middle = pill.Center();
        const float width = IslandUI::WidthOf(ui, s.detail, kText, DWRITE_FONT_WEIGHT_SEMI_BOLD, true);
        const float textEnd = pill.right - 16.0f - width * 0.5f, iconEnd = pill.right - 16.0f - width - 17.0f;
        const float text = come.from ? come.At(middle.x + come.from->text, textEnd) : textEnd;
        const float icon = come.from ? come.At(middle.x + come.from->icon, iconEnd) : iconEnd;
        const float part = std::clamp(come.way, 0.0f, 1.0f), seen = come.Seen();

        const bool plugged = s.kind == StatusKind::Charging;
        const D2D1_COLOR_F color = SystemColor::A(come.from ? IslandUI::Mix(come.from->color, SystemColor::kGreen, part) : SystemColor::kGreen, seen);
        const float bolt = !come.from || come.from->plugged == plugged ? (plugged ? 1.0f : 0.0f) : plugged ? part : 1.0f - part;
        const float size = come.At(come.from ? kPillBattery : kIcon, kIcon) * come.Swell();
        for (const bool with : {false, true}) {
            const float alpha = with ? bolt : 1.0f - bolt;
            if (alpha > 0.003f) core_.glyphs_.DrawBattery({icon, middle.y}, size, static_cast<float>(s.percent) / 100.0f, with, SystemColor::A(color, alpha));
        }

        // The charge grows as a picture, or its figures would twitch.
        const float zoom = come.from ? come.At(kPillTextPx / kText, 1.0f) : 1.0f;
        const float lift = come.from ? (1.0f - part) * IslandUI::FiguresBelowMiddle(ui, kPillTextPx, DWRITE_FONT_WEIGHT_SEMI_BOLD) : 0.0f;   // as on the closed island
        {
            const Transformed zoomed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(zoom, zoom, {text, middle.y}));
            IslandUI::Text(ui, s.detail, kText, DWRITE_FONT_WEIGHT_SEMI_BOLD, Around({text, middle.y - lift}, width * 0.5f + 4.0f, 10.0f),
                           SystemColor::A(come.from ? IslandUI::Mix(IslandUI::White(Ink::kPill), SystemColor::kGreen, part) : SystemColor::kGreen, seen),
                           DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
        }

        const Box words = Box{pill.left + 20.0f, middle.y - 10.0f, icon - 14.0f, middle.y + 10.0f}.Moved(0.0f, come.Rise());
        IslandUI::Text(ui, s.title, kText, DWRITE_FONT_WEIGHT_SEMI_BOLD, words, IslandUI::White(Ink::kPrimary * come.Words()));
    }

    // A low battery on a red glow, or a dark battery on yellow in low power mode. Only the ring around the fill moves.
    void DrawLowBattery(const AppState& state, D2D1_RECT_F rect, const Arrival& come) {
        const Box pill = rect;
        if (come.way >= 1.0f && (pill.H() < 50.0f || pill.W() < 200.0f)) return;
        const StatusSnapshot& s = state.alerts->status;
        IslandUI::Ui& ui = core_.IslandUiFor(*CurrentSettings(), 1.0f);
        const float age = static_cast<float>(g_frame.now - s.changedAt), appear = come.Words();
        beats_ = BeatsIn(state.alerts->times.toRead);
        if (age < kFirstBeat + kBeatEvery * beats_) KeepAnimating();

        const Box glow = pill.Right(23.0f + 77.0f).Left(77.0f).MiddleRow(50.0f);
        const Box words = Box{pill.left + 30.0f, pill.Center().y - 19.0f, glow.left - 10.0f, pill.Center().y + 19.0f}.Moved(0.0f, come.Rise());
        IslandUI::Text(ui, s.title, 15, DWRITE_FONT_WEIGHT_SEMI_BOLD, words.Top(20.0f), IslandUI::White(appear));
        const bool saver = s.kind == StatusKind::LowPower;
        if (age < 0.05f) lowPower_ = saver ? 1.0f : 0.0f;
        const float on = std::clamp(lowPower_.To(saver ? 1.0f : 0.0f, Springs::kOpen), 0.0f, 1.0f);
        if (!saver) lowDetail_ = s.detail;
        const auto detail = [&](const std::wstring& text, const D2D1_COLOR_F& color, float alpha) {
            if (alpha > 0.003f) IslandUI::Text(ui, text, 13, DWRITE_FONT_WEIGHT_NORMAL, words.Bottom(18.0f), SystemColor::A(color, alpha * appear));
        };
        detail(lowDetail_, SystemColor::kSecondaryLabel, 1.0f - SmoothStep01(on * 2.0f));
        if (saver) detail(s.detail, SystemColor::kYellow, SmoothStep01(on * 2.0f - 1.0f));

        // The closed island's small battery turns into the large one.
        const float large = come.from ? SmoothStep01((come.way - 0.15f) / 0.5f) : come.Seen();
        const D2D1_POINT_2F rest = glow.Center(), at = {come.from ? come.At(pill.Center().x + come.from->icon, rest.x) : rest.x, rest.y};
        if (come.from) {
            const float gone = 1.0f - SmoothStep01(come.way / 0.35f), text = pill.Center().x + come.from->text;
            if (large < 1.0f) {
                core_.glyphs_.DrawBattery(at, come.At(kPillBattery, kLargeBattery), static_cast<float>(come.from->percent) / 100.0f, come.from->plugged,
                                          SystemColor::A(come.from->color, 1.0f - large));
            }
            if (gone > 0.003f) IslandUI::PillText(ui, std::format(L"{}%", come.from->percent), Around({text, rest.y}, 24.0f, 10.0f), IslandUI::White(Ink::kPill * gone));
        }
        if (large <= 0.003f) return;
        const float zoom = come.from ? come.At(kPillBattery / kLargeBattery, 1.0f) : come.Swell();
        const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(zoom, zoom, rest) * D2D1::Matrix3x2F::Translation(at.x - rest.x, at.y - rest.y));
        DrawLargeBattery(glow, s.percent, on, large, come.way >= 1.0f ? age : 0.0f);
    }

    // `on`: 0 a red glow with a ring, 1 yellow for low power mode.
    void DrawLargeBattery(const Box& glow, int percent, float on, float alpha, float age) {
        const D2D1_COLOR_F red = SystemColor::A(SystemColor::kRed, alpha), light = IslandUI::White(alpha), yellow = SystemColor::A(SystemColor::kYellow, alpha);
        const D2D1_COLOR_F ink = IslandUI::Mix(SystemColor::A(red, 0.45f), IslandUI::Black(alpha), on);
        core_.FillRound(glow, glow.H() * 0.5f, IslandUI::Mix(SystemColor::A(red, 0.19f), yellow, on));
        const Box body = glow.Middle(39.0f, 21.0f).Moved(-1.0f, 0.0f), inner = body.Inset(3.5f, 3.5f);
        core_.FillRound(body, 6.0f, ink);
        core_.FillRound(Box{body.right + 1.8f, body.Center().y - 3.7f, body.right + 4.2f, body.Center().y + 3.7f}, 1.2f, ink);
        const Box fill = inner.Left(std::max(5.0f, inner.W() * std::clamp(static_cast<float>(percent) / 100.0f, 0.0f, 1.0f)));
        core_.FillRound(fill, 2.6f, IslandUI::Mix(IslandUI::Mix(red, light, 0.42f), yellow, on));

        const Beat beat = ReduceMotion() ? Beat{} : LowBatteryBeat(age, beats_);
        if (beat.ring <= 0.0f || on >= 1.0f) return;
        const float out = 1.0f + 6.5f * beat.open;
        if (ID2D1SolidColorBrush* b = core_.AcquireBrush(SystemColor::A(IslandUI::Mix(red, light, 0.12f), beat.ring * (1.0f - on)))) {
            core_.target_->DrawRoundedRectangle(D2D1::RoundedRect(fill.Inset(-out, -out), 2.6f + out, 2.6f + out), b, 1.4f);
        }
    }

    static constexpr float kPillBattery = 21.0f;    // the icon on the closed island
    static constexpr float kLargeBattery = 47.0f;   // as large as the one on the glow
    ComPtr<ID2D1PathGeometry> bluetoothGlyph_;
    OnOff lockKeys_[2], modes_[2];   // one each: as one takes over from the other, both are drawn
    float beats_ = 1.0f;       // of the low battery alert
    Animated lowPower_;        // 1 with low power mode on
    std::wstring lowDetail_;   // what it said before that
    ComPtr<ID2D1PathGeometry> capsArrow_, numKey_, numSign_, numCutKey_;
    CachedBitmap notificationIcon_;
    double noteShownAt_ = -1.0, wordsAt_ = -10.0;   // the notification that is up, and when its words last changed
    int noteCount_ = 1;
    Words words_, wordsBefore_;
    TextTurn wordsFrom_;   // how the ones before were drawn when they began to leave
    Animated badge_;       // the size of the count, 0..1
};

}
