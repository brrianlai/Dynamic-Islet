// Windows has two, which can be set apart: the short one is what the taskbar shows.
std::wstring SystemTimePattern(bool seconds) {
	wchar_t pattern[80] = {};
	return GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, seconds ? LOCALE_STIMEFORMAT : LOCALE_SSHORTTIME, pattern, ARRAYSIZE(pattern)) > 0 ? pattern : L"";
}
// "HH:mm" does, "h:mm tt" doesn't. What is between quotes is text.
bool Shows24Hours(std::wstring_view pattern) {
	bool quoted = false;
	for (const wchar_t c : pattern) {
		if (c == L'\'') quoted = !quoted;
		else if (c == L'H' && !quoted) return true;
	}
	return false;
}
// Another number once the settings write the time in another way.
int TimeStyle(const Settings& settings) { return settings.clockFollowSystem ? 2 : settings.use24HourClock ? 1 : 0; }
// As shown by the island's clock, and used by everything that is typed.
bool Uses12Hours(const Settings& settings) {
	return !(settings.clockFollowSystem ? Shows24Hours(SystemTimePattern(false)) : settings.use24HourClock);
}

// Uses Windows' own locale formatting unless the user forced 12h or 24h, so the default keeps regional conventions
// (separators, AM/PM placement).
std::wstring FormatIslandTimeRaw(const SYSTEMTIME& local, bool followSystem, bool use24Hour,
								 bool showSeconds) {
	wchar_t buffer[64] = {};

	if (followSystem) {
		std::wstring pattern = SystemTimePattern(showSeconds);
		if (!showSeconds && pattern.contains(L's')) pattern.clear();   // the user's own short format has seconds: without them then
		if (GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, pattern.empty() && !showSeconds ? TIME_NOSECONDS : 0, &local, pattern.empty() ? nullptr : pattern.c_str(),
							buffer, ARRAYSIZE(buffer)) > 0) {
			return buffer;
		}
		return L"--:--";
	}

	// Forced 12h or 24h: build the pattern rather than fighting locale flags.
	const wchar_t* pattern = use24Hour ? (showSeconds ? L"HH:mm:ss" : L"HH:mm")
									   : (showSeconds ? L"h:mm:ss tt" : L"h:mm tt");
	if (GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &local, pattern, buffer,
						ARRAYSIZE(buffer)) > 0) {
		return buffer;
	}
	return L"--:--";
}

// "45m", "3h", "2h 55m".
std::wstring FormatSpan(int minutes) {
	if (minutes < 60) return std::format(L"{}m", minutes);
	return minutes % 60 == 0 ? std::format(L"{}h", minutes / 60) : std::format(L"{}h {}m", minutes / 60, minutes % 60);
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
	return std::wstring(Trimmed(t));
}

// By the rules of the language: a Turkish i keeps its dot.
std::wstring Capitals(const std::wstring& text) {
	wchar_t capitals[64] = {};
	const int length = LCMapStringEx(LOCALE_NAME_USER_DEFAULT, LCMAP_UPPERCASE | LCMAP_LINGUISTIC_CASING, text.c_str(), -1, capitals, ARRAYSIZE(capitals), nullptr, nullptr, 0);
	return length > 0 ? capitals : text;
}

// A custom pattern goes to Windows as it was typed.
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

// 0 = Sunday: the Clock.FirstDayOfWeek setting, or Windows' own.
int FirstWeekday(const Settings& settings) {
	if (settings.firstDayOfWeek >= 0) return settings.firstDayOfWeek;
	DWORD localeFirstDay = 0;   // locales count 0 = Monday
	return GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IFIRSTDAYOFWEEK | LOCALE_RETURN_NUMBER,
						   reinterpret_cast<LPWSTR>(&localeFirstDay), sizeof(localeFirstDay) / sizeof(wchar_t)) > 0
			   ? static_cast<int>((localeFirstDay + 1) % 7) : 0;
}
// 0 = Sunday. "Sat", in Windows' own language.
std::wstring WeekdayShort(int weekday) {
	wchar_t text[32] = {};
	const CALTYPE type = CAL_SABBREVDAYNAME1 + static_cast<CALTYPE>((weekday + 6) % 7);   // 1 is Monday
	return GetCalendarInfoEx(LOCALE_NAME_USER_DEFAULT, CAL_GREGORIAN, nullptr, type, text, ARRAYSIZE(text), nullptr) > 0 ? text : L"";
}
// 0 = Sunday. One letter in English, Windows' own short name in other languages, where one letter can say too little.
std::wstring WeekdayInitial(int weekday) {
	static const wchar_t* const kLetters[] = {L"S", L"M", L"T", L"W", L"T", L"F", L"S"};
	static const bool english = PRIMARYLANGID(LANGIDFROMLCID(GetUserDefaultLCID())) == LANG_ENGLISH;
	if (english) return kLetters[weekday];
	wchar_t text[16] = {};
	const CALTYPE type = CAL_SSHORTESTDAYNAME1 + static_cast<CALTYPE>((weekday + 6) % 7);   // 1 is Monday
	return GetCalendarInfoEx(LOCALE_NAME_USER_DEFAULT, CAL_GREGORIAN, nullptr, type, text, ARRAYSIZE(text), nullptr) > 0
			   ? text : kLetters[weekday];
}

// @testing
std::function<SYSTEMTIME()> g_pretendTime;   // window thread
// @end testing
SYSTEMTIME LocalTimeNow() {
	// @testing
	if (g_pretendTime) return g_pretendTime();
	// @end testing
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
