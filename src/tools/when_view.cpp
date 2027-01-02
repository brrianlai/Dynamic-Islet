// The date and time of a reminder: both with a switch at the left, and the month at the right. What is picked is in
// reminder_editor.cpp.
namespace Tools {

class WhenView : ToolPart {
   public:
	using ToolPart::ToolPart;

	void Draw(IslandUI::Ui& ui, const Settings& settings, bool live) {
		if (live) g_form.UseClock(Uses12Hours(settings));
		DrawHeader(ui, live);
		core_.FillRound(kCard, kCardRound, IslandUI::White(Fill::kCard));
		core_.FillRound(Box{kCard.left + 12.0f, kCard.Center().y - 0.5f, kCard.right, kCard.Center().y + 0.5f}, 0.0f, IslandUI::White(Fill::kLine));
		DrawRow(ui, 0, L"Date", ToolHit::kDateSwitch, g_form.day.has_value(), live, [&](const Box& line, float alpha) {
			if (g_form.day) day_ = DescribeDay(*g_form.day);
			kit_.SwapLabel(ui, ToolHit::kDateSwitch, day_, kValuePx, DWRITE_FONT_WEIGHT_SEMI_BOLD, line, SystemColor::A(Accent::kReminder, alpha));
		});
		DrawRow(ui, 1, L"Time", ToolHit::kTimeSwitch, g_form.timed, live, [&](const Box& line, float alpha) { DrawTime(ui, line, alpha, live && g_form.timed); });
		DrawMonth(ui, settings, live);
	}

   private:
	static constexpr Box kCard{kPage.left, 58.0f, kPage.left + 122.0f, 162.0f};
	static constexpr float kValuePx = 11.5f, kRowTall = 52.0f;

