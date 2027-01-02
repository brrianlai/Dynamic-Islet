// Tests for reminders around a change to or from daylight saving time, in the Pacific zone (tests/pacific_zone.cpp).
using namespace Tools;

constexpr SYSTEMTIME kSpring{.wYear = 2026, .wMonth = 3, .wDay = 8}, kAutumn{.wYear = 2026, .wMonth = 11, .wDay = 1};
constexpr int64_t kSpringChange = 1772964000, kAutumnChange = 1793523600;   // both at 10:00 and 9:00 UTC, when the clocks jump

void ItIsNow(int64_t unix) { g_utcTicks = unix * kTicksPerSecond + kUnixEpochTicks; }
bool Is(const SYSTEMTIME& t, int month, int day, int hour, int minute) {
    return t.wMonth == month && t.wDay == day && t.wHour == hour && t.wMinute == minute;
}

void ATimeThatIsSkippedComesAnHourLater() {
    CHECK(UnixAt(kSpring, 60 + 59) == kSpringChange - 60 && UnixAt(kSpring, 3 * 60) == kSpringChange);
    CHECK(Is(LocalFromUnix(UnixAt(kSpring, 2 * 60 + 30)), 3, 8, 3, 30));
}
void ATimeThatComesTwiceIsTheFirst() {
    CHECK(UnixAt(kAutumn, 60 + 30) == kAutumnChange - 1800);
    CHECK(Is(LocalFromUnix(kAutumnChange + 1800), 11, 1, 1, 30));
    CHECK(UnixAt(kAutumn, 2 * 60) == kAutumnChange + 3600);
}
// The day is an hour shorter or longer, and the reminder still comes at the hour that was picked.
void TheNextDayIsTheNextDay() {
    for (const auto& [change, hours] : {std::pair{kSpring, 23}, {kAutumn, 25}}) {
        const SYSTEMTIME before = AddDays(change, -1), after = AddDays(change, 1);
        CHECK(SameDay(AddDays(before, 1), change) && SameDay(AddDays(before, 2), after));
        CHECK(UnixAt(change, 9 * 60) - UnixAt(before, 9 * 60) == hours * kHourSec);
        CHECK(UnixAt(after, 9 * 60) - UnixAt(change, 9 * 60) == kDaySec);
        for (const int minute : {0, 30, 23 * 60 + 59}) {   // late and early in the day too
            ItIsNow(UnixAt(change, minute));
            CHECK(SameDay(Today(), change) && SameDay(AddDays(Today(), 1), after) && SameDay(AddDays(Today(), -1), before));
        }
    }
}
void ATimeThatIsOverIsForTheNextDay() {
    ItIsNow(kSpringChange - 600);   // 1:50, and 2:30 comes at 3:30
    CHECK(SameDay(NextDayAt(2 * 60 + 30), kSpring));
    ItIsNow(kSpringChange + 2400);   // 3:40
    CHECK(SameDay(NextDayAt(2 * 60 + 30), AddDays(kSpring, 1)));
}
// The wait is in real time, whatever the clocks do meanwhile.
void TheWaitCountsRealMinutes() {
    ItIsNow(kSpringChange - 600);
    CHECK(DescribeWait(UnixAt(kSpring, 3 * 60 + 10)) == L"In 20 min");
    ItIsNow(kAutumnChange - 600);
    CHECK(DescribeWait(UnixAt(kAutumn, 2 * 60)).empty());   // 70 minutes, not 10
}
// On the day of the change, one for another day still says the time that was picked.
void TheEditorShowsTheTimeOfItsOwnDay() {
    Settings settings;
    settings.clockFollowSystem = false;
    settings.use24HourClock = true;
    ItIsNow(kSpringChange - 3600);
    g_editor = {};
    g_editor.SetWhen(AddDays(kSpring, 1), 2 * 60 + 30);
    CHECK(DescribePickedTime(settings) == L"02:30");
    g_editor.SetWhen(kSpring, 2 * 60 + 30);
    CHECK(DescribePickedTime(settings) == L"03:30");
    g_editor = {};
}

int main() {
    ATimeThatIsSkippedComesAnHourLater();
    ATimeThatComesTwiceIsTheFirst();
    TheNextDayIsTheNextDay();
    ATimeThatIsOverIsForTheNextDay();
    TheWaitCountsRealMinutes();
    TheEditorShowsTheTimeOfItsOwnDay();
    std::printf(g_failures ? "%d check(s) failed\n" : "all daylight saving tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
