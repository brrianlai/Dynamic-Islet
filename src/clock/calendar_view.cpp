namespace Clock {

class CalendarView {
   public:
    explicit CalendarView(RenderCore& core) : core_(core) {}

    // `room`: how far the day has shrunk and moved up for the reminders under it, 0..1.
    void Draw(D2D1_RECT_F rect, const Settings& settings, const SYSTEMTIME& today, float room) {
        Name(today, settings);
        IslandUI::Ui& ui = core_.IslandUiFor(settings, 1.0f);
        Month month;
        month.first = DaysBeforeMonth(today.wYear, today.wMonth, firstDay_);
        month.days = GetDaysInMonth(today.wYear, today.wMonth);
        // Even rows: the month's name, the weekdays, and 4 to 6 weeks. The weekday on the left shares the first one.
        const int weeks = (month.first + month.days + 6) / 7;
        const float top = rect.top + IslandSpacing::kEdge - IslandSpacing::kTextLead;
        month.grid = {rect.left + kMonthLeft, top, rect.right - IslandSpacing::kEdge, rect.bottom - IslandSpacing::kEdge + 2.0f};
        month.column = month.grid.W() / 7.0f;
        const bool starts = std::exchange(shownFirstDay_, firstDay_) != firstDay_;   // on another day of the week
        const float row = month.grid.H() / static_cast<float>(weeks + 2);
        const bool moves = days_.Step(Days(month, row, today.wDay), starts);
        if (!moves) row_ = row;
        month.row = row_.To(row, Springs::kSlide, 0.05f);
        DrawDay(ui, {rect.left + IslandSpacing::kEdge, top, rect.left + 132.0f, top + month.row}, today.wDay, room);
        DrawMonth(ui, month, today.wDay);
    }

   private:
    struct Month {
        int first = 0, days = 0;   // the column the 1st is in
        Box grid;
        float column = 0.0f, row = 0.0f;
        Box Cell(int x, int y) const {
            const float left = grid.left + static_cast<float>(x) * column, top = grid.top + static_cast<float>(y) * row;
            return {left, top, left + column, top + row};
        }
    };

    // Asks Windows for the names once a day.
    void Name(const SYSTEMTIME& today, const Settings& settings) {
        if (today.wYear == day_.wYear && today.wMonth == day_.wMonth && today.wDay == day_.wDay && settings.firstDayOfWeek == firstDaySetting_) return;
        const auto name = [&](const wchar_t* format) {
            wchar_t text[64] = {};
            GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &today, format, text, ARRAYSIZE(text), nullptr);
            return Capitals(text);
        };
        month_ = name(L"MMMM");
        weekday_ = name(L"dddd");
        for (int weekday = 0; weekday < 7; ++weekday) initials_[weekday] = WeekdayInitial(weekday);
        firstDay_ = FirstWeekday(settings);
        firstDaySetting_ = settings.firstDayOfWeek;
        day_ = today;
    }
    void DrawDay(IslandUI::Ui& ui, const Box& row, int day, float room) {
        IslandUI::Text(ui, weekday_, 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, row, SystemColor::kRed);
        const float top = row.top + 12.0f + (row.H() - 16.0f) * 0.5f, size = 1.0f - 0.55f * room;
        // Scaled about the figure's own top left corner, just under the weekday.
        const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(size, size, {row.left, top + 32.0f}) * D2D1::Matrix3x2F::Translation(0.0f, -19.0f * room));
        IslandUI::Text(ui, std::to_wstring(day), 80, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{row.left - 3.0f, top + 2.0f, row.right, top + 108.0f}, IslandUI::White(1.0f));
    }
    // The weekdays' letters, from Sunday = 0, and the days by their number. A column that changes ends fades there.
    static constexpr int kDay = 10;
    std::vector<GlidingText> Days(Month month, float row, int today) const {
        month.row = row;
        std::vector<GlidingText> out;
        const auto add = [&](int key, const std::wstring& text, int column, int line, float px, bool white) {
            out.push_back({.key = key, .text = text, .at = month.Cell(column, line).Center(), .px = px, .ink = white ? IslandUI::White(1.0f) : SystemColor::kSecondaryLabel,
                           .longest = {3.0f * month.column, kIslandHeight}, .aside = month.column});
        };
        const auto weekend = [this](int column) { return IsWeekend((firstDay_ + column) % 7); };
        for (int x = 0; x < 7; ++x) add((firstDay_ + x) % 7, initials_[(firstDay_ + x) % 7], x, 1, kWeekdayPx, !weekend(x));
        for (int day = 1; day <= month.days; ++day) {
            const int at = month.first + day - 1;
            add(kDay + day, std::to_wstring(day), at % 7, 2 + at / 7, kMonthDayPx, day == today || !weekend(at % 7));
        }
        return out;
    }
    void DrawMonth(IslandUI::Ui& ui, const Month& month, int today) {
        const Box& grid = month.grid;
        IslandUI::Text(ui, month_, 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{grid.left + 6.0f, grid.top, grid.right, grid.top + month.row}, SystemColor::kRed);
        days_.Draw(core_.target_.Get(), [&](const GlidingText& day, D2D1_POINT_2F at, float px, float alpha) {
			const TextCache::Row textRow(this, day.key);
            if (day.key == kDay + today) core_.FillCircle(at, std::min(month.column, month.row) * 0.5f - 0.5f, SystemColor::A(SystemColor::kRed, alpha));
            IslandUI::Text(ui, day.text, px, day.weight, Around(at, month.column * 0.5f, month.row * 0.5f), SystemColor::A(day.ink, alpha), DWRITE_TEXT_ALIGNMENT_CENTER);
        });
    }

    RenderCore& core_;
    SYSTEMTIME day_{};                       // the day the names are for
    std::wstring month_, weekday_;
    std::array<std::wstring, 7> initials_;   // from Sunday
    int firstDay_ = 0;                       // 0 is Sunday
    int firstDaySetting_ = -2;
    int shownFirstDay_ = 0;
    GlidingTexts days_;
    Animated row_;                           // how high one is
};

}
