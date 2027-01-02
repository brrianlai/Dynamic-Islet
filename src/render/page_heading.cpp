// The heading of a tab with pages: a chevron beside its name, which opens all of them as a grid, and the arrows to the
// ones beside it. In the card's own 380 x 184.
class PageHeading {
   public:
	// Its clicks are `kind`, with a PageHit or a page's number.
	PageHeading(RenderCore& core, HitKind kind) : core_(core), kind_(kind) {}

	static constexpr float kLeft = IslandSpacing::kEdge, kRight = kIslandWidth - IslandSpacing::kEdge;
	static constexpr float kHeight = 28.0f, kArrowsLeft = kRight - 2.0f * kHeight;
	static constexpr float kChevronRoom = 28.0f;   // after the name
	// How long a name can be that begins at `left`. `end`: where the next thing in the row is.
	static float Room(float left, float end = kArrowsLeft) { return end - 8.0f - kChevronRoom - left; }

	// Once a frame. `chooses`: there are other pages. `steps`: the arrows show.
	void Step(bool chooses, bool steps) {
		chooses_ = chooses, steps_ = steps;
		grid_.To(chooses && g_store.tabs.choosing ? 1.0f : 0.0f, Springs::kMenu);
		turn_.To(chooses && g_store.tabs.choosing ? 1.0f : 0.0f, Springs::kQuick);
		choice_.To(chooses ? 1.0f : 0.0f, Springs::kChange);
		arrows_.To(steps ? 1.0f : 0.0f, Springs::kChange);
	}
	// The grid covers the page, or is about to.
	bool Choosing() const { return chooses_ && g_store.tabs.choosing; }
	float PageShown() const { return 1.0f - SmoothStep01(grid_ * 2.0f); }

