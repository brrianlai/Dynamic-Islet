// The hours, minutes, and seconds of a new timer. Each is a wheel to drag, flick, or scroll, and a number to type.
namespace Tools {

class LengthWheels : ToolPart {
   public:
	using ToolPart::ToolPart;

	// Leaving, it stays as it was: the form may be for something else by then.
	void Draw(IslandUI::Ui& ui, float aside, bool live) {
		static constexpr const wchar_t* kUnits[3] = {L"hour", L"minute", L"second"};
		const Box all = Box{kPage.left, kPageTop, kPage.right, kPage.bottom}.Moved(aside, 0.0f);
		static_assert(kPage.bottom - kPageTop == kLengthTileH);
		for (int i = 0; i < 3; ++i) {
			const int id = ToolHit::kFieldHours + i, more = ToolHit::kMoreFirst + i, less = ToolHit::kLessFirst + i;
			const Box tile = Cell(all, 3, 1, i, kApart);
			Wheel& wheel = wheels_[static_cast<size_t>(i)];
			if (live) wheel.Read(id);
			const float lit = kit_.Focused(id, live), held = kit_.Mix(id * 4 + 1, wheel.held);
			const float over = std::max({kit_.Hover(id), kit_.Hover(more), kit_.Hover(less), held});
			core_.FillRound(tile, kTileRound, IslandUI::Mix(IslandUI::White(Fill::kCard + 0.4f * (Fill::kLit - Fill::kCard) * over), SystemColor::A(SystemColor::kOrange, Tint::kSelected), lit));
			DrawNumbers(ui, wheel, tile, lit, kit_.Mix(id * 4 + 2, wheel.out));
			DrawUnit(ui, kUnits[i], wheel, Box{tile.left, tile.bottom - 21.0f, tile.right, tile.bottom - 3.0f}, IslandUI::Mix(SystemColor::kSecondaryLabel, SystemColor::kOrange, lit));
			if (!live) continue;
			core_.AddHit(HitKind::Tool, id, tile, 0, RenderCore::Outline{tile, kTileRound});
			for (const auto& [part, area] : {std::pair{less, tile.Top(27.0f)}, {more, Box{tile.left, tile.top + 61.0f, tile.right, tile.top + 84.0f}}}) {
				if (HitRegion* hit = core_.AddHit(HitKind::Tool, part, area)) hit->partOf = id;
			}
		}
	}

   private:
	struct Wheel {
		SliderGlide glide;
		int goal = 0;          // the number in the middle, or on its way there. It counts on where the minutes go round
		int from = 0;          // the same as it was taken in hand
		int value = 0, most = 0;
		bool round = false;    // after the last comes the first
		bool held = false;
		bool out = false;      // taken out, and nothing typed yet
		float at = 0.0f;       // what is in the middle now
		Animated many;         // how much of the unit's "s" there is

		void Read(int id) {
			const NumberField& number = *g_form.Number(id);
			const LengthWheel& hand = g_ui.wheel;
			value = std::min(number.Value(), number.most), most = number.most, round = id != ToolHit::kFieldHours, out = number.text.empty();
			if (!std::exchange(held, hand.id == id && hand.dragged) && held) from = goal;
			// Where that number is the nearest.
			const float near_ = held ? static_cast<float>(from) + hand.moved : static_cast<float>(goal);
			const int count = most + 1;
			goal = round ? value + count * static_cast<int>(std::lround((near_ - static_cast<float>(value)) / static_cast<float>(count))) : value;
			const float to = held ? near_ : static_cast<float>(goal);
			if (!held && ReduceMotion()) glide.Snap(to);
			glide.Glide(to, held);
			at = glide.shown.value;
		}
	};

	// "minute" makes room for its "s", which comes out from behind it.
	void DrawUnit(IslandUI::Ui& ui, const std::wstring& unit, Wheel& wheel, const Box& line, const D2D1_COLOR_F& ink) {
		constexpr float kPx = 12.0f;
		constexpr DWRITE_FONT_WEIGHT kWeight = DWRITE_FONT_WEIGHT_SEMI_BOLD;
		const float many = std::clamp(wheel.many.To(wheel.value == 1 ? 0.0f : 1.0f, Springs::kChange), 0.0f, 1.0f), there = ReduceMotion() ? wheel.many.goal : many;
		const float one = IslandUI::WidthOf(ui, unit, kPx, kWeight), all = IslandUI::WidthOf(ui, unit + L"s", kPx, kWeight);
		const float left = line.Center().x - 0.5f * std::lerp(one, all, there), end = left + one;
		kit_.Label(ui, unit, kPx, kWeight, Box{left, line.top, end + 1.0f, line.bottom}, ink);
		const float seen = SmoothStep01((many - 0.3f) / 0.7f);
		if (seen > 0.003f) kit_.Label(ui, L"s", kPx, kWeight, Box{end, line.top, end + 20.0f, line.bottom}.Moved((all - one) * (there - 1.0f), 0.0f), SystemColor::A(ink, seen));
	}
	// The one in the middle is large. Those above and below are small and faint, and the next ones have faded out.
	void DrawNumbers(IslandUI::Ui& ui, const Wheel& wheel, const Box& tile, float lit, float out) {
		constexpr float kLarge = 34.0f, kSmall = 19.0f, kFaint = 0.34f, kTaken = 0.32f;
		const D2D1_COLOR_F white = IslandUI::White(Ink::kPrimary);
		const D2D1_COLOR_F ink = SystemColor::A(IslandUI::Mix(white, SystemColor::kOrange, lit), 1.0f - (1.0f - kTaken) * out);
		const D2D1_POINT_2F middle{tile.Center().x, tile.top + 44.0f};
		core_.target_->PushAxisAlignedClip(D2D1::RectF(tile.left, tile.top + 2.0f, tile.right, tile.top + 86.0f), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
		const int nearest = static_cast<int>(std::lround(wheel.at)), count = wheel.most + 1;
		for (int k = nearest - 2; k <= nearest + 2; ++k) {
			if (!wheel.round && (k < 0 || k > wheel.most)) continue;
			const float off = static_cast<float>(k) - wheel.at, away = std::fabs(off), far_ = std::min(1.0f, away);
			const float alpha = away <= 1.0f ? std::lerp(1.0f, kFaint, SmoothStep01(far_)) : kFaint * (1.0f - SmoothStep01((away - 1.0f) / 0.55f));
			if (alpha <= 0.003f) continue;
			const float scale = std::lerp(kLarge, kSmall, far_) / kLarge;
			const TextCache::Row textRow(&wheel, k);
			const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(scale, scale) * D2D1::Matrix3x2F::Translation(middle.x, middle.y + off * LengthWheel::kStep));
			const TextCache::Zoomed words(scale, TextCache::Zoomed::Words::kGrow);
			kit_.Label(ui, std::to_wstring((k % count + count) % count), kLarge, DWRITE_FONT_WEIGHT_SEMI_BOLD, Around({0.0f, 0.0f}, 40.0f, 30.0f),
					   SystemColor::A(IslandUI::Mix(ink, white, far_), alpha), DWRITE_TEXT_ALIGNMENT_CENTER, true);
		}
		core_.target_->PopAxisAlignedClip();
	}

	static constexpr float kTileRound = 20.0f;
	std::array<Wheel, 3> wheels_;
};

}
