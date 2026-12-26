// The timer or stopwatch beside the collapsed island, its time on the way to its page, and the alert when a timer has run out
// or a reminder is due.
namespace Tools {

class LiveView : ToolPart {
   public:
    using ToolPart::ToolPart;

    struct TimePlace { float left, middle, px; D2D1_COLOR_F color; };
    static constexpr float kAlertBtnW = 76.0f;
    static constexpr float kBubbleRight = 14.0f;   // the time on the small pill, smaller from ten hours on

    // The timer or stopwatch beside the collapsed island: a ring (timer) or a dial (stopwatch), each with a hand, then the time.
    // `alpha` fades it in as the pill comes out from behind the main one.
    void DrawLiveBubble(const State& tools, D2D1_RECT_F rect, float alpha) {
        if (alpha < 0.01f || rect.right - rect.left < 30.0f || rect.bottom - rect.top < 20.0f) return;
        const auto tnow = ToolClock::now();
        const float cy = (rect.top + rect.bottom) * 0.5f;
        const float left = rect.left + 20.0f;
        IslandUI::Ui& ui = core_.IslandUiFor(*CurrentSettings(), 1.0f);
        // Once the timer is over, the pill keeps its last look while it leaves.
        const LiveTool tool = LiveToolNow(tools);
        const bool live = tool != LiveTool::None;
        if (live) {
            bubbleTimer_ = tool == LiveTool::Timer;
            bubbleTail_.clear();
            bubbleTurn_ = bubbleTimer_ ? TimeLeft(tools.timer, tnow) : SecondHand(tools.stopwatch.Elapsed(tnow));
        }
        // Paused: the ring dims, and a pause sign comes up inside it or in the dial, in place of the hand.
        if (live) bubblePaused_ = bubbleTimer_ ? tools.timer.phase == TimerState::Phase::Paused : !tools.stopwatch.running;
        const float paused = kit_.Mix(kMixBubblePaused, bubblePaused_);
        const D2D1_COLOR_F orange = SystemColor::A(SystemColor::kOrange, alpha * (1.0f - 0.35f * paused));   // as on its page
        if (bubbleTimer_) {
            const TimerState& t = tools.timer;
            kit_.DrawRing(D2D1::Point2F(left, cy), 8.0f, 2.6f, 1.0f, SystemColor::A(orange, Tint::kTrack));
            kit_.DrawRing(D2D1::Point2F(left, cy), 8.0f, 2.6f, bubbleTurn_, SystemColor::A(orange, 1.0f - 0.52f * paused));
            kit_.DrawHand(D2D1::Point2F(left, cy), bubbleTurn_, 1.9f, 3.7f, 2.0f, SystemColor::A(orange, 1.0f - paused));   // to where the ring ends
            if (paused > 0.01f) {
                kit_.Icon(FluentGlyphs::kPause, D2D1::Point2F(left, cy), 10.0f * (0.6f + 0.4f * paused), SystemColor::A(orange, paused));
            }
            if (live) bubbleText_ = FormatDuration(t.Remaining(tnow) + ToolMs(999));   // counts down like a clock: 0:01 until it ends
        } else {
            if (paused < 0.99f) kit_.Icon(FluentGlyphs::kStopwatchSmall, D2D1::Point2F(left, cy), 18.0f, SystemColor::A(orange, 1.0f - paused));
            if (paused > 0.01f) kit_.Icon(FluentGlyphs::kStopwatchPaused, D2D1::Point2F(left, cy), 18.0f, SystemColor::A(orange, paused));
            // The middle of the dial is a little under that of the icon.
            kit_.DrawHand(D2D1::Point2F(left - 0.075f, cy + 0.675f), bubbleTurn_, 0.2f, 3.55f, 1.125f, IslandUI::Black(alpha * (1.0f - paused)));
            if (live) {
                const ToolMs elapsed = tools.stopwatch.Elapsed(tnow);
                bubbleText_ = FormatDuration(elapsed);
                bubbleTail_ = BubbleTail(elapsed);
            }
        }
        if (kit_.timeTravels_) return;
        const float px = BubbleSize(bubbleText_), right = rect.right - kBubbleRight - kit_.RaisedWidth(ui, bubbleTail_, px);
        kit_.Label(ui, bubbleText_, px, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(left + 14.0f, cy - 11.0f, right, cy + 11.0f), orange,
                   DWRITE_TEXT_ALIGNMENT_TRAILING, true);
        kit_.Raised(ui, bubbleTail_, px, right, cy, orange);
    }

