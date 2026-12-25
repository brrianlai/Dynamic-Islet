// Clock and date

// Now in another Windows time zone ("Tokyo Standard Time"), daylight saving included.
// False if Windows doesn't know the zone.
bool TimeInZone(const std::wstring& zoneId, SYSTEMTIME* out) {
    // The clock tab asks for each of its zones in every frame, and Windows reads its list from the registry. So every zone is
    // looked up once, and how far off it is once a minute.
    struct Zone {
        DYNAMIC_TIME_ZONE_INFORMATION rules{};
        bool known = false;
        int64_t minute = -1, ahead = 0;   // when that was worked out, and the answer in FILETIME's ticks
    };
    static std::unordered_map<std::wstring, Zone> zones;
    const auto [at, isNew] = zones.try_emplace(zoneId);
    Zone& zone = at->second;
    if (isNew) {
        for (DWORD i = 0; !zone.known && EnumDynamicTimeZoneInformation(i, &zone.rules) == ERROR_SUCCESS; ++i) zone.known = _wcsicmp(zone.rules.TimeZoneKeyName, zoneId.c_str()) == 0;
    }
    if (!zone.known) return false;
    const auto ticks = [](const SYSTEMTIME& t) {
        FILETIME f{};
        SystemTimeToFileTime(&t, &f);
        return static_cast<int64_t>(f.dwHighDateTime) << 32 | f.dwLowDateTime;
    };
    SYSTEMTIME utc;
    GetSystemTime(&utc);
    const int64_t now = ticks(utc), minute = now / 600000000LL;
    if (minute != zone.minute) {
        SYSTEMTIME there;
        if (!SystemTimeToTzSpecificLocalTimeEx(&zone.rules, &utc, &there)) return false;
        zone.minute = minute;
        zone.ahead = ticks(there) - now;
    }
    const int64_t then = now + zone.ahead;
    const FILETIME f{static_cast<DWORD>(then), static_cast<DWORD>(then >> 32)};
    return FileTimeToSystemTime(&f, out) != FALSE;
}

// Windows' own pattern for the time. There are two, which can be set apart: the short one is what the taskbar shows.
std::wstring SystemTimePattern(bool seconds) {
    wchar_t pattern[80] = {};
    return GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, seconds ? LOCALE_STIMEFORMAT : LOCALE_SSHORTTIME, pattern, ARRAYSIZE(pattern)) > 0 ? pattern : L"";
}
// Whether a pattern counts to 24: "HH:mm" does, "h:mm tt" doesn't. What is between quotes is text.
bool Shows24Hours(std::wstring_view pattern) {
    bool quoted = false;
    for (const wchar_t c : pattern) {
        if (c == L'\'') quoted = !quoted;
        else if (c == L'H' && !quoted) return true;
    }
    return false;
}
// What the island's clock shows without its seconds, and with it everything that is typed.
bool Uses12Hours(const Settings& settings) {
    return !(settings.clockFollowSystem ? Shows24Hours(SystemTimePattern(false)) : settings.use24HourClock);
}

// Formats the time honouring the 12h/24h override and the seconds toggle.
// Windows' own locale formatting is used unless the user forced a mode, so the
// default keeps regional conventions (separators, AM/PM placement) intact.
std::wstring FormatIslandTimeRaw(const SYSTEMTIME& local, bool followSystem, bool use24Hour,
                                 bool showSeconds) {
    wchar_t buffer[64] = {};

    if (followSystem) {
        std::wstring pattern = SystemTimePattern(showSeconds);
        if (!showSeconds && pattern.contains(L's')) pattern.clear();   // somebody's own short one, with seconds: without them then
        if (GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, pattern.empty() && !showSeconds ? TIME_NOSECONDS : 0, &local, pattern.empty() ? nullptr : pattern.c_str(),
                            buffer, ARRAYSIZE(buffer)) > 0) {
            return buffer;
        }
        return L"--:--";
    }

    // Explicit override: build the pattern rather than fighting locale flags.
    const wchar_t* pattern = use24Hour ? (showSeconds ? L"HH:mm:ss" : L"HH:mm")
                                       : (showSeconds ? L"h:mm:ss tt" : L"h:mm tt");
    if (GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &local, pattern, buffer,
                        ARRAYSIZE(buffer)) > 0) {
        return buffer;
    }
    return L"--:--";
}

