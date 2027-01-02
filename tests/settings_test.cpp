// Tests for reading the settings (made from mod/settings.yaml by build/settings.py; see build/build.py --test).

struct Typed {
    std::unordered_map<std::wstring, std::wstring> values;
    std::wstring Text(PCWSTR name) const {
        const auto it = values.find(name);
        return it == values.end() ? std::wstring() : it->second;
    }
    int Number(PCWSTR name) const { return _wtoi(Text(name).c_str()); }
};
SettingValues Read(std::unordered_map<std::wstring, std::wstring> values) {
    SettingValues s;
    ReadSettingValues(Typed{std::move(values)}, s);
    return s;
}

void OptionsBecomeValues() {
    const SettingValues s = Read({{L"Island.Position", L"bottom-right"}, {L"Island.Monitor", L"follow"}, {L"Island.Size", L"1.25"}, {L"Island.AnimationSpeed", L"0.7"},
                                  {L"Tabs.Remember", L"always"}, {L"Behavior.Hotkey", L"win_alt"}, {L"Behavior.Expand", L"click"},
                                  {L"Clock.Format", L"24h"}, {L"Clock.ShowSeconds", L"both"}, {L"Clock.AmPm", L"off"},
                                  {L"Clock.FirstDayOfWeek", L"sunday"}, {L"Media.TimeDisplay", L"total"}, {L"Weather.Units", L"imperial"},
                                  {L"Media.AutoExpand", L"1"}, {L"Timers.SoundVolume", L"300"}});
    CHECK(s.position == Position::BottomRight && s.targetMonitor == -1 && s.baseSizeScale == 1.25f && s.motionSpeed == 0.7f);
    CHECK(s.rememberTabMin == -1 && s.hideShowModifiers == (MOD_WIN | MOD_ALT) && !s.expandOnHover);
    CHECK(!s.clockFollowSystem && s.use24HourClock && s.secondsCollapsed && s.secondsExpanded && !s.amPmCollapsed && !s.amPmExpanded);
    CHECK(s.firstDayOfWeek == 0 && s.showTotalTime && s.weatherFahrenheit && s.mediaAutoExpand);
    CHECK(s.toolVolume == 100);
}
// A list with nothing chosen, or with something that is no longer an option, falls back to the default.
void NothingChosenIsTheDefault() {
    const SettingValues plain;
	CHECK(Read({{L"Island.Size", L"1.25junk"}}).baseSizeScale == plain.baseSizeScale);
	CHECK(Read({{L"Island.Monitor", L"2.5"}}).targetMonitor == plain.targetMonitor);
	for (const wchar_t* typed : {L"", L"gone"}) {
        SettingValues s = Read({{L"Island.Position", typed}, {L"Island.Monitor", typed}, {L"Island.Size", typed}, {L"Island.FrameRate", typed}, {L"Island.AnimationSpeed", typed},
                                {L"Tabs.Remember", typed}, {L"Behavior.Hotkey", typed}, {L"Clock.FirstDayOfWeek", typed},
                                {L"Media.IdleClock", typed}, {L"Lyrics.CacheMB", typed}, {L"Timers.SnoozeMin", typed}});
        CHECK(s.position == plain.position && s.targetMonitor == plain.targetMonitor && s.baseSizeScale == plain.baseSizeScale);
        CHECK(s.frameRateCap == plain.frameRateCap && s.rememberTabMin == plain.rememberTabMin);
        CHECK(s.hideShowModifiers == plain.hideShowModifiers && s.firstDayOfWeek == plain.firstDayOfWeek);
        CHECK(s.mediaIdleClockMin == plain.mediaIdleClockMin && s.lyricsCacheMaxMB == plain.lyricsCacheMaxMB);
        CHECK(s.snoozeMin == plain.snoozeMin && s.motionSpeed == 1.0f);
    }
    CHECK(Read({}).idleDimSec == 0 && Read({{L"Behavior.HideWhenIdle", L"gone"}}).idleHideSec == 0);
    CHECK(Read({}).idleOpacity == 0.5f && Read({{L"Behavior.DimOpacity", L"0.35"}}).idleOpacity == 0.35f && Read({{L"Behavior.DimOpacity", L"0"}}).idleOpacity == 0.2f);
    CHECK(Read({{L"Behavior.DimWhenIdle", L"15"}}).idleDimSec == 15 && Read({{L"Behavior.HideWhenIdle", L"1800"}}).idleHideSec == 1800);
    CHECK(Read({{L"Alerts.QuickTime", L"2.5"}}).quickAlertSec == 2.5f && Read({{L"Alerts.ReadingTime", L"10"}}).readingAlertSec == 10.0f);
    CHECK(Read({}).alarmSec == 60 && Read({{L"Timers.AlarmLength", L"once"}}).alarmSec == 0 && Read({{L"Timers.AlarmLength", L"30"}}).alarmSec == 30 && Read({{L"Timers.AlarmLength", L"always"}}).alarmSec == -1);
    CHECK(Read({}).quickAlertSec == 3.5f && Read({{L"Alerts.ReadingTime", L"gone"}}).readingAlertSec == 6.0f);
    const SettingValues s = Read({});
    CHECK(s.expandOnHover && s.clockFollowSystem && s.amPmCollapsed && !s.amPmExpanded && !s.secondsCollapsed && s.hideShowModifiers == 0);
}

