// The other time zones: what was typed and what time it is there.

// "Tokyo Standard Time", daylight saving included. False if Windows doesn't know the zone.
bool TimeInZone(const std::wstring& zoneId, SYSTEMTIME* out) {
    // The clock tab asks in every frame, and Windows reads its list from the registry. So every zone is looked up once,
    // and how far off it is once a minute.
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
    SYSTEMTIME utc;
    GetSystemTime(&utc);
    const int64_t now = TicksOf(utc), minute = now / kTicksPerMinute;
    if (minute != zone.minute) {
        SYSTEMTIME there;
        if (!SystemTimeToTzSpecificLocalTimeEx(&zone.rules, &utc, &there)) return false;
        zone.minute = minute;
        zone.ahead = TicksOf(there) - now;
    }
    const FILETIME f = FileTimeOf(now + zone.ahead);
    return FileTimeToSystemTime(&f, out) != FALSE;
}

struct CityZone {
    const wchar_t* city;
    const wchar_t* zone;
};
constexpr CityZone kCityZones[] = {
    {L"Honolulu", L"Hawaiian Standard Time"}, {L"Anchorage", L"Alaskan Standard Time"},
    {L"Los Angeles", L"Pacific Standard Time"}, {L"San Francisco", L"Pacific Standard Time"},
    {L"Seattle", L"Pacific Standard Time"}, {L"Vancouver", L"Pacific Standard Time"},
    {L"Phoenix", L"US Mountain Standard Time"}, {L"Denver", L"Mountain Standard Time"},
    {L"Calgary", L"Mountain Standard Time"}, {L"Chicago", L"Central Standard Time"},
    {L"Dallas", L"Central Standard Time"}, {L"Houston", L"Central Standard Time"},
    {L"Mexico City", L"Central Standard Time (Mexico)"}, {L"New York", L"Eastern Standard Time"},
    {L"Toronto", L"Eastern Standard Time"}, {L"Montreal", L"Eastern Standard Time"},
    {L"Boston", L"Eastern Standard Time"}, {L"Miami", L"Eastern Standard Time"},
    {L"Washington", L"Eastern Standard Time"}, {L"Atlanta", L"Eastern Standard Time"},
    {L"Halifax", L"Atlantic Standard Time"}, {L"St. John's", L"Newfoundland Standard Time"},
    {L"Bogot\u00E1", L"SA Pacific Standard Time"}, {L"Lima", L"SA Pacific Standard Time"},
    {L"Santiago", L"Pacific SA Standard Time"}, {L"Buenos Aires", L"Argentina Standard Time"},
    {L"S\u00E3o Paulo", L"E. South America Standard Time"}, {L"Rio de Janeiro", L"E. South America Standard Time"},
    {L"Reykjavik", L"Greenwich Standard Time"}, {L"UTC", L"UTC"},
    {L"London", L"GMT Standard Time"}, {L"Dublin", L"GMT Standard Time"},
    {L"Lisbon", L"GMT Standard Time"}, {L"Paris", L"Romance Standard Time"},
    {L"Madrid", L"Romance Standard Time"}, {L"Brussels", L"Romance Standard Time"},
    {L"Berlin", L"W. Europe Standard Time"}, {L"Amsterdam", L"W. Europe Standard Time"},
    {L"Rome", L"W. Europe Standard Time"}, {L"Vienna", L"W. Europe Standard Time"},
    {L"Stockholm", L"W. Europe Standard Time"}, {L"Zurich", L"W. Europe Standard Time"},
    {L"Oslo", L"W. Europe Standard Time"}, {L"Copenhagen", L"Romance Standard Time"},
    {L"Warsaw", L"Central European Standard Time"}, {L"Prague", L"Central Europe Standard Time"},
    {L"Athens", L"GTB Standard Time"}, {L"Helsinki", L"FLE Standard Time"},
    {L"Kyiv", L"FLE Standard Time"}, {L"Istanbul", L"Turkey Standard Time"},
    {L"Cairo", L"Egypt Standard Time"}, {L"Johannesburg", L"South Africa Standard Time"},
    {L"Lagos", L"W. Central Africa Standard Time"}, {L"Nairobi", L"E. Africa Standard Time"},
    {L"Jerusalem", L"Israel Standard Time"}, {L"Moscow", L"Russian Standard Time"},
    {L"Dubai", L"Arabian Standard Time"}, {L"Tehran", L"Iran Standard Time"},
    {L"Karachi", L"Pakistan Standard Time"}, {L"Mumbai", L"India Standard Time"},
    {L"Delhi", L"India Standard Time"}, {L"New Delhi", L"India Standard Time"},
    {L"Kolkata", L"India Standard Time"}, {L"Bangalore", L"India Standard Time"},
    {L"Dhaka", L"Bangladesh Standard Time"}, {L"Bangkok", L"SE Asia Standard Time"},
    {L"Jakarta", L"SE Asia Standard Time"}, {L"Ho Chi Minh City", L"SE Asia Standard Time"},
    {L"Singapore", L"Singapore Standard Time"}, {L"Kuala Lumpur", L"Singapore Standard Time"},
    {L"Manila", L"Singapore Standard Time"}, {L"Hong Kong", L"China Standard Time"},
    {L"Shanghai", L"China Standard Time"}, {L"Beijing", L"China Standard Time"},
    {L"Taipei", L"Taipei Standard Time"}, {L"Seoul", L"Korea Standard Time"},
    {L"Tokyo", L"Tokyo Standard Time"}, {L"Perth", L"W. Australia Standard Time"},
    {L"Adelaide", L"Cen. Australia Standard Time"}, {L"Brisbane", L"E. Australia Standard Time"},
    {L"Sydney", L"AUS Eastern Standard Time"}, {L"Melbourne", L"AUS Eastern Standard Time"},
    {L"Auckland", L"New Zealand Standard Time"},
};