	// A cross to leave it as it was, the month with its arrows, and a check mark.
	void DrawHeader(IslandUI::Ui& ui, bool live) {
		const float y = kHeader.Center().y;
		const D2D1_POINT_2F leave{kHeader.left + 5.0f, y}, finish{kHeader.right - StepArrows::kRadius, y};
		const float hover = kit_.Hover(ToolHit::kBack), size = 1.0f - 0.5f * PointerMotion::kSink * kit_.Press(ToolHit::kBack);
		if (hover > 0.003f) core_.FillButton(Around(leave, 14.0f * size), 14.0f * size, IslandUI::White(Fill::kButton * hover));
		kit_.KeysHere(ToolHit::kBack, Around(leave, 11.0f), 11.0f, live);
		kit_.Icon(FluentGlyphs::kDismiss, leave, 15.5f * size, IslandUI::White(0.9f + 0.1f * hover));
		if (live) core_.AddHit(HitKind::Tool, ToolHit::kBack, Around(leave, 16.0f));
		kit_.Label(ui, L"Date & time", 15.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{kHeader.left + kBackIndent, y - 12.0f, kMonth.left - 4.0f, y + 12.0f}, IslandUI::White(1.0f));

		const float arrows = finish.x - StepArrows::kRadius - StepArrows::kGap;
		const MonthOfYear month = g_form.month;
		kit_.SwapLabel(ui, kSwapMonth, FormatIslandDate(month.Day(1), L"", month.Year() == ThisMonth().Year() ? L"MMMM" : L"MMM yyyy"), 13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD,
					   Box{kMonth.left + 8.0f, y - 12.0f, arrows - StepArrows::kWidth - 4.0f, y + 12.0f}, IslandUI::White(1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, month.count);
		for (const int id : {ToolHit::kMonthBack, ToolHit::kMonthNext}) {
			const bool next = id == ToolHit::kMonthNext, leads = next || month.count > ThisMonth().count;
			const D2D1_POINT_2F c = StepArrows::Middle(arrows, y, next);
			StepArrows::Draw(core_, c, next, kit_.Hover(id), 0.5f * kit_.Press(id), 1.0f, kit_.Mix(id * 4 + 1, leads));
			kit_.KeysHere(id, Around(c, StepArrows::kRadius), StepArrows::kRadius, live);
			if (live && leads) core_.AddHit(HitKind::Tool, id, Around(c, StepArrows::kRadius + 0.5f * StepArrows::kGap), 0, RenderCore::Round(c, StepArrows::kRadius));
		}
		const Pushed b = kit_.RoundButton(ToolHit::kSubmit, finish, 14.0f, Accent::kReminder, live);
		kit_.KeysHere(ToolHit::kSubmit, Around(finish, 14.0f), 14.0f, live);
		kit_.Icon(FluentGlyphs::kCheck, finish, 17.0f * b.size, IslandUI::Black(Ink::kOnTint * b.alpha));
	}

	// Off, its name is in the middle. On, that makes room for what is picked, which fades in under it.
	template <class Value>
	void DrawRow(IslandUI::Ui& ui, int row, const wchar_t* name, int id, bool on, bool live, const Value& value) {
		const Box all = kCard.Top(kRowTall).Moved(12.0f, kRowTall * static_cast<float>(row));
		const float way = on_[row].To(on ? 1.0f : 0.0f, Springs::kSlide), y = all.Center().y;
		const float lift = ReduceMotion() ? (on ? 1.0f : 0.0f) : way, seen = ReduceMotion() ? kit_.Mix(id * 4 + 1, on) : SmoothStep01((way - 0.35f) / 0.65f);
		kit_.Label(ui, name, 13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{all.left, y - 10.0f, all.right, y + 10.0f}.Moved(0.0f, -8.0f * lift), IslandUI::White(Ink::kPrimary));
		if (seen > 0.003f) value(Box{all.left, y - 9.0f, kCard.right - 50.0f, y + 9.0f}.Moved(0.0f, 9.0f + Shift(6.0f * (1.0f - seen))), seen);

		// The switch. Its knob gets longer while it is pressed.
		const Box track = Box{kCard.right - 48.0f, y - 11.0f, kCard.right - 10.0f, y + 11.0f};
		const float press = kit_.Press(id), at = std::clamp(way, 0.0f, 1.0f), wide = 18.0f + 4.0f * std::min(1.0f, press), lit = kit_.Hover(id);
		core_.FillRound(track, 11.0f, IslandUI::Mix(IslandUI::White(Fill::kButton + 0.06f * lit), SystemColor::A(Accent::kReminder, 0.92f + 0.08f * lit), at));
		const float left = std::lerp(track.left + 2.0f, track.right - 2.0f - wide, way);
		core_.FillRound(Box{left, track.top + 2.0f, left + wide, track.bottom - 2.0f}, 9.0f, IslandUI::White(1.0f));
		kit_.KeysHere(id, track, 11.0f, live);
		if (live) core_.AddHit(HitKind::Tool, id, track.Inset(-8.0f, -8.0f), 0, RenderCore::Pill(track));
	}

	// The hour, the minutes, and AM or PM, each to type, turn with the wheel, or click.
	void DrawTime(IslandUI::Ui& ui, const Box& line, float alpha, bool live) {
		float left = line.left;
		const auto part = [&](int id, const std::wstring& text, bool faint) {
			const float width = std::ceil(kit_.WidthOfTime(ui, text, kValuePx, true));
			const Box box{left - 3.0f, line.top, left + width + 3.0f, line.bottom};
			const float on = kit_.Focused(id, live);
			core_.FillRound(box, 5.0f, IslandUI::Mix(IslandUI::White(Fill::kButton * kit_.Hover(id) * alpha), SystemColor::A(Accent::kReminder, Tint::kSelected * alpha), on));
			kit_.Label(ui, text, kValuePx, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{left, line.top, left + width + 1.0f, line.bottom}, SystemColor::A(Accent::kReminder, alpha * (faint ? 0.4f : 1.0f)),
					   DWRITE_TEXT_ALIGNMENT_LEADING, true);
			if (live) core_.AddHit(HitKind::Tool, id, box);
			left += width;
		};
		const auto number = [&](int id) {
			const NumberField& field = *g_form.Number(id);
			const std::wstring& text = field.text.empty() ? field.before : field.text;
			const bool bare = g_form.use12 && id == ToolHit::kFieldHours;   // "9", not "09"
			part(id, text.size() < 2 && !bare ? L"0" + text : text, field.text.empty());
		};
		number(ToolHit::kFieldHours);
		kit_.Label(ui, L":", kValuePx, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{left, line.top, left + 6.0f, line.bottom}, SystemColor::A(Accent::kReminder, alpha), DWRITE_TEXT_ALIGNMENT_CENTER);
		left += 6.0f;
		number(ToolHit::kFieldMinutes);
		left += 5.0f;
		if (g_form.use12) part(ToolHit::kAmPm, g_form.pm ? L"PM" : L"AM", false);
	}

	// Days gone by are dim, today is blue, and the one that is picked has a circle behind it.
	static constexpr Box kMonth{kPage.left + 134.0f, 50.0f, kPage.right, 166.0f};
	static constexpr float kFirstWeek = 75.0f, kLastWeek = 155.0f, kDayRound = 10.0f;   // the middles of a month's first and last row
	static constexpr float kColumn = kMonth.W() / 7.0f;
	void DrawMonth(IslandUI::Ui& ui, const Settings& settings, bool live) {
		const int first = FirstWeekday(settings);
		StepPicked();
		const bool starts = std::exchange(firstDay_, first) != first;   // on another day of the week
		std::vector<GlidingText> weekdays;
		for (int i = 0; i < 7; ++i) {
			const int weekday = (first + i) % 7;
			weekdays.push_back(InMonth(weekday, WeekdayInitial(weekday), Cell(kMonth.Top(16.0f), 7, 1, i).Center(), kWeekdayPx, IsWeekend(weekday) ? SystemColor::kSecondaryLabel : IslandUI::White(1.0f)));
		}
		weekdays_.Step(std::move(weekdays), starts);
		weekdays_.Draw(core_.target_.Get(), [&](const GlidingText& text, D2D1_POINT_2F at, float, float alpha) { DrawInMonth(ui, text, at, alpha); });
		days_.Step(DaysOf(g_form.month), starts);
		turn_.Show(core_, g_form.month.count, [&](int count, bool stays) {
			const MonthOfYear month{count};
			if (stays) days_.Draw(core_.target_.Get(), [&](const GlidingText& day, D2D1_POINT_2F at, float, float alpha) { DrawDay(ui, month, day, at, alpha); });
			else for (const GlidingText& day : DaysOf(month)) DrawDay(ui, month, day, day.at, 1.0f);
			if (!stays || !live) return;
			for (int d = 1; d <= month.Days(); ++d) if (!EarlierDay(month.Day(d), Today())) core_.AddHit(HitKind::Tool, ToolHit::kDayFirst + d, CellOf(month, d));
		});
		const SYSTEMTIME on = g_form.day.value_or(Today());
		if (g_form.tabbed && MonthOfYear::Of(on).count == g_form.month.count) kit_.KeysHere(ToolHit::kDayFirst, Around(CellOf(g_form.month, on.wDay).Center(), kDayRound), kDayRound, live);
	}
	// One that changes ends as the week starts on another day fades there.
	static GlidingText InMonth(int key, std::wstring text, D2D1_POINT_2F at, float px, const D2D1_COLOR_F& ink, bool ticks = false) {
		return {.key = key, .text = std::move(text), .at = at, .px = px, .ink = ink, .ticks = ticks, .longest = {3.0f * kColumn, kIslandHeight}, .aside = kColumn};
	}
	void DrawInMonth(IslandUI::Ui& ui, const GlidingText& text, D2D1_POINT_2F at, float alpha) {
		const TextCache::Row textRow(this, text.key);
		kit_.Label(ui, text.text, text.px, text.weight, Around(at, 0.5f * kColumn, kDayRound), SystemColor::A(text.ink, alpha), DWRITE_TEXT_ALIGNMENT_CENTER, text.ticks);
	}
	// The weeks take the same room, however many there are.
	Box CellOf(MonthOfYear month, int day) const {
		const int lead = DaysBeforeMonth(month.Year(), month.Month(), firstDay_), weeks = (lead + month.Days() + 6) / 7;
		const float half = 0.5f * (kLastWeek - kFirstWeek) / static_cast<float>(weeks - 1);
		return Cell(Box{kMonth.left, kFirstWeek - half, kMonth.right, kLastWeek + half}, 7, weeks, lead + day - 1);
	}
	// The day that is picked lights up as the last one goes out.
	static int KeyOf(MonthOfYear month, int day) { return month.count * 32 + day; }
	void StepPicked() {
		const bool here = seen_.Here();
		if (!here) picked_.clear();
		const int key = g_form.day ? KeyOf(MonthOfYear::Of(*g_form.day), g_form.day->wDay) : -1;
		if (key >= 0 && !picked_.contains(key)) picked_[key] = here ? 0.0f : 1.0f;
		for (auto& [day, lit] : picked_) lit.To(day == key ? 1.0f : 0.0f, Springs::kQuick);
		std::erase_if(picked_, [&](const auto& one) { return one.first != key && one.second <= 0.003f; });
	}
	float Picked(MonthOfYear month, int day) const {
		const auto lit = picked_.find(KeyOf(month, day));
		return lit == picked_.end() ? 0.0f : std::clamp<float>(lit->second, 0.0f, 1.0f);
	}
	// By their number.
	std::vector<GlidingText> DaysOf(MonthOfYear month) const {
		const SYSTEMTIME today = Today();
		std::vector<GlidingText> out;
		for (int d = 1; d <= month.Days(); ++d) {
			const SYSTEMTIME day = month.Day(d);
			const D2D1_COLOR_F ink = EarlierDay(day, today) ? SystemColor::kFaintLabel
									 : SameDay(day, today)    ? Accent::kReminder
									 : IsWeekend(day.wDayOfWeek) ? SystemColor::kSecondaryLabel
																 : IslandUI::White(Ink::kPrimary);
			out.push_back(InMonth(d, std::to_wstring(d), CellOf(month, d).Center(), kMonthDayPx, IslandUI::Mix(ink, IslandUI::Black(Ink::kOnTint), Picked(month, d)), true));
		}
		return out;
	}
	void DrawDay(IslandUI::Ui& ui, MonthOfYear month, const GlidingText& text, D2D1_POINT_2F at, float alpha) {
		const SYSTEMTIME day = month.Day(text.key);
		const float over = kit_.Hover(ToolHit::kDayFirst + text.key), picked = Picked(month, text.key);
		if (picked > 0.003f) core_.FillCircle(at, kDayRound, SystemColor::A(Accent::kReminder, alpha * picked));
		if (!EarlierDay(day, Today()) && over * (1.0f - picked) > 0.003f) core_.FillCircle(at, kDayRound, IslandUI::White(Fill::kLit * over * (1.0f - picked) * alpha));
		DrawInMonth(ui, text, at, alpha);
	}

	std::map<int, Animated> picked_;   // by day, those that are lit
	Presence seen_;
	std::array<Animated, 2> on_;   // the date's switch, and the time's
	std::wstring day_;             // stays while it fades
	int firstDay_ = 0;
	GlidingTexts weekdays_, days_;
	MonthTurn turn_;
};

}
