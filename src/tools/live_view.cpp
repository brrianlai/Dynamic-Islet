// The timer or stopwatch beside the collapsed island, its time on the way to its page, and the alert when one is due.
namespace Tools {

class LiveView : ToolPart {
   public:
	using ToolPart::ToolPart;

	struct TimePlace { float left, middle, px; D2D1_COLOR_F color; };
	static constexpr float kAlertButton = 18.0f;
	static constexpr float kBubbleRight = 14.0f;   // the time on the small pill, smaller from ten hours on

	// `alpha` fades it in as the pill comes out from behind the main one. When the other tool takes the pill over, the one
	// before fades out first.
	void DrawLiveBubble(const State& tools, D2D1_RECT_F rect, float alpha) {
		if (alpha < 0.01f || rect.right - rect.left < 30.0f || rect.bottom - rect.top < 20.0f) return;
		const LiveTool tool = LiveToolNow(tools);
		if (tool != LiveTool::None) Read(tools, tool), bubbleTool_ = tool;   // else the pill keeps its last look while it leaves
		constexpr float kSec = 0.27f, kShare = 0.6f;   // of that, each of them takes this much
		const float turned = bubbleTurned_.Ramp(bubbleTool_ == LiveTool::Stopwatch ? 1.0f : 0.0f, kSec);
		DrawBubble(LiveTool::Timer, rect, alpha * SmoothStep01(1.0f - turned / kShare));
		DrawBubble(LiveTool::Stopwatch, rect, alpha * SmoothStep01(1.0f - (1.0f - turned) / kShare));
	}

	// The one that is seen on the small pill: as one gives way to the other, whichever is clearer.
	LiveTool Seen(const State& tools) const {
		if (LiveToolNow(tools) == LiveTool::None) return LiveTool::None;
		return bubbleTurned_ > 0.5f ? LiveTool::Stopwatch : LiveTool::Timer;
	}

	// 0..1.
	static float TimeLeft(const TimerState& t, ToolClock::time_point now) {
		return t.total.count() > 0 ? std::clamp(static_cast<float>(t.Remaining(now).count()) / t.total.count(), 0.0f, 1.0f) : 0.0f;
	}
	// With animations off, it goes from second to second.
	static float SecondHand(ToolMs elapsed) {
		const auto ms = elapsed.count() % 60000;
		return static_cast<float>(ReduceMotion() ? ms / 1000 * 1000 : ms) / 60000.0f;
	}

	// The small pill has no room for the hundredths next to the hours.
	static std::wstring BubbleTail(ToolMs elapsed) { return elapsed < std::chrono::hours(1) ? Hundredths(elapsed) : std::wstring(); }
	// The running time between the small pill and its page. `way` as in Journey. `bubble` and `card` are drawn `scale`
	// times as big about the middle of their pills.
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

