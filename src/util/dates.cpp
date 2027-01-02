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
// Counted from noon, so a daylight saving change can't land it on the wrong day.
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
// 0 = Sunday, here and below.
bool IsWeekend(int weekday) { return weekday == 0 || weekday == 6; }

int GetDaysInMonth(int year, int month) {
	const std::chrono::year_month_day last = std::chrono::year(year) / month / std::chrono::last;
	return static_cast<int>(static_cast<unsigned>(last.day()));
}
int GetDayOfWeek(int year, int month, int day) {
	return static_cast<int>(std::chrono::weekday(std::chrono::sys_days(std::chrono::year(year) / month / day)).c_encoding());
}
// Any month, counted on from year to year.
struct MonthOfYear {
	int count = 0;
	static MonthOfYear Of(const SYSTEMTIME& day) { return {day.wYear * 12 + day.wMonth - 1}; }
	int Year() const { return count / 12; }
	int Month() const { return count % 12 + 1; }
	int Days() const { return GetDaysInMonth(Year(), Month()); }
	SYSTEMTIME Day(int day) const {
		return {.wYear = static_cast<WORD>(Year()), .wMonth = static_cast<WORD>(Month()), .wDayOfWeek = static_cast<WORD>(GetDayOfWeek(Year(), Month(), day)), .wDay = static_cast<WORD>(day)};
	}
};
// How many places its first week leaves empty, when weeks begin on that day.
int DaysBeforeMonth(int year, int month, int firstWeekday) { return (GetDayOfWeek(year, month, 1) - firstWeekday + 7) % 7; }
