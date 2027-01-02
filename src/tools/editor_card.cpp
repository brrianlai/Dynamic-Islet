// The row of the list that a reminder is written in: its name, and the pull-downs for its date and time under it.
namespace Tools {

class EditorCard : ToolPart {
   public:
	using ToolPart::ToolPart;
	static constexpr float kRoom = 76.0f;   // that it takes in the list
	FieldView field_{kit_};

	// Once a frame. `id`: the reminder being changed, or 0. `place`: how far down the list. True as it opens.
	bool Step(bool writing, int64_t id, float place, const Settings& settings) {
		const bool here = seen_.Here();
		if (!here) cards_.clear();
		const bool opens = writing && (cards_.empty() || cards_.back().leaves || cards_.back().id != id);
		if (opens || (!writing && !cards_.empty())) for (Card& card : cards_) card.leaves = true;
		if (opens) {
			Card& card = cards_.emplace_back();
			card.id = id;
			if (here) card.shown = 0.0f;
		}
		for (Card& card : cards_) {
			card.shown.To(card.leaves ? 0.0f : 1.0f, Springs::kChange);
			if (!card.leaves) card.Read(settings), card.place.To(place, Springs::kSlide, 0.05f);
			for (size_t i = 0; i < card.chips.size(); ++i) card.chips[i].wide.To(WidthOf(card.chips[i]), Springs::kSlide, 0.05f);
		}
		std::erase_if(cards_, [](const Card& card) { return card.leaves && card.shown <= 0.003f; });
		return opens;
	}
	// How much of that reminder's own row it covers.
	float Over(int64_t id) const {
		float most = 0.0f;
		for (const Card& card : cards_) if (card.id == id) most = std::max<float>(most, card.shown);
		return std::clamp(most, 0.0f, 1.0f);
	}
	// `circle(c)`: the one in front of every reminder.
	template <class Circle>
	void Draw(IslandUI::Ui& ui, const Box& view, float scrolled, double now, bool live, const Circle& circle) {
		ui_ = &ui;
		for (Card& card : cards_) {
			const float shown = std::clamp<float>(card.shown, 0.0f, 1.0f);
			DrawFaded(core_, shown, 0.0f, [&] { DrawCard(ui, card, view, view.top + card.place - scrolled + 1.0f, now, live && !card.leaves, shown, circle); });
		}
	}

   private:
	static constexpr float kTall = 72.0f, kLine = 36.0f, kRoundCard = 14.0f, kChip = 26.0f;
	static constexpr float kText = kPage.left + kBackIndent;
	struct Chip {
		std::wstring text;    // stays as it goes
		bool set = false;
		Animated wide{kChip};
	};
	// As it was last, for one that makes way.
	struct Card {
		int64_t id = 0;
		std::wstring name;
		int day = 1;          // on the calendar's icon
		std::array<Chip, 2> chips;
		Animated place, shown;
		bool leaves = false;
		void Read(const Settings& settings) {
			name = g_editor.name.text;
			day = g_editor.day.value_or(Today()).wDay;
			if ((chips[0].set = g_editor.day.has_value())) chips[0].text = DescribeDay(*g_editor.day);
			if ((chips[1].set = g_editor.minute.has_value())) chips[1].text = DescribeTime(LocalFromUnix(UnixAt(Today(), *g_editor.minute)), settings);
		}
	};
	float WidthOf(const Chip& chip) const {
		return chip.set && ui_ ? std::ceil(IslandUI::WidthOf(*ui_, chip.text, 12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD)) + 39.0f : kChip;
	}