	// Behind the name, which begins at `left` and is `width` long. `there`: 0 while the name is elsewhere.
	void DrawChoice(float left, float width, float y, float there = 1.0f) {
		const float seen = std::clamp<float>(choice_, 0.0f, 1.0f) * there;
		if (seen <= 0.003f) return void(width_ = width);
		const float end = left + width_.Travel(width, Springs::kSlide, 0.05f);
		const Box all{left - 9.0f, y - kHeight * 0.5f, end + kChevronRoom, y + kHeight * 0.5f};
		const Touch touch = TouchOf(PageHit::kChoose);
		if (const float light = touch.hover + 0.5f * touch.press; light > 0.003f) core_.FillRound(all, kHeight * 0.5f, IslandUI::White(Fill::kCard * light * seen));
		const D2D1_POINT_2F c{end + 16.0f, y};
		const float size = 1.0f - PointerMotion::kSink * touch.press;
		core_.FillCircle(c, 9.0f * size, IslandUI::White(Fill::kButton * seen));
		if (chooses_) core_.AddHit(kind_, PageHit::kChoose, all, 0, RenderCore::Pill(all.Inset(2.0f, 2.0f)));
		const Transformed turned(core_.target_.Get(), D2D1::Matrix3x2F::Rotation(ReduceMotion() ? -90.0f : std::lerp(-90.0f, 90.0f, turn_.value), c));   // down, and up while the grid is open
		core_.glyphs_.DrawIcon(FluentGlyphs::kChevronLeft, c, 11.0f * size, IslandUI::White(Ink::kPrimary * seen));
	}
	void DrawArrows(float y) {
		const float seen = std::clamp<float>(arrows_, 0.0f, 1.0f);
		if (seen <= 0.003f) return;
		core_.FillRound(D2D1::RectF(kArrowsLeft, y - kHeight * 0.5f, kRight, y + kHeight * 0.5f), kHeight * 0.5f, IslandUI::White(Fill::kCard * seen));
		for (const int hit : {PageHit::kPrevious, PageHit::kNext}) {
			const bool next = hit == PageHit::kNext;
			const D2D1_POINT_2F c{kArrowsLeft + kHeight * (next ? 1.5f : 0.5f), y};
			const Touch touch = TouchOf(hit);
			if (touch.hover > 0.003f) core_.FillCircle(c, kHeight * 0.5f - 2.0f, IslandUI::White(Fill::kCard * touch.hover * seen));
			{
				const Transformed mirrored(core_.target_.Get(), D2D1::Matrix3x2F::Scale(next ? -1.0f : 1.0f, 1.0f, c));
				core_.glyphs_.DrawIcon(FluentGlyphs::kChevronLeft, c, 16.0f * (1.0f - PointerMotion::kSink * touch.press), IslandUI::White(Ink::kPrimary * seen));
			}
			if (steps_) core_.AddHit(kind_, hit, Around(c, kHeight * 0.5f, kHeight * 0.5f + 4.0f), 0, RenderCore::Round(c, kHeight * 0.5f - 2.0f));
		}
	}
	// All of `pages`, three in a row from `top` down. One that comes or goes, by a setting, fades,
	// and the others glide. `nameOf(page)`, and `icon(page, middle, size, ink)` draws its icon.
	template <class NameOf, class Icon>
	void DrawGrid(IslandUI::Ui& ui, const std::vector<int>& pages, int chosen, float top, const NameOf& nameOf, const Icon& icon) {
		const float seen = SmoothStep01((grid_ - 0.25f) / 0.75f);
		if (seen <= 0.003f) return;
		constexpr int kColumns = 3;
		constexpr float kGap = 6.0f, kBottom = 168.0f, kTallest = 33.0f;
		const int rows = (static_cast<int>(pages.size()) + kColumns - 1) / kColumns;
		const float high = std::min(kTallest, (kBottom - top - kGap * static_cast<float>(rows - 1)) / static_cast<float>(rows));
		const Box area{kLeft, top, kRight, top + high * static_cast<float>(rows) + kGap * static_cast<float>(rows - 1)};
		const RenderCore::Fade fade(core_, seen);
		for (const int page : pages) cells_.try_emplace(page);
		for (auto& [page, place] : cells_) {
			const auto at = std::ranges::find(pages, page);
			const bool shows = at != pages.end();
			if (shows) {
				const Box to = Cell(area, kColumns, rows, static_cast<int>(at - pages.begin()), kGap);
				if (place.seen <= 0.0f) place.left = to.left, place.top = to.top;
				place.left.To(to.left, Springs::kSlide, 0.02f), place.top.To(to.top, Springs::kSlide, 0.02f);
			}
			const float there = std::clamp(place.seen.To(shows ? 1.0f : 0.0f, Springs::kChange), 0.0f, 1.0f);
			if (there <= 0.003f) continue;
			const Box cell{place.left, place.top, place.left + (area.W() - 2.0f * kGap) / kColumns, place.top + high_.To(high, Springs::kSlide, 0.02f)};
			const RenderCore::Fade comes(core_, there);
			const Touch touch = TouchOf(page);
			const float grown = ReduceMotion() ? 1.0f : 0.94f + 0.06f * grid_, size = grown * (1.0f - 0.25f * PointerMotion::kSink * touch.press);
			const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(size, size, cell.Center()));
			const TextCache::Zoomed words(size, TextCache::Zoomed::Words::kKeep);
			const float on = page == chosen ? 1.0f : 0.0f;
			core_.FillRound(cell, 12.0f, IslandUI::White(std::lerp(Fill::kCard, 0.22f, on) + Fill::kHover * touch.hover));
			icon(page, D2D1::Point2F(cell.left + 16.0f, cell.Center().y), 14.0f, Ink::kPrimary);
			IslandUI::Text(ui, nameOf(page), 12, IslandUI::kQuietWeight, D2D1::RectF(cell.left + 28.0f, cell.top, cell.right - 3.0f, cell.bottom), IslandUI::White(Ink::kPrimary));
			if (Choosing() && shows) core_.AddHit(kind_, page, cell, 0, RenderCore::Outline{cell, 12.0f});
		}
	}

	struct Touch { float hover, press; };
	// How a button of this kind answers the pointer.
	Touch TouchOf(int index) {
		auto& [hover, press] = feels_[index];
		return {PointerMotion::Hover(hover, g_store.pointer.Hovered(kind_) == index), PointerMotion::Press(press, g_store.pointer.Pressed(kind_) == index)};
	}

   private:
	RenderCore& core_;
	const HitKind kind_;
	bool chooses_ = false, steps_ = false;
	Animated grid_, turn_, choice_, arrows_, width_;
	struct Place { Animated left, top, seen; };
	std::map<int, Place> cells_;
	Animated high_;   // each of them
	std::map<int, std::pair<Animated, Animated>> feels_;
};
