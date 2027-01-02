// For a tab with pages of its own: pages that turn into each other, and lists that scroll.

// Fainter, and moved a little.
template <typename Draw>
void DrawFaded(RenderCore& core, float alpha, float dx, Draw&& draw, float dy = 0.0f, bool ofPage = false) {
	if (alpha <= 0.01f) return;
	D2D1_MATRIX_3X2_F to;
	core.target_->GetTransform(&to);
	const TextCache::Ahead rest({-dy * to._22}, true);
	const Transformed placed(core.target_.Get(), D2D1::Matrix3x2F::Translation(dx, dy));
	const RenderCore::Fade fade(core, alpha, ofPage);
	draw();
}

// A sheet comes up from below and goes back down; the other pages slide across. Turned to another page halfway, each goes
// on from where it is.
struct PageTurn {
	struct Place { int depth = 0; bool sheet = false; };   // how many steps in from the first page
	struct Moving {
		int page = 0;
		float from = 0.0f, alpha = 0.0f;   // how much of it there was when the turn began, and is now
		SpringFloat dx, dy;
		float toX = 0.0f, toY = 0.0f;
	};
	Moving shown;
	std::vector<Moving> leaving;
	size_t under = 0;   // how many of those are drawn before `shown`. One that comes back keeps its place among them
	double at = -10.0;
	Presence seen;

	// Draws the pages while one turns into the other. False when `page` has settled, which is left to the caller.
	template <typename Where, typename Draw>
	bool Turning(RenderCore& core, int page, const Where& where, const Draw& draw) {
		if (!seen.Here(0.0)) Settle(page);   // it opens on this page, with nothing to come from
		if (page != shown.page) {
			TurnTo(page, where(shown.page), where(page));
		} else if (at >= 0.0) {
			bool moves = Step(shown);
			for (Moving& one : leaving) moves |= Step(one);
			if (!moves && MotionSince(at, g_frame.now) >= 0.55f) Settle(page);
		}
		if (at < 0.0) return false;
		KeepAnimating();
		const float el = MotionSince(at, g_frame.now), gone = FadeOut(el, Fades::kOut);
		for (Moving& one : leaving) one.alpha = one.from * gone;
		shown.alpha = shown.from + (1.0f - shown.from) * FadeIn(el, Fades::kFollow);
		for (size_t i = 0; i <= leaving.size(); ++i) {
			if (i == under) DrawOne(core, shown, draw, true);
			if (i < leaving.size()) DrawOne(core, leaving[i], draw, false);
		}
		return true;
	}

	// The page there is the most to see of.
	int Clearest() const {
		const auto most = std::ranges::max_element(leaving, {}, &Moving::alpha);
		return most != leaving.end() && most->alpha > shown.alpha ? most->page : shown.page;
	}

   private:
	void Settle(int page) {
		shown = {.page = page, .from = 1.0f, .alpha = 1.0f};
		leaving.clear();
		under = 0;
		at = -10.0;
	}
	void TurnTo(int page, const Place& old, const Place& next) {
		const float way = next.depth >= old.depth ? 1.0f : -1.0f;
		const bool sheet = (way > 0.0f ? next : old).sheet;
		Moving left = std::exchange(shown, Moving{.page = page});
		left.toX = sheet ? 0.0f : Shift(-18.0f * way);
		left.toY = sheet && way < 0.0f ? Shift(34.0f) : 0.0f;
		leaving.insert(leaving.begin() + static_cast<ptrdiff_t>(under), left);
		const auto back = std::ranges::find(leaving, page, &Moving::page);
		under = static_cast<size_t>(back - leaving.begin());   // a new one goes on top
		if (back != leaving.end()) {
			shown = *back;
			shown.toX = shown.toY = 0.0f;
			leaving.erase(back);
		} else {
			shown.dx = sheet ? 0.0f : Shift(26.0f * way);
			shown.dy = sheet && way > 0.0f ? Shift(34.0f) : 0.0f;
		}
		shown.from = shown.alpha;
		for (Moving& one : leaving) one.from = one.alpha;
		at = g_frame.now;
	}
	static bool Step(Moving& one) {
		const auto step = [](SpringFloat& value, float to) { return value.Step(to, g_frame.dt, Springs::kSlide.response, Springs::kSlide.damping, 0.02f); };
		const bool x = step(one.dx, one.toX), y = step(one.dy, one.toY);
		return x || y;
	}
	template <typename Draw>
	static void DrawOne(RenderCore& core, const Moving& one, const Draw& draw, bool live) {
		DrawFaded(core, one.alpha, one.dx, [&] {
			const RenderCore::OnPage on(core, one.page, one.alpha);
			draw(one.page, live);
		}, one.dy, true);
	}
};

