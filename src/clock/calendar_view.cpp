// The calendar tab: the day on the left, its month on the right.
namespace Clock {

class CalendarView {
   public:
    explicit CalendarView(RenderCore& core) : core_(core) {}

    // `room`: how far the day has shrunk and moved up for the reminders under it, 0..1.
    void Draw(D2D1_RECT_F rect, const Settings& settings, const SYSTEMTIME& today, float room) {
        Name(today, settings);
        IslandUI::Ui& ui = core_.IslandUiFor(settings, 1.0f);
        Month month;
        month.first = (GetDayOfWeek(today.wYear, today.wMonth, 1) - firstDay_ + 7) % 7;
        month.days = GetDaysInMonth(today.wYear, today.wMonth);
        // Even rows: the name of the month, the weekdays, and 4 to 6 weeks. The weekday on the left shares the first one.
        const int weeks = (month.first + month.days + 6) / 7;
        const float top = rect.top + IslandSpacing::kEdge - IslandSpacing::kTextLead;
        month.grid = {rect.left + 146.0f, top, rect.right - IslandSpacing::kEdge, rect.bottom - IslandSpacing::kEdge + 2.0f};
        month.column = month.grid.W() / 7.0f;
        month.row = month.grid.H() / static_cast<float>(weeks + 2);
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
            wchar_t text[64] = {}, capitals[64] = {};
            GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &today, format, text, ARRAYSIZE(text), nullptr);
            // By the rules of the language: a Turkish i keeps its dot.
            const int length = LCMapStringEx(LOCALE_NAME_USER_DEFAULT, LCMAP_UPPERCASE | LCMAP_LINGUISTIC_CASING, text, -1, capitals, ARRAYSIZE(capitals), nullptr, nullptr, 0);
            return std::wstring(length > 0 ? capitals : text);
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
        // About the top left corner of the figure itself, which goes up to just under the weekday.
        const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(size, size, {row.left, top + 32.0f}) * D2D1::Matrix3x2F::Translation(0.0f, -19.0f * room));
        IslandUI::Text(ui, std::to_wstring(day), 80, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{row.left - 3.0f, top + 2.0f, row.right, top + 108.0f}, IslandUI::White(1.0f));
    }
    void DrawMonth(IslandUI::Ui& ui, const Month& month, int today) {
        const Box& grid = month.grid;
        IslandUI::Text(ui, month_, 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{grid.left + 6.0f, grid.top, grid.right, grid.top + month.row}, SystemColor::kRed);
        const auto ink = [this](int column) { return IsWeekend((firstDay_ + column) % 7) ? SystemColor::kSecondaryLabel : IslandUI::White(1.0f); };
        for (int x = 0; x < 7; ++x) {
            IslandUI::Text(ui, initials_[(firstDay_ + x) % 7], 10.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, month.Cell(x, 1), ink(x), DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        for (int day = 1; day <= month.days; ++day) {
            const int at = month.first + day - 1, x = at % 7;
            const Box cell = month.Cell(x, 2 + at / 7);
            if (day == today) core_.FillCircle(cell.Centre(), std::min(month.column, month.row) * 0.5f - 0.5f, SystemColor::kRed);
            IslandUI::Text(ui, std::to_wstring(day), 11.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, cell, day == today ? IslandUI::White(1.0f) : ink(x), DWRITE_TEXT_ALIGNMENT_CENTER);
        }
    }

    RenderCore& core_;
    SYSTEMTIME day_{};                       // what the names are for
    std::wstring month_, weekday_;
    std::array<std::wstring, 7> initials_;   // from Sunday
    int firstDay_ = 0;                       // 0 is Sunday
    int firstDaySetting_ = -2;
};

}  // namespace Clock
