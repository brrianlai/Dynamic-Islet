// For the tests of daylight saving: the PC is in the Pacific zone, where clocks went from 2 to 3 on 8 March 2026 and go back
// from 2 to 1 on 1 November, and the time is what the test says.
inline int64_t g_utcTicks = 0;   // since 1601, as in FILETIME
inline void WINAPI SetUtcFileTime(FILETIME* t) { *t = {static_cast<DWORD>(g_utcTicks), static_cast<DWORD>(g_utcTicks >> 32)}; }
inline const DYNAMIC_TIME_ZONE_INFORMATION* PacificZone() {
    static const DYNAMIC_TIME_ZONE_INFORMATION zone = [] {
        DYNAMIC_TIME_ZONE_INFORMATION rules{};
        for (DWORD i = 0; EnumDynamicTimeZoneInformation(i, &rules) == ERROR_SUCCESS; ++i) {
            if (!wcscmp(rules.TimeZoneKeyName, L"Pacific Standard Time")) return rules;
        }
        std::abort();   // every Windows has it
    }();
    return &zone;
}
inline BOOL WINAPI PacificToUtc(const TIME_ZONE_INFORMATION*, const SYSTEMTIME* local, SYSTEMTIME* utc) { return TzSpecificLocalTimeToSystemTimeEx(PacificZone(), local, utc); }
inline BOOL WINAPI UtcToPacific(const TIME_ZONE_INFORMATION*, const SYSTEMTIME* utc, SYSTEMTIME* local) { return SystemTimeToTzSpecificLocalTimeEx(PacificZone(), utc, local); }
#define GetSystemTimeAsFileTime SetUtcFileTime
#define TzSpecificLocalTimeToSystemTime PacificToUtc
#define SystemTimeToTzSpecificLocalTime UtcToPacific
