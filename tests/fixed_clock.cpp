// For the tests that look at what is drawn: it is always half past ten in the morning on Tuesday 10 March 2026, unless one changes the hour.
inline WORD g_fixedHour = 10;
inline void WINAPI FixedLocalTime(SYSTEMTIME* t) { *t = {2026, 3, 2, 10, g_fixedHour, 30, 0, 0}; }
inline void WINAPI FixedUtc(SYSTEMTIME* t) {
    SYSTEMTIME local;
    FixedLocalTime(&local);
    TzSpecificLocalTimeToSystemTime(nullptr, &local, t);
}
inline void WINAPI FixedFileTime(FILETIME* t) {
    SYSTEMTIME utc;
    FixedUtc(&utc);
    SystemTimeToFileTime(&utc, t);
}
#define GetLocalTime FixedLocalTime
#define GetSystemTime FixedUtc
#define GetSystemTimeAsFileTime FixedFileTime