// As above, with the AM/PM marker kept or taken out (the locale's own markers,
// wherever it puts them).
std::wstring FormatIslandTime(const SYSTEMTIME& local, bool followSystem, bool use24Hour,
                              bool showSeconds, bool amPm = true) {
    std::wstring t = FormatIslandTimeRaw(local, followSystem, use24Hour, showSeconds);
    if (amPm) return t;
    for (LCTYPE type : {LOCALE_S1159, LOCALE_S2359}) {
        wchar_t marker[32] = {};
        if (GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, type, marker, ARRAYSIZE(marker)) <= 1) continue;
        const size_t at = t.find(marker);
        if (at != std::wstring::npos) t.erase(at, wcslen(marker));
    }
    while (!t.empty() && iswspace(t.back())) t.pop_back();
    while (!t.empty() && iswspace(t.front())) t.erase(0, 1);
    return t;
}
// The time on the collapsed island, and on the clock tab.
std::wstring CollapsedTime(const SYSTEMTIME& local, const struct Settings& s);
std::wstring ExpandedTime(const SYSTEMTIME& local, const struct Settings& s);

// By the rules of the language: a Turkish i keeps its dot.
std::wstring Capitals(const std::wstring& text) {
    wchar_t capitals[64] = {};
    const int length = LCMapStringEx(LOCALE_NAME_USER_DEFAULT, LCMAP_UPPERCASE | LCMAP_LINGUISTIC_CASING, text.c_str(), -1, capitals, ARRAYSIZE(capitals), nullptr, nullptr, 0);
    return length > 0 ? capitals : text;
}

// Formats the date. A custom pattern is passed straight to Windows, which
// already supports yyyy / MM / dd / MMM / MMMM / ddd / dddd and prints anything
// else literally, so CJK patterns such as yyyy年MM月dd日 work as typed.
std::wstring FormatIslandDate(const SYSTEMTIME& local, const std::wstring& customFormat,
                              const wchar_t* fallbackPattern) {
    wchar_t buffer[128] = {};

    if (!customFormat.empty()) {
        if (GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &local, customFormat.c_str(), buffer,
                            ARRAYSIZE(buffer), nullptr) > 0) {
            return buffer;
        }
        // An invalid pattern falls through to the default rather than showing
        // nothing at all.
    }

    if (GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &local, fallbackPattern, buffer,
                        ARRAYSIZE(buffer), nullptr) > 0) {
        return buffer;
    }
    return std::wstring();
}


// The day a week starts on, 0 = Sunday: the Clock.FirstDayOfWeek setting, or Windows' own.
int FirstWeekday(const Settings& settings) {
    if (settings.firstDayOfWeek >= 0) return settings.firstDayOfWeek;
    DWORD localeFirstDay = 0;   // locales count 0 = Monday
    return GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IFIRSTDAYOFWEEK | LOCALE_RETURN_NUMBER,
                           reinterpret_cast<LPWSTR>(&localeFirstDay), sizeof(localeFirstDay) / sizeof(wchar_t)) > 0
               ? static_cast<int>((localeFirstDay + 1) % 7) : 0;
}
// The heading of a calendar column (0 = Sunday): one letter in English, Windows' own short name in other languages, where
// one letter can say too little.
std::wstring WeekdayInitial(int weekday) {
    static const wchar_t* const kLetters[] = {L"S", L"M", L"T", L"W", L"T", L"F", L"S"};
    static const bool english = PRIMARYLANGID(LANGIDFROMLCID(GetUserDefaultLCID())) == LANG_ENGLISH;
    if (english) return kLetters[weekday];
    wchar_t text[16] = {};
    const CALTYPE type = CAL_SSHORTESTDAYNAME1 + static_cast<CALTYPE>((weekday + 6) % 7);   // 1 is Monday
    return GetCalendarInfoEx(LOCALE_NAME_USER_DEFAULT, CAL_GREGORIAN, nullptr, type, text, ARRAYSIZE(text), nullptr) > 0
               ? text : kLetters[weekday];
}

SYSTEMTIME LocalTimeNow() {
    SYSTEMTIME local = {};
    GetLocalTime(&local);
    return local;
}
std::wstring CollapsedTime(const SYSTEMTIME& local, const Settings& s) {
    return FormatIslandTime(local, s.clockFollowSystem, s.use24HourClock, s.secondsCollapsed, s.amPmCollapsed);
}
std::wstring ExpandedTime(const SYSTEMTIME& local, const Settings& s) {
    return FormatIslandTime(local, s.clockFollowSystem, s.use24HourClock, s.secondsExpanded, s.amPmExpanded);
}
