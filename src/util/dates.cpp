// Dates
//
// Local time and Unix seconds, and counting days in between.
int64_t UnixNowSeconds() {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    const int64_t t = (static_cast<int64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
    return (t - 116444736000000000LL) / 10000000LL;
}
int64_t UnixFromLocal(const SYSTEMTIME& local) {
    SYSTEMTIME utc;
    FILETIME ft;
    if (!TzSpecificLocalTimeToSystemTime(nullptr, &local, &utc) || !SystemTimeToFileTime(&utc, &ft)) return 0;
    const int64_t t = (static_cast<int64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
    return (t - 116444736000000000LL) / 10000000LL;
}
SYSTEMTIME LocalFromUnix(int64_t unix) {
    const int64_t t = unix * 10000000LL + 116444736000000000LL;
    FILETIME ft{static_cast<DWORD>(t), static_cast<DWORD>(t >> 32)};
    SYSTEMTIME utc{}, local{};
    FileTimeToSystemTime(&ft, &utc);
    SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local);
    return local;
}
// `date` moved by whole days. Counted from noon, so a daylight saving change can't land it on the wrong day.
SYSTEMTIME AddDays(SYSTEMTIME date, int days) {
    date.wHour = 12;
    date.wMinute = date.wSecond = date.wMilliseconds = 0;
    return LocalFromUnix(UnixFromLocal(date) + days * 86400LL);
}
bool SameDay(const SYSTEMTIME& a, const SYSTEMTIME& b) {
    return a.wYear == b.wYear && a.wMonth == b.wMonth && a.wDay == b.wDay;
}
bool EarlierDay(const SYSTEMTIME& a, const SYSTEMTIME& b) {
    return std::tie(a.wYear, a.wMonth, a.wDay) < std::tie(b.wYear, b.wMonth, b.wDay);
}
// Weekends are grey in the calendars. 0 = Sunday.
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