	// The small and the large time are different cuts of the font, so one turns into the other underway, stretched to
	// the same width. The tails are their hundredths. `floor` is the bottom of the pill, which it stays clear of.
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
			const TextCache::Zoomed words(px / (cut * scale), TextCache::Zoomed::Words::kGrow);
			kit_.Label(ui, text, cut, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(0.0f, -40.0f, 1000.0f, 40.0f), SystemColor::A(color, alpha),
					   DWRITE_TEXT_ALIGNMENT_LEADING, tabular);
			kit_.Raised(ui, tail, cut, cutW, 0.0f, SystemColor::A(color, tailAlpha));
		};
		// The large one comes up before the small one goes, so it never looks thinner in between.
		const float smallA = 1.0f - SmoothStep01((way - 0.45f) / 0.25f), bigA = SmoothStep01((way - 0.20f) / 0.25f);
		put(smallTail, a.px, smallW, smallA, smallA);
		put(bigTail, b.px, bigW, bigA, smallTail.empty() ? SmoothStep01((way - 0.55f) / 0.40f) : bigA);
		core_.target_->SetTransform(old);
	}

	// A reminder that is due, to snooze or to tick off. Or a timer that ran out, with the time since then, to stop or to
	// run again. "+2" counts the ones waiting behind.
	void DrawToolAlert(const State& tools, D2D1_RECT_F rect, double now) {
		if (tools.alerts.empty() || rect.right - rect.left < 200.0f || rect.bottom - rect.top < 56.0f) return;
		const ToolAlertItem& a = tools.alerts.front();
		IslandUI::Ui& ui = core_.IslandUiFor(*CurrentSettings(), 1.0f);
		const float age = MotionSince(tools.alertShownAt, now);
		if (age < 1.2f) KeepAnimating();
		const float appear = FadeIn(age, Fades::kIn);
		const float cy = (rect.top + rect.bottom) * 0.5f;

		const D2D1_COLOR_F tint = a.timer ? SystemColor::kOrange : Accent::kReminder;
		const D2D1_POINT_2F ic = D2D1::Point2F(rect.left + 34.0f, cy);
		core_.FillCircle(ic, 18.0f, SystemColor::A(tint, 0.22f * appear));
		kit_.Icon(a.timer ? FluentGlyphs::kTimer : FluentGlyphs::kReminder, ic,
				  21.0f * (0.6f + 0.4f * SpringCurve(age, Springs::kPop)), SystemColor::A(tint, appear));

		const auto button = [&](int id, float fromRight, const char* icon, float size, bool main) {
			const D2D1_POINT_2F c{rect.right - fromRight, cy};
			const Pushed p = kit_.RoundButton(id, c, kAlertButton, main ? SystemColor::A(tint, 0.92f * appear) : IslandUI::White(Fill::kButton * appear), false);
			kit_.Icon(icon, c, size * p.size, main ? IslandUI::Black(Ink::kOnTint * appear * p.alpha) : IslandUI::White(Ink::kPrimary * appear * p.alpha));
			if (HitRegion* hit = core_.AddHit(HitKind::Tool, id, Around(c, kAlertButton + 4.0f), 0, RenderCore::Round(c, kAlertButton))) hit->item = a.id;
		};
		// The colored one is at the right.
		constexpr float kFirst = 35.0f, kSecond = kFirst + 2.0f * kAlertButton + 8.0f;
		float right = rect.right - kSecond - kAlertButton - 12.0f;
		if (a.timer) {
			button(ToolHit::kAlertDismiss, kSecond, FluentGlyphs::kDismiss, 17.0f, false);
			button(ToolHit::kAlertSnooze, kFirst, FluentGlyphs::kReset, 19.0f, true);
			if (!a.missedUnix) {
				const ToolMs since = std::max(ToolMs(0), std::chrono::duration_cast<ToolMs>(ToolClock::now() - a.endedAt));
				const std::wstring time = L"+" + FormatDuration(since);
				kit_.Label(ui, time, 18, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{rect.left, cy - 14.0f, right, cy + 14.0f}, SystemColor::A(tint, appear), DWRITE_TEXT_ALIGNMENT_TRAILING, true);
				right -= IslandUI::WidthOf(ui, time, 18, DWRITE_FONT_WEIGHT_SEMI_BOLD, true) + 10.0f;
				DrawAgainAt(now + static_cast<double>(1001 - since.count() % 1000) / 1000.0);
			}
		} else {
			button(ToolHit::kAlertSnooze, kSecond, FluentGlyphs::kSnooze, 18.0f, false);
			button(ToolHit::kAlertDismiss, kFirst, FluentGlyphs::kCheck, 20.0f, true);
		}
		const Box words{rect.left + 62.0f, cy - 20.0f, right, cy + 17.0f};
		std::wstring title = a.title;
		if (tools.alerts.size() > 1) title += std::format(L"  +{}", tools.alerts.size() - 1);
		IslandUI::Text(ui, title, 12, DWRITE_FONT_WEIGHT_MEDIUM, words.Top(16.0f),
					   SystemColor::A(SystemColor::kSecondaryLabel, appear));
		IslandUI::Text(ui, a.missedUnix ? DescribeMissed(a, *CurrentSettings()) : a.message, 15, DWRITE_FONT_WEIGHT_SEMI_BOLD, words.Bottom(20.0f),
					   IslandUI::White(appear));
	}
	// "5:00 ended at 3:42 PM", or the day if that was another one.
	static std::wstring DescribeMissed(const ToolAlertItem& a, const Settings& settings) {
		const SYSTEMTIME ended = LocalFromUnix(a.missedUnix);
		return FormatDuration(a.length) + (SameDay(ended, Today()) ? L" ended at " + DescribeTime(ended, settings) : L" ended " + DescribeDay(ended));
	}
	static float BubbleSize(const std::wstring& text) { return text.size() > 7 ? 13.0f : 15.0f; }

	// What the small pill shows.
	struct Bubble {
		float turn = 0.0f;   // of the hand, in turns. The timer's ring ends there
		Animated paused;     // 0..1
		std::wstring text, tail;
	};
	Bubble& BubbleOf(LiveTool tool) { return tool == LiveTool::Timer ? timerBubble_ : stopwatchBubble_; }
	LiveTool bubbleTool_ = LiveTool::None;   // the one the pill shows, also while it leaves

   private:
	void Read(const State& tools, LiveTool tool) {
		Bubble& b = BubbleOf(tool);
		const auto now = ToolClock::now();
		const bool timer = tool == LiveTool::Timer;
		const ToolMs elapsed = tools.stopwatch.Elapsed(now);
		b.turn = timer ? TimeLeft(tools.timer, now) : SecondHand(elapsed);
		b.text = FormatDuration(timer ? tools.timer.Remaining(now) + ToolMs(999) : elapsed);   // a timer counts down like a clock: 0:01 until it ends
		b.tail = timer ? std::wstring() : BubbleTail(elapsed);
		b.paused.To((timer ? tools.timer.phase == TimerState::Phase::Paused : !tools.stopwatch.running) ? 1.0f : 0.0f, Springs::kChange);
	}
	// A ring (timer) or a dial (stopwatch), each with a hand, then the time. Paused, the ring dims, and a pause sign
	// replaces the hand.
	void DrawBubble(LiveTool tool, const D2D1_RECT_F& rect, float alpha) {
		if (alpha <= 0.003f) return;
		const Bubble& b = BubbleOf(tool);
		const float cy = (rect.top + rect.bottom) * 0.5f, left = rect.left + 20.0f, paused = std::clamp(b.paused.value, 0.0f, 1.0f);
		const D2D1_COLOR_F orange = SystemColor::A(SystemColor::kOrange, alpha * (1.0f - 0.35f * paused));   // as on its page
		if (tool == LiveTool::Timer) {
			kit_.DrawRing(D2D1::Point2F(left, cy), 8.0f, 2.6f, 1.0f, SystemColor::A(orange, Tint::kTrack));
			kit_.DrawRing(D2D1::Point2F(left, cy), 8.0f, 2.6f, b.turn, SystemColor::A(orange, 1.0f - 0.52f * paused));
			kit_.DrawHand(D2D1::Point2F(left, cy), b.turn, 1.9f, 3.7f, 2.0f, SystemColor::A(orange, 1.0f - paused));   // to where the ring ends
			if (paused > 0.01f) {
				kit_.Icon(FluentGlyphs::kPause, D2D1::Point2F(left, cy), 10.0f * (0.6f + 0.4f * paused), SystemColor::A(orange, paused));
			}
		} else {
			if (paused < 0.99f) {
				// The hand is cut out of the dial. The middle of the dial is a little under that of the icon.
				constexpr float kFrom = 0.2f, kTo = 3.55f, kHalf = 1.125f * 0.5f;
				const RenderCore::CutOut hand(core_, D2D1::RectF(-kHalf, -kTo - kHalf, kHalf, kHalf - kFrom), kHalf,
											  D2D1::Matrix3x2F::Rotation(b.turn * 360.0f) * D2D1::Matrix3x2F::Translation(left - 0.075f, cy + 0.675f));
				kit_.Icon(FluentGlyphs::kStopwatchSmall, D2D1::Point2F(left, cy), 18.0f, SystemColor::A(orange, 1.0f - paused));
			}
			if (paused > 0.01f) kit_.Icon(FluentGlyphs::kStopwatchPaused, D2D1::Point2F(left, cy), 18.0f, SystemColor::A(orange, paused));
		}
		if (kit_.timeTravels_) return;
		IslandUI::Ui& ui = core_.IslandUiFor(*CurrentSettings(), 1.0f);
		const float px = BubbleSize(b.text), right = rect.right - kBubbleRight - kit_.RaisedWidth(ui, b.tail, px);
		kit_.Label(ui, b.text, px, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(left + 14.0f, cy - 11.0f, right, cy + 11.0f), orange,
				   DWRITE_TEXT_ALIGNMENT_TRAILING, true);
		kit_.Raised(ui, b.tail, px, right, cy, orange);
	}

	Bubble timerBubble_, stopwatchBubble_;
	Animated bubbleTurned_;                  // from the timer, 0, to the stopwatch, 1
};

}