// Ignores accents: "Bogota" is Bogotá.
bool SameName(const std::wstring& a, const wchar_t* b) {
    return CompareStringEx(LOCALE_NAME_INVARIANT, NORM_IGNORECASE | NORM_IGNORENONSPACE, a.c_str(), -1, b, -1, nullptr, nullptr, 0) == CSTR_EQUAL;
}

// The first zone with `words` in its name, or in what Windows shows: "(UTC+09:00) Osaka, Sapporo, Tokyo".
std::wstring ZoneWith(const std::wstring& words) {
    const std::wstring lower = ToLowerCopy(words);
    wil::unique_hkey zones;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Time Zones", 0, KEY_READ, &zones) != ERROR_SUCCESS) return {};
    wchar_t zone[128] = {};
    for (DWORD i = 0, length = ARRAYSIZE(zone); RegEnumKeyExW(zones.get(), i, zone, &length, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
         ++i, length = ARRAYSIZE(zone)) {
        wchar_t shown[256] = {};
        DWORD size = sizeof(shown);
        RegGetValueW(zones.get(), zone, L"Display", RRF_RT_REG_SZ, nullptr, shown, &size);
        if (ToLowerCopy(std::wstring(zone) + L"\n" + shown).contains(lower)) return zone;
    }
    return {};
}

ZoneChoice FindZone(const std::wstring& typed) {
    const std::wstring text = TrimmedSetting(typed);
    if (text.empty() || EqualsNoCase(text, L"none") || EqualsNoCase(text, L"off")) return {};
    for (const CityZone& known : kCityZones) if (SameName(text, known.city)) return {known.zone, known.city};
    // A zone's own name is shown as its best-known city.
    for (const CityZone& known : kCityZones) if (EqualsNoCase(text, known.zone)) return {known.zone, known.city};
    if (std::wstring zone = ZoneWith(text); !zone.empty()) return {std::move(zone), text};
    Wh_Log(L"Other time zones: there is none by the name of %s.", text.c_str());
    return {};
}

// Several, with commas between them. The same time twice ("Paris, France") counts once.
constexpr size_t kMostZones = 3;   // side by side on the clock tab
std::vector<ZoneChoice> FindZones(const std::wstring& typed) {
    std::vector<ZoneChoice> zones;
    for (const auto part : std::views::split(typed, L',')) {
        ZoneChoice zone = FindZone(std::wstring(std::wstring_view(part)));
        if (!zone.id.empty() && zones.size() < kMostZones && !std::ranges::contains(zones, zone.id, &ZoneChoice::id)) zones.push_back(std::move(zone));
    }
    return zones;
}
