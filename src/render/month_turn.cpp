// A month that makes way for another: the next one comes in from the right, and the one before from the left.
class MonthTurn {
   public:
	// Once a frame. `month` counts on from year to year. `draw(month, now)` draws one; `now`: it is the one that stays.
	template <class Draw>
	void Show(RenderCore& core, int month, const Draw& draw) {
		const bool here = seen_.Here();
		if (month != shown_) {
			const Look was = In();   // it may not have quite arrived itself
			way_ = month > shown_ ? 1.0f : -1.0f;
			before_ = std::exchange(shown_, month);
			from_ = was;
			at_ = here ? g_frame.now : -10.0;
		} else if (!here) {
			at_ = -10.0;
		}
		if (MotionSince(at_, g_frame.now) >= kSec) return draw(month, true);
		KeepAnimating();
		const Look out = Out(), in = In();
		DrawFaded(core, out.alpha, Shift(out.dx), [&] { draw(before_, false); });
		DrawFaded(core, in.alpha, Shift(in.dx), [&] { draw(month, true); });
	}

   private:
	static constexpr float kSlide = 14.0f, kSec = 0.6f;
	struct Look { float alpha, dx; };
	Look In() const {
		const float since = MotionSince(at_, g_frame.now);
		return {FadeIn(since, Fades::kFollow), kSlide * way_ * (1.0f - SpringCurve(since, Springs::kSlide))};
	}
	Look Out() const {
		const float since = MotionSince(at_, g_frame.now);
		return {from_.alpha * FadeOut(since, Fades::kOut), from_.dx - kSlide * way_ * SpringCurve(since, Springs::kSlide)};
	}
	int shown_ = 0, before_ = 0;
	float way_ = 1.0f;
	Look from_{1.0f, 0.0f};
	double at_ = -10.0;
	Presence seen_;
};
