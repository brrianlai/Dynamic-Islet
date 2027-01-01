// Tests for src/util/dates.cpp and src/platform/power.cpp (see build/build.py --test).

void MonthsHaveTheirDays() {
    for (int month = 1; month <= 12; ++month) {
        const bool thirty = month == 4 || month == 6 || month == 9 || month == 11;
        if (month != 2) CHECK(GetDaysInMonth(2026, month) == (thirty ? 30 : 31));
    }
    CHECK(GetDaysInMonth(2026, 2) == 28);
    CHECK(GetDaysInMonth(2028, 2) == 29);
    CHECK(GetDaysInMonth(2000, 2) == 29);   // a century has one only every 400 years
    CHECK(GetDaysInMonth(2100, 2) == 28);
}
void DaysHaveTheirWeekday() {
    CHECK(GetDayOfWeek(2024, 2, 29) == 4);
    CHECK(GetDayOfWeek(2024, 3, 1) == 5);
    // As Windows says, for every day of a leap year.
    for (SYSTEMTIME day{.wYear = 2024, .wMonth = 1, .wDayOfWeek = 1, .wDay = 1}; day.wYear < 2025; day = AddDays(day, 1)) {
        CHECK(GetDayOfWeek(day.wYear, day.wMonth, day.wDay) == day.wDayOfWeek);
    }
}
void TheFirstWeekLeavesRoom() {
    CHECK(DaysBeforeMonth(2026, 2, 0) == 0);   // February 1, 2026 is a Sunday
    CHECK(DaysBeforeMonth(2026, 2, 1) == 6);
    CHECK(DaysBeforeMonth(2026, 8, 0) == 6);   // August 1 is a Saturday
    CHECK(DaysBeforeMonth(2026, 8, 6) == 0);
}
void ABatteryIsRead() {
    const auto read = [](BYTE flag, BYTE percent) { return ChargeOf({.BatteryFlag = flag, .BatteryLifePercent = percent}); };
    CHECK(read(0, 64) && read(0, 64)->percent == 64 && !read(0, 64)->charging);
    CHECK(read(8 | 1, 100) && read(8 | 1, 100)->charging);
    CHECK(read(0, 0) && read(0, 0)->percent == 0);
    CHECK(!read(128, 255));   // none
    CHECK(!read(255, 255));   // unknown
    CHECK(!read(255, 50));
    CHECK(!read(0, 255));
}

int main() {
    MonthsHaveTheirDays();
    DaysHaveTheirWeekday();
    TheFirstWeekLeavesRoom();
    ABatteryIsRead();
    std::printf(g_failures ? "%d check(s) failed\n" : "all reading tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
