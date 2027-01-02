namespace Clock {

// How many months the calendar is from this one. Closing the island brings it back.
Drawn<int> g_monthsAway{0};

// The day and the month side by side. The arrows lead to the other months, and the name of one back to this month.
class CalendarView {
   public:
	explicit CalendarView(RenderCore& core) : core_(core), heading_(core, HitKind::Calendar) {}

	// `room`: how far the day has shrunk and moved up for the reminders under it, 0..1.
	void Draw(D2D1_RECT_F rect, const Settings& settings, const SYSTEMTIME& today, float room) {
		Name(today, settings);
		IslandUI::Ui& ui = core_.IslandUiFor(settings, 1.0f);
		const RenderCore::CardSpace card(core_.target_.Get(), rect);
		DrawDay(ui, Around({0.5f * (IslandSpacing::kEdge + kDayRight), kHeadingY}, 0.5f * (kDayRight - IslandSpacing::kEdge), 9.0f), today.wDay, room);

		const int now = MonthOfYear::Of(today).count;
		const Month month = Layout({now + g_monthsAway}, today);
		const bool starts = std::exchange(shownFirstDay_, firstDay_) != firstDay_;   // on another day of the week
		const bool moves = days_.Step(Days(month), starts);
		if (!moves) row_ = month.row;
		const float row = row_.To(month.row, Springs::kSlide, 0.05f);
		turn_.Show(core_, month.of.count, [&](int count, bool stays) {
			Month one = stays ? month : Layout({count}, today);
			if (stays) one.row = row;
			DrawName(ui, one.of, now, stays);
			if (stays) return days_.Draw(core_.target_.Get(), [&](const GlidingText& day, D2D1_POINT_2F at, float px, float alpha) { DrawText(ui, one, day, at, px, alpha); });
			for (const GlidingText& day : Days(one)) DrawText(ui, one, day, day.at, day.px, 1.0f);
		});
		heading_.Step(false, true);
		heading_.DrawArrows(kHeadingY);
	}

   private:
	static constexpr float kHeadingY = 36.0f, kDayRight = kMonthLeft - 14.0f;
	struct Month {
		MonthOfYear of;
		int first = 0, days = 0;   // the column the 1st is in
		int today = 0;             // 0: in another month
		Box grid;
		float column = 0.0f, row = 0.0f;
		Box Cell(int x, int y) const {
			const float left = grid.left + static_cast<float>(x) * column, top = grid.top + static_cast<float>(y) * row;
			return {left, top, left + column, top + row};
		}
	};

	// Even rows: the weekdays, and 4 to 6 weeks.
	Month Layout(MonthOfYear of, const SYSTEMTIME& today) const {
		Month month{.of = of, .first = DaysBeforeMonth(of.Year(), of.Month(), firstDay_), .days = of.Days(),
					.today = of.count == MonthOfYear::Of(today).count ? today.wDay : 0, .grid = {kMonthLeft, 52.0f, kIslandWidth - IslandSpacing::kEdge, 166.0f}};
		month.column = month.grid.W() / 7.0f;
		month.row = month.grid.H() / static_cast<float>((month.first + month.days + 6) / 7 + 1);
		return month;
	}

	// Asks Windows for the names once a day.
	void Name(const SYSTEMTIME& today, const Settings& settings) {
		if (today.wYear == day_.wYear && today.wMonth == day_.wMonth && today.wDay == day_.wDay && settings.firstDayOfWeek == firstDaySetting_) return;
		const auto name = [&](const wchar_t* format) {
			wchar_t text[64] = {};
			GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &today, format, text, ARRAYSIZE(text), nullptr);
			return Capitals(text);
		};
		weekday_ = name(L"dddd");
		for (int weekday = 0; weekday < 7; ++weekday) initials_[weekday] = WeekdayInitial(weekday);
		firstDay_ = FirstWeekday(settings);
		firstDaySetting_ = settings.firstDayOfWeek;
		day_ = today;
	}
	static constexpr float kSmallDay = 0.45f;   // with reminders under it
	void DrawDay(IslandUI::Ui& ui, const Box& row, int day, float room) {
		IslandUI::Text(ui, weekday_, 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, row, SystemColor::kRed);
		const float top = row.top + 12.0f + (row.H() - 16.0f) * 0.5f, size = std::lerp(1.0f, kSmallDay, room);
		// Scaled about the figure's own top left corner, just under the weekday.
		const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(size, size, {row.left, top + 32.0f}) * D2D1::Matrix3x2F::Translation(0.0f, -24.0f * room));
		const TextCache::Zoomed words(TextCache::FromNearest(size, 1.0f, kSmallDay), TextCache::Zoomed::Words::kGrow);
		IslandUI::Text(ui, std::to_wstring(day), 80, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{row.left - 3.0f, top + 2.0f, row.right, top + 108.0f}, IslandUI::White(1.0f));
	}
	// The weekdays' letters, from Sunday = 0, and the days by their number. A column that changes ends fades there.
	static constexpr int kDay = 10;
	std::vector<GlidingText> Days(const Month& month) const {
		std::vector<GlidingText> out;
		const auto add = [&](int key, const std::wstring& text, int column, int line, float px, bool white) {
			out.push_back({.key = key, .text = text, .at = month.Cell(column, line).Center(), .px = px, .ink = white ? IslandUI::White(1.0f) : SystemColor::kSecondaryLabel,
						   .longest = {3.0f * month.column, kIslandHeight}, .aside = month.column});
		};
		const auto weekend = [this](int column) { return IsWeekend((firstDay_ + column) % 7); };
		for (int x = 0; x < 7; ++x) add((firstDay_ + x) % 7, initials_[(firstDay_ + x) % 7], x, 0, kWeekdayPx, !weekend(x));
		for (int day = 1; day <= month.days; ++day) {
			const int at = month.first + day - 1;
			add(kDay + day, std::to_wstring(day), at % 7, 1 + at / 7, kMonthDayPx, day == month.today || !weekend(at % 7));
		}
		return out;
	}
	// With its year, if that is another one.
	void DrawName(IslandUI::Ui& ui, MonthOfYear month, int now, bool live) {
		const std::wstring name = Capitals(FormatIslandDate(month.Day(1), L"", month.Year() == MonthOfYear{now}.Year() ? L"MMMM" : L"MMMM yyyy"));
		const Box room{kMonthLeft + 6.0f, kHeadingY - 9.0f, PageHeading::kArrowsLeft - 8.0f, kHeadingY + 9.0f};
		const bool back = live && month.count != now;
		const Box all{room.left - 8.0f, kHeadingY - 12.0f, std::min(room.right, room.left + IslandUI::WidthOf(ui, name, 12, DWRITE_FONT_WEIGHT_SEMI_BOLD)) + 8.0f, kHeadingY + 12.0f};
		if (live) {
			const PageHeading::Touch touch = heading_.TouchOf(PageHit::kChoose);
			if (const float light = touch.hover + 0.5f * touch.press; back && light > 0.003f) core_.FillButton(all, 0.5f * all.H(), IslandUI::White(Fill::kCard * light));
		}
		IslandUI::Text(ui, name, 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, room, SystemColor::kRed);
		if (back) core_.AddHit(HitKind::Calendar, PageHit::kChoose, all, 0, RenderCore::Pill(all));
	}
	void DrawText(IslandUI::Ui& ui, const Month& month, const GlidingText& day, D2D1_POINT_2F at, float px, float alpha) {
		const TextCache::Row textRow(this, day.key);
		if (day.key > kDay && day.key == kDay + month.today) core_.FillCircle(at, std::min(month.column, month.row) * 0.5f - 0.5f, SystemColor::A(SystemColor::kRed, alpha));
		IslandUI::Text(ui, day.text, px, day.weight, Around(at, month.column * 0.5f, month.row * 0.5f), SystemColor::A(day.ink, alpha), DWRITE_TEXT_ALIGNMENT_CENTER);
	}

	RenderCore& core_;
	SYSTEMTIME day_{};                       // the day the names are for
	std::wstring weekday_;
	std::array<std::wstring, 7> initials_;   // from Sunday
	int firstDay_ = 0;                       // 0 is Sunday
	int firstDaySetting_ = -2;
	int shownFirstDay_ = 0;
	PageHeading heading_;
	MonthTurn turn_;
	GlidingTexts days_;
	Animated row_;                           // how high one is
};

}
