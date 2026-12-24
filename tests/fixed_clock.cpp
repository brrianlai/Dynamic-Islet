// For the screenshot tests: it is always half past ten in the morning on Tuesday 10 March 2026.
inline void WINAPI FixedLocalTime(SYSTEMTIME* t) { *t = {2026, 3, 2, 10, 10, 30, 0, 0}; }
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