    // How much of the timer is left, 0..1.
    static float TimeLeft(const TimerState& t, ToolClock::time_point now) {
        return t.total.count() > 0 ? std::clamp(static_cast<float>(t.Remaining(now).count()) / t.total.count(), 0.0f, 1.0f) : 0.0f;
    }
    // Once round in a minute. With animations off it goes from second to second.
    static float SecondHand(ToolMs elapsed) {
        const auto ms = elapsed.count() % 60000;
        return static_cast<float>(ReduceMotion() ? ms / 1000 * 1000 : ms) / 60000.0f;
    }

    // The small pill has no room for the hundredths next to the hours.
    static std::wstring BubbleTail(ToolMs elapsed) { return elapsed < std::chrono::hours(1) ? Hundredths(elapsed) : std::wstring(); }
    // The running time between the small pill and its page, where it is large. `way` as in Journey. `bubble` and `card` are
    // drawn `scale` times as big about the middle of their pills.
    void DrawTimeOnItsWay(const State& tools, const Settings& settings, float way, float scale, Box bubble, D2D1_POINT_2F bubbleMid, Box card, D2D1_POINT_2F cardMid, float floor) {
        IslandUI::Ui& ui = core_.IslandUiFor(settings, 1.0f);
        const bool timer = LiveToolNow(tools) == LiveTool::Timer;
        const auto now = ToolClock::now();
        const ToolMs time = timer ? tools.timer.Remaining(now) + ToolMs(999) : tools.stopwatch.Elapsed(now);
        const std::wstring text = FormatDuration(time);
        const std::wstring smallTail = timer ? std::wstring() : BubbleTail(time), bigTail = timer ? std::wstring() : Hundredths(time);
        const bool paused = timer ? tools.timer.phase == TimerState::Phase::Paused : !tools.stopwatch.running;
        const auto on = [scale](float v, float mid) { return mid + (v - mid) * scale; };
        const float px = BubbleSize(text), smallW = kit_.WidthOfTime(ui, text, px, true) + kit_.RaisedWidth(ui, smallTail, px);
        OnItsWay(ui, text, smallTail, bigTail,
                 {on(bubble.right - kBubbleRight - smallW, bubbleMid.x), on(bubble.Center().y, bubbleMid.y), px, SystemColor::A(SystemColor::kOrange, paused ? 0.65f : 1.0f)},
                 {on(card.left + kPage.left - 2.0f, cardMid.x), on(card.top + kTimeY, cardMid.y), kit_.BigSize(ui, text, bigTail),
                  SystemColor::A(SystemColor::kOrange, paused ? 0.65f : 1.0f)}, way, scale, true, floor);
    }

    // A time between a small place and a large one. The two are different cuts of the font, so one turns into the other
    // underway, stretched to the same width. The tails are their hundredths, if they show any.
    // `floor` is the bottom of the pill, which it stays clear of.
    void OnItsWay(IslandUI::Ui& ui, const std::wstring& text, const std::wstring& smallTail, const std::wstring& bigTail,
                  const TimePlace& a, const TimePlace& b, float way, float scale, bool tabular, float floor) {
        const auto along = [way](float from, float to) { return from + (to - from) * way; };
        const float smallW = kit_.WidthOfTime(ui, text, a.px, tabular), bigW = kit_.WidthOfTime(ui, text, b.px, tabular);
        const float px = along(a.px, b.px) * scale, w = along(smallW, bigW) * scale;
        const float x = along(a.left, b.left), y = std::min(along(a.middle, b.middle), floor - 0.36f * px - 11.0f * scale);
        const D2D1_COLOR_F color = IslandUI::Mix(a.color, b.color, std::clamp(way, 0.0f, 1.0f));

        D2D1_MATRIX_3X2_F old;
        core_.target_->GetTransform(&old);
        const auto put = [&](const std::wstring& tail, float cut, float cutW, float alpha, float tailAlpha) {
            if (std::max(alpha, tailAlpha) <= 0.01f) return;
            core_.target_->SetTransform(D2D1::Matrix3x2F::Scale(w / cutW, px / cut) * D2D1::Matrix3x2F::Translation(x, y) * old);
            kit_.Label(ui, text, cut, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(0.0f, -40.0f, 1000.0f, 40.0f), SystemColor::A(color, alpha),
                       DWRITE_TEXT_ALIGNMENT_LEADING, tabular);
            kit_.Raised(ui, tail, cut, cutW, 0.0f, SystemColor::A(color, tailAlpha));
        };
        // The large one comes up over the small one before that goes, so it never looks thinner in between.
        const float smallA = 1.0f - SmoothStep01((way - 0.45f) / 0.25f), bigA = SmoothStep01((way - 0.20f) / 0.25f);
        put(smallTail, a.px, smallW, smallA, smallA);
        put(bigTail, b.px, bigW, bigA, smallTail.empty() ? SmoothStep01((way - 0.55f) / 0.40f) : bigA);
        core_.target_->SetTransform(old);
    }

