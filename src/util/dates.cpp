// Dates
//
// Local time and Unix seconds, and counting days in between.
constexpr int64_t kTicksPerMs = 10'000, kTicksPerSecond = 1000 * kTicksPerMs, kTicksPerMinute = 60 * kTicksPerSecond;
constexpr int64_t kUnixEpochTicks = 116'444'736'000'000'000;
constexpr int kHourSec = 3600, kDaySec = 24 * kHourSec, kDayMin = 24 * 60;

int64_t TicksOf(const FILETIME& time) { return static_cast<int64_t>(time.dwHighDateTime) << 32 | time.dwLowDateTime; }
int64_t TicksOf(const SYSTEMTIME& time) {
    FILETIME ft{};
    SystemTimeToFileTime(&time, &ft);
    return TicksOf(ft);
}
FILETIME FileTimeOf(int64_t ticks) { return {static_cast<DWORD>(ticks), static_cast<DWORD>(ticks >> 32)}; }
double SecondsOf(int64_t ticks) { return static_cast<double>(ticks) / kTicksPerSecond; }

int64_t UnixNowTicks() {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    return TicksOf(ft) - kUnixEpochTicks;
}
int64_t UnixNowSeconds() { return UnixNowTicks() / kTicksPerSecond; }
int64_t UnixFromLocal(const SYSTEMTIME& local) {
    SYSTEMTIME utc;
    FILETIME ft;
    if (!TzSpecificLocalTimeToSystemTime(nullptr, &local, &utc) || !SystemTimeToFileTime(&utc, &ft)) return 0;
    return (TicksOf(ft) - kUnixEpochTicks) / kTicksPerSecond;
}
SYSTEMTIME LocalFromUnix(int64_t unix) {
    const FILETIME ft = FileTimeOf(unix * kTicksPerSecond + kUnixEpochTicks);
    SYSTEMTIME utc{}, local{};
    FileTimeToSystemTime(&ft, &utc);
    SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local);
    return local;
}
// `date` moved by whole days. Counted from noon, so a daylight saving change can't land it on the wrong day.
SYSTEMTIME AddDays(SYSTEMTIME date, int days) {
    date.wHour = 12;
    date.wMinute = date.wSecond = date.wMilliseconds = 0;
    return LocalFromUnix(UnixFromLocal(date) + static_cast<int64_t>(days) * kDaySec);
}
bool SameDay(const SYSTEMTIME& a, const SYSTEMTIME& b) {
    return a.wYear == b.wYear && a.wMonth == b.wMonth && a.wDay == b.wDay;
}
bool EarlierDay(const SYSTEMTIME& a, const SYSTEMTIME& b) {
    return std::tie(a.wYear, a.wMonth, a.wDay) < std::tie(b.wYear, b.wMonth, b.wDay);
}
// Weekends are gray in the calendars. 0 = Sunday.
bool IsWeekend(int weekday) { return weekday == 0 || weekday == 6; }

int GetDaysInMonth(int year, int month) {
    if (month == 2) {
        bool leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
        return leap ? 29 : 28;
    }
    if (month == 4 || month == 6 || month == 9 || month == 11) return 30;
    return 31;
}

int GetDayOfWeek(int year, int month, int day) {
    if (month < 3) { month += 12; year -= 1; }
    int k = year % 100;
    int j = year / 100;
    int h = (day + 13 * (month + 1) / 5 + k + k / 4 + j / 4 + 5 * j) % 7;
    return (h + 6) % 7;
}