// What the right-click menu can pick over is one number for each choice, and only that changes.
void PicksAreNumbers() {
    for (const auto& [what, values] : {std::pair<const Pickable*, std::vector<int>>{&Picks::kCollapsedLyrics, {0, 1}}, {&Picks::kPosition, {0, 1, 2, 3, 4, 5}}, {&Picks::kSize, {75, 100, 125, 150, 175, 200}},
                                       {&Picks::kTimeFormat, {0, 1, 2}}, {&Picks::kSeconds, {0, 1, 2, 3}}, {&Picks::kUnits, {0, 1}}, {&Picks::kBorder, {0, 1, 2}}}) {
        SettingValues s;
        for (const int value : values) {
			CHECK(what->Parse(std::to_wstring(value)) == value);
			what->set(s, value);
            CHECK(what->get(s) == value);
        }
    }
    SettingValues s;
	for (const auto* pick : Picks::kAll) {
		CHECK(!pick->Parse(L"") && !pick->Parse(L"-1") && !pick->Parse(L"0junk"));
		CHECK(!pick->Parse(L"9999999999999999999999"));
	}
	CHECK(!Picks::kPosition.Parse(L"6") && !Picks::kSize.Parse(L"76") && !Picks::kSeconds.Parse(L"4"));
	Picks::kSeconds.set(s, Picks::kClockTab);
    CHECK(!s.secondsCollapsed && s.secondsExpanded);
    Picks::kTimeFormat.set(s, Picks::k24Hour);
    CHECK(!s.clockFollowSystem && s.use24HourClock);
}

// It goes over what the weather and the lyrics say themselves, and leaves the rest alone.
void BlockingTheNetworkTurnsOffWhatNeedsIt() {
    const auto with = [](const wchar_t* block) {
        Settings s;
        ReadSettingValues(Typed{{{L"Privacy.BlockNetwork", block}, {L"Weather.Enabled", L"1"}, {L"Lyrics.InPill", L"1"}, {L"Lyrics.Button", L"1"}, {L"Media.Enabled", L"1"}}}, s);
        ApplyNetworkBlock(s);
        return s;
    };
    const Settings blocked = with(L"1"), open = with(L"0");
    CHECK(!blocked.weather && !blocked.collapsedLyrics && !blocked.lyricsButton && blocked.media);
    CHECK(open.weather && open.collapsedLyrics && open.lyricsButton && open.media);
    CHECK(!SettingValues{}.blockNetwork);
}

void PlacesHaveTheirZone() {
    const auto is = [](const wchar_t* typed, const wchar_t* zone, const wchar_t* city) {
        const ZoneChoice choice = FindZone(typed);
        return choice.id == zone && choice.city == city;
    };
    CHECK(is(L" tokyo ", L"Tokyo Standard Time", L"Tokyo") && is(L"New York", L"Eastern Standard Time", L"New York"));
    CHECK(is(L"sao paulo", L"E. South America Standard Time", L"S\u00E3o Paulo") && is(L"BOGOTA", L"SA Pacific Standard Time", L"Bogot\u00E1"));
    CHECK(is(L"GMT Standard Time", L"GMT Standard Time", L"London"));              // from the old list
    CHECK(FindZone(L"EST").id.empty());                                            // not Budapest
    CHECK(is(L"osaka", L"Tokyo Standard Time", L"osaka"));                         // Windows knows it
    CHECK(is(L"", L"", L"") && is(L"none", L"", L"") && is(L"Atlantis", L"", L""));
}
void SeveralZonesAreAList() {
    const auto cities = [](const wchar_t* typed) {
        std::wstring all;
        for (const ZoneChoice& zone : FindZones(typed)) all += zone.city + L"|";
        return all;
    };
    CHECK(cities(L"tokyo, London,new york") == L"Tokyo|London|New York|" && cities(L"Tokyo") == L"Tokyo|" && cities(L"").empty());
    CHECK(cities(L"Atlantis, , Paris") == L"Paris|" && cities(L"Tokyo, osaka") == L"Tokyo|");   // the same time again
    CHECK(cities(L"Tokyo, London, New York, Sydney") == L"Tokyo|London|New York|");               // there is no room for more
}
// They were a setting in 0.9.0, and Windhawk keeps its value. It counts until some are picked from the menu.
void PagesFromTheOldSettingStay() {
    CHECK(ReadSettings().weatherPages.size() == std::size(Weather::kModeNames));
    g_typed[L"Weather.Tabs"] = L"conditions, wind";
    CHECK((ReadSettings().weatherPages == std::vector<int>{0, 2}));
    CHECK(ReadSettings().systemPages.size() == std::size(System::kStatNames));
    g_stored[L"WeatherPages"] = L"wind, uv";
    CHECK((ReadSettings().weatherPages == std::vector<int>{2, 3}));
    g_typed.clear(), g_stored.clear();
}
void TheShortcutsKey() {
    CHECK(HotkeyKey(L"d", 'X') == 'D' && HotkeyKey(L" 7 ", 'X') == '7' && HotkeyKey(L"Space", 'X') == VK_SPACE);
    CHECK(HotkeyKey(L"f1", 'X') == VK_F1 && HotkeyKey(L"F12", 'X') == VK_F12);
    CHECK(HotkeyKey(L"F13", 'X') == 'X' && HotkeyKey(L"", 'X') == 'X' && HotkeyKey(L"\u00E9", 'X') == 'X' && HotkeyKey(L"F1x", 'X') == 'X');
}

int main() {
    OptionsBecomeValues();
    NothingChosenIsTheDefault();
    PicksAreNumbers();
    BlockingTheNetworkTurnsOffWhatNeedsIt();
    PlacesHaveTheirZone();
    SeveralZonesAreAList();
    PagesFromTheOldSettingStay();
    TheShortcutsKey();
    std::printf(g_failures ? "%d check(s) failed\n" : "all settings tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