    // A reminder that is due or a timer that ran out, with two buttons: a few minutes more, or done with it. "+2" counts the ones waiting behind.
    void DrawToolAlert(const State& tools, D2D1_RECT_F rect, double now) {
        if (tools.alerts.empty() || rect.right - rect.left < 200.0f || rect.bottom - rect.top < 56.0f) return;
        const ToolAlertItem& a = tools.alerts.front();
        IslandUI::Ui& ui = core_.IslandUiFor(*CurrentSettings(), 1.0f);
        const float age = MotionSince(tools.alertShownAt, now);
        if (age < 1.2f) KeepAnimating();
        const float appear = FadeIn(age, Fades::kIn);
        const float cy = (rect.top + rect.bottom) * 0.5f;

        const D2D1_COLOR_F tint = SystemColor::kOrange;
        const D2D1_POINT_2F ic = D2D1::Point2F(rect.left + 34.0f, cy);
        core_.FillCircle(ic, 18.0f, SystemColor::A(tint, 0.22f * appear));
        kit_.Icon(a.timer ? FluentGlyphs::kTimerDone : FluentGlyphs::kReminder, ic,
                  21.0f * (0.6f + 0.4f * SpringCurve(age, Springs::kPop)), SystemColor::A(tint, appear));

        const float tx = rect.left + 62.0f;
        Box room = Box(rect).Inset(16.0f, 0.0f);
        const Box dismiss = room.CutRight(kAlertBtnW, 8.0f).MiddleRow(34.0f), snooze = room.CutRight(kAlertBtnW, 8.0f).MiddleRow(34.0f);
        const Box words{tx, cy - 20.0f, room.right, cy + 17.0f};
        std::wstring title = a.title;
        if (tools.alerts.size() > 1) title += std::format(L"  +{}", tools.alerts.size() - 1);
        IslandUI::Text(ui, title, 12, DWRITE_FONT_WEIGHT_MEDIUM, words.Top(16.0f),
                       SystemColor::A(SystemColor::kSecondaryLabel, appear));
        IslandUI::Text(ui, a.message, 15, DWRITE_FONT_WEIGHT_SEMI_BOLD, words.Bottom(20.0f),
                       IslandUI::White(appear));

        for (int k = 0; k < 2; ++k) {
            const int id = k == 0 ? ToolHit::kAlertSnooze : ToolHit::kAlertDismiss;
            const Box box = k == 0 ? snooze : dismiss;
            const float hv = kit_.Hover(id), sink = 1.4f * kit_.Press(id);
            kit_.FillPill(box.Inset(sink, sink * 0.6f),
                          k == 1 ? SystemColor::A(tint, (0.92f + 0.08f * hv) * appear) : IslandUI::White((Fill::kButton + Fill::kHover * hv) * appear));
            const std::wstring word = a.timer ? (k == 0 ? std::format(L"+{} min", CurrentSettings()->snoozeMin) : L"Stop") : k == 0 ? L"Snooze" : L"Done";
            kit_.Label(ui, word, 13, DWRITE_FONT_WEIGHT_SEMI_BOLD, box,
                       k == 1 ? IslandUI::Black(appear) : IslandUI::White(appear), DWRITE_TEXT_ALIGNMENT_CENTER);
            core_.AddHit(HitKind::Tool, id, box, 0, RenderCore::Pill(box));
        }
    }
    static float BubbleSize(const std::wstring& text) { return text.size() > 7 ? 13.0f : 15.0f; }

    float bubbleTurn_ = 0.0f;    // where the small pill's hand points, in turns. The timer's ring ends there

   private:
    bool bubbleTimer_ = false;   // the small pill: the timer rather than the stopwatch, and the time on it
    bool bubblePaused_ = false;
    std::wstring bubbleText_, bubbleTail_;
};

}  // namespace Tools