// Moves the list along. While it is alive, what is drawn is cut to `view`, and the ends that have more behind them fade
// out over `fade` px. Rows are drawn at their place minus scroll.at.
class ListView {
   public:
	ListView(RenderCore& core, ScrollList& scroll, const D2D1_RECT_F& view, float contentHeight, float fade = 30.0f) {
		scroll.Lay(contentHeight, view.bottom - view.top);
		if (scroll.Step(g_frame.dt)) KeepAnimating();
		ends_.emplace(core, core.listFade_, view, RenderCore::SoftEnds::Along::Y, scroll.FadeAbove(), scroll.FadeBelow(), fade);
	}

   private:
	std::optional<RenderCore::SoftEnds> ends_;
};

// The arrow that leads back to a tab's first page. Its name goes at kBackIndent from the arrow's edge.
constexpr float kBackIndent = 28.0f;
void DrawBackArrow(RenderCore& core, D2D1_POINT_2F c, float hover, float press) {
	const float size = 1.0f - 0.5f * PointerMotion::kSink * press;
	if (hover > 0.003f) core.FillButton(Around(c, 14.0f * size), 14.0f * size, IslandUI::White(Fill::kButton * hover));
	core.glyphs_.DrawIcon(FluentGlyphs::kChevronLeft, c, 20.0f * size, IslandUI::White(0.9f + 0.1f * hover));
}

// One of a pair of arrows, to the page or the month beside this one: a round button of its own. `there`: how much of it
// shows. `enabled`: 0 is as dim as one that leads nowhere.
namespace StepArrows {
	constexpr float kRadius = 14.0f, kGap = 8.0f, kWidth = 4.0f * kRadius + kGap;
	// The middle of one, of a pair that ends at `right`.
	constexpr D2D1_POINT_2F Middle(float right, float y, bool next) { return {right - kRadius - (next ? 0.0f : 2.0f * kRadius + kGap), y}; }
	void Draw(RenderCore& core, D2D1_POINT_2F c, bool next, float hover, float press, float there = 1.0f, float enabled = 1.0f) {
		const float size = 1.0f - PointerMotion::kSink * press;
		core.FillButton(Around(c, kRadius * size), kRadius * size, IslandUI::White((Fill::kButton + (Fill::kLit - Fill::kButton) * hover * enabled) * (0.4f + 0.6f * enabled) * there));
		const Transformed mirrored(core.target_.Get(), D2D1::Matrix3x2F::Scale(next ? -1.0f : 1.0f, 1.0f, c));
		core.glyphs_.DrawIcon(FluentGlyphs::kChevronLeft, c, 16.0f * size, IslandUI::White((0.25f + (Ink::kPrimary - 0.25f) * enabled) * there));
	}
}

// The progress ring: an arc that grows and shrinks while it goes round. By the clock alone, so it turns evenly
// while it comes and goes. `much`: how much of it there is, 0..1.
void DrawSpinner(RenderCore& core, D2D1_RECT_F rect, float alpha, float much, double now, float scale = 1.0f) {
	constexpr double kRound = 2.0;
	constexpr float kRadius = 11.0f, kStroke = 3.0f, kTurns = 2.5f, kLongest = 0.5f, kShortest = 0.04f;
	const float t = static_cast<float>(std::fmod(now, kRound) / kRound);
	const float head = kLongest * SmoothStep01(t * 2.0f), tail = kLongest * SmoothStep01(t * 2.0f - 1.0f);
	const float size = (0.7f + 0.3f * much) * scale;
	core.DrawArc(D2D1::Point2F((rect.left + rect.right) * 0.5f, (rect.top + rect.bottom) * 0.5f), kRadius * size, kStroke * size,
				 kTurns * t + tail, head - tail + kShortest, IslandUI::White(Ink::kPrimary * alpha));
	KeepAnimating();
}