	// It grows out of a row, and its chips come with the second half.
	template <class Circle>
	void DrawCard(IslandUI::Ui& ui, Card& card, const Box& view, float top, double now, bool live, float shown, const Circle& circle) {
		const Box all{view.left, top, view.right, top + std::lerp(kLine, kTall, ReduceMotion() ? 1.0f : shown)};
		core_.FillRound(all, kRoundCard, IslandUI::White(Fill::kCard));
		const float middle = top + 0.5f * kLine;
		circle(D2D1_POINT_2F{kPage.left + 8.0f, middle});
		const bool saved = card.id != 0;
		const Box line{kText - FieldView::kLinePad, middle - 14.0f, all.right - (saved ? 40.0f : 10.0f), middle + 14.0f};
		const wchar_t* const hint = saved ? L"Name" : L"New reminder";
		if (!card.leaves) {
			field_.Draw(ui, ToolHit::kFieldName, line.Moved(live ? field_.Shake(now) : 0.0f, 0.0f), 13.0f, hint, now, live, {Accent::kReminder, false, view});
		} else {
			kit_.Label(ui, card.name.empty() ? hint : card.name, 13.0f, card.name.empty() ? DWRITE_FONT_WEIGHT_MEDIUM : DWRITE_FONT_WEIGHT_SEMI_BOLD, line.Inset(FieldView::kLinePad, 0.0f),
					   card.name.empty() ? SystemColor::kFaintLabel : IslandUI::White(Ink::kPrimary));
		}
		if (saved) DrawBin({all.right - 21.0f, middle}, view, live);
		DrawFaded(core_, SmoothStep01((shown - 0.4f) / 0.6f), 0.0f, [&] {
			float left = kText;
			for (size_t i = 0; i < card.chips.size(); ++i) {
				const Box box{left, top + 38.0f, left + std::max<float>(kChip, card.chips[i].wide), top + 38.0f + kChip};
				DrawChip(ui, card, i, box, view, live);
				left = box.right + 6.0f;
			}
		});
	}
	// Turns red once the pointer or the keys are on it.
	void DrawBin(D2D1_POINT_2F c, const Box& view, bool live) {
		const float over = kit_.Hover(ToolHit::kDelete), warns = std::max(over, kit_.Focused(ToolHit::kDelete, live)), sunk = 1.0f - 0.5f * PointerMotion::kSink * kit_.Press(ToolHit::kDelete);
		if (over > 0.003f) core_.FillButton(Around(c, 13.0f * sunk), 13.0f * sunk, SystemColor::A(SystemColor::kSoftRed, Tint::kTrack * over));
		kit_.Icon(FluentGlyphs::kDelete, c, 16.0f * sunk, IslandUI::Mix(SystemColor::kSecondaryLabel, SystemColor::kSoftRed, warns));
		kit_.KeysHere(ToolHit::kDelete, Around(c, 13.0f), 13.0f, live);
		if (live) kit_.ListHit(view, ToolHit::kDelete, Around(c, 15.0f), RenderCore::Round(c, 13.0f));
	}
	// A round button with an icon. Once something is picked, it has that beside it, in blue.
	void DrawChip(IslandUI::Ui& ui, const Card& card, size_t i, const Box& box, const Box& view, bool live) {
		const Chip& chip = card.chips[i];
		const int id = i == 0 ? ToolHit::kChipDate : ToolHit::kChipTime;
		const float set = std::clamp((box.W() - kChip) / 30.0f, 0.0f, 1.0f), hover = live ? kit_.Hover(id) : 0.0f, press = live ? kit_.Press(id) : 0.0f;
		const float lit = 1.0f + 0.35f * hover, dim = 1.0f - Ink::kPressed * press;
		core_.FillButton(box.Inset(press, press), 0.5f * kChip - press, IslandUI::Mix(IslandUI::White(Fill::kButton * lit), SystemColor::A(Accent::kReminder, Tint::kTrack * lit), set));
		const D2D1_COLOR_F ink = SystemColor::A(IslandUI::Mix(IslandUI::White(Ink::kPrimary), Accent::kReminder, set), dim);
		const D2D1_POINT_2F c{box.left + 0.5f * kChip, box.Center().y};
		if (i == 0) kit_.DayIcon(ui, c, 16.0f, card.day, ink);
		else kit_.Icon(FluentGlyphs::kTimer, c, 15.0f, ink);
		if (set > 0.003f) {
			core_.target_->PushAxisAlignedClip(box, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
			const Box words{box.left + kChip + 1.0f, box.top, box.left + 300.0f, box.bottom};
			if (card.leaves) kit_.Label(ui, chip.text, 12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, words, SystemColor::A(ink, set));
			else kit_.SwapLabel(ui, id, chip.text, 12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, words, SystemColor::A(ink, set));
			core_.target_->PopAxisAlignedClip();
		}
		kit_.KeysHere(id, box, 0.5f * kChip, live);
		if (live) kit_.ListHit(view, id, box, RenderCore::Pill(box));
	}

	std::vector<Card> cards_;   // the last one is the one being written, unless that leaves too
	IslandUI::Ui* ui_ = nullptr;
	Presence seen_;
};

}
