// The battery warning and the charging pill.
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

class BatteryView {
   public:
    explicit BatteryView(RenderCore& core) : core_(core) {}

    void Draw(const AppState& state, D2D1_RECT_F rect, const Arrival& come = {}) {
        if (IsLow(state.alerts->batteryAlert.kind)) DrawLowBattery(state, rect, come);
        else DrawCharging(state, rect, come);
    }

    static constexpr float kPillBattery = 21.0f;    // the icon on the closed island

   private:
    void DrawCharging(const AppState& state, const Box& pill, const Arrival& come) {
        constexpr float kText = 14.0f, kIcon = 24.0f;
        const BatteryAlertSnapshot& s = state.alerts->batteryAlert;
        IslandUI::Ui& ui = core_.IslandUiFor(*CurrentSettings(), 1.0f);
        const D2D1_POINT_2F middle = pill.Center();
        const float width = IslandUI::WidthOf(ui, s.detail, kText, DWRITE_FONT_WEIGHT_SEMI_BOLD, true);
        const float textEnd = pill.right - 16.0f - width * 0.5f, iconEnd = pill.right - 16.0f - width - 17.0f;
        const float text = come.from ? come.At(middle.x + come.from->text, textEnd) : textEnd;
        const float icon = come.from ? come.At(middle.x + come.from->icon, iconEnd) : iconEnd;
        const float part = std::clamp(come.way, 0.0f, 1.0f), seen = come.Seen();

        const bool plugged = s.kind == BatteryAlertKind::Charging;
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
        const BatteryAlertSnapshot& s = state.alerts->batteryAlert;
        IslandUI::Ui& ui = core_.IslandUiFor(*CurrentSettings(), 1.0f);
        const float age = static_cast<float>(g_frame.now - s.changedAt), appear = come.Words();
        beats_ = BeatsIn(state.alerts->times.toRead);
        if (age < kFirstBeat + kBeatEvery * beats_) KeepAnimating();

        const Box glow = pill.Right(23.0f + 77.0f).Left(77.0f).MiddleRow(50.0f);
        const Box words = Box{pill.left + 30.0f, pill.Center().y - 19.0f, glow.left - 10.0f, pill.Center().y + 19.0f}.Moved(0.0f, come.Rise());
        IslandUI::Text(ui, s.title, 15, DWRITE_FONT_WEIGHT_SEMI_BOLD, words.Top(20.0f), IslandUI::White(appear));
        const bool saver = s.kind == BatteryAlertKind::LowPower;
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

    static constexpr float kLargeBattery = 47.0f;   // as large as the one on the glow

    RenderCore& core_;
    float beats_ = 1.0f;       // of the low battery alert
    Animated lowPower_;        // 1 with low power mode on
    std::wstring lowDetail_;   // what it said before that
};

}
