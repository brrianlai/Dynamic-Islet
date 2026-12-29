void NotifyInputThreadSettingChanged();   // defined with the input thread

// "A" to "Z", "0" to "9", "Space" or "F1" to "F12". Anything else: `fallback`.
UINT HotkeyKey(const std::wstring& typed, UINT fallback) {
    const std::wstring key = ToLowerCopy(TrimmedSetting(typed));
    if (key == L"space") return VK_SPACE;
    if (key.size() == 1 && key[0] < 128 && iswalnum(key[0])) return towupper(key[0]);
    for (UINT n = 1; n <= 12; ++n) if (key == std::format(L"f{}", n)) return VK_F1 + n - 1;
    return fallback;
}

// A list of app names, joined with commas in lower case. "C:\\...\\Firefox.exe" becomes "firefox", which fits the
// player's name and its app id too.
std::vector<std::wstring> ParseAppNames(const std::wstring& typed) {
    std::vector<std::wstring> apps;
    for (const auto part : std::views::split(typed, L',')) {
        std::wstring app = ToLowerCopy(BaseNameFromPath(TrimmedSetting(std::wstring(std::wstring_view(part)))));
        if (app.size() > 4 && (app.ends_with(L".exe") || app.ends_with(L".com"))) app.resize(app.size() - 4);
        if (!app.empty()) apps.push_back(std::move(app));
    }
    return apps;
}

std::vector<std::wstring> ReadAppNames(PCWSTR setting) {
    std::wstring all;
    for (int row = 0; row < 128; ++row) all += GetStringSettingCopy(std::format(L"{}[{}]", setting, row).c_str()) + L",";
    return ParseAppNames(all);
}

// Names and whole paths, in lower case.
std::vector<std::wstring> ReadHiddenApps() {
    std::vector<std::wstring> apps;
    for (int row = 0; row < 128; ++row) {   // an empty row in the middle isn't the end
        std::wstring app = ToLowerCopy(TrimmedSetting(GetStringSettingCopy(std::format(L"Behavior.HiddenApps[{}]", row).c_str())));
        std::ranges::replace(app, L'/', L'\\');
        if (!app.empty()) apps.push_back(std::move(app));
    }
    return apps;
}

// A pick from the right-click menu and a reload of the settings go one after the other, or the reload could put back what
// it read before the pick. Taken before g_settingsMutex, and never while waiting for another thread.
std::mutex g_picksMutex;
// @testing
void (*g_afterSettingsRead)() = nullptr;   // called in between, for the tests
// @end testing

// What the right-click menu picks in place of a setting. It is forgotten once that setting is changed.
namespace PickedOver {
std::wstring Stored(int setting, const std::wstring& picked) { return std::format(L"{} {}", setting, picked); }
std::wstring From(const std::wstring& stored, int setting) {
    const std::wstring over = Stored(setting, L"");
    return stored.starts_with(over) ? stored.substr(over.size()) : L"";
}
std::wstring Read(PCWSTR name, int setting) {
    wchar_t stored[256] = {};
    Wh_GetStringValue(name, stored, std::size(stored));
    std::wstring picked = From(stored, setting);
    if (*stored && picked.empty()) Wh_SetStringValue(name, L"");   // the setting was changed since
    return picked;
}
}

template <class F>
void ChangeSettings(F&& change) {
    std::lock_guard lock(g_settingsMutex);
    auto next = std::make_shared<Settings>(*g_publishedSettings);
    change(*next);
    g_publishedSettings = std::move(next);
}

// The island goes there on its next turn.
void PickShowOn(const std::wstring& picked) {
    {
        std::lock_guard picks(g_picksMutex);
        ChangeSettings([&](Settings& s) { s.showOn = picked; });
        Wh_SetStringValue(L"ShowOn", PickedOver::Stored(CurrentSettings()->targetMonitor, picked).c_str());
    }
    LookAgain(kMonitors);
    RequestFrame();
}

// The other settings that the menu can pick over, each as a number there.
struct Pickable {
    PCWSTR stored;   // the name that a pick is kept under
    int (*get)(const SettingValues&);
	void (*set)(SettingValues&, int);
	int maximum;
	int minimum = 0;
	int step = 1;

	bool Accepts(int value) const {
		return value >= minimum && value <= maximum && (value - minimum) % step == 0;
	}
	// Only the decimal values written by this menu can override Windhawk's settings.
	std::optional<int> Parse(std::wstring_view text) const {
		if (text.empty()) return std::nullopt;
		int value = 0;
		for (const wchar_t digit : text) {
			if (digit < L'0' || digit > L'9') return std::nullopt;
			value = value * 10 + (digit - L'0');
			if (value > maximum) return std::nullopt;
		}
		if (!Accepts(value)) return std::nullopt;
		return value;
	}
};
namespace Picks {
const Pickable kCollapsedLyrics{L"CollapsedLyrics", [](const SettingValues& s) -> int { return s.collapsedLyrics; }, [](SettingValues& s, int on) { s.collapsedLyrics = on != 0; }, 1};
const Pickable kPosition{L"Position", [](const SettingValues& s) { return static_cast<int>(s.position); }, [](SettingValues& s, int at) { s.position = static_cast<Position>(at); }, static_cast<int>(Position::BottomRight)};
const Pickable kSize{L"Size", [](const SettingValues& s) { return static_cast<int>(std::lround(100.0f * s.baseSizeScale)); },   // %
                     [](SettingValues& s, int percent) { s.baseSizeScale = static_cast<float>(percent) / 100.0f; }, 200, 75, 25};
const Pickable kBorder{L"Border", [](const SettingValues& s) { return s.borderPx; }, [](SettingValues& s, int px) { s.borderPx = px; }, 2};
enum { kFollowWindows, k12Hour, k24Hour };
const Pickable kTimeFormat{L"TimeFormat", [](const SettingValues& s) -> int { return s.clockFollowSystem ? kFollowWindows : s.use24HourClock ? k24Hour : k12Hour; },
	[](SettingValues& s, int format) {
		s.clockFollowSystem = format == kFollowWindows;
		s.use24HourClock = format == k24Hour;
	}, k24Hour};
enum { kNowhere, kCollapsed, kClockTab, kBoth };
const Pickable kSeconds{L"ShowSeconds", [](const SettingValues& s) -> int { return (s.secondsCollapsed ? kCollapsed : 0) + (s.secondsExpanded ? kClockTab : 0); },
	[](SettingValues& s, int where) {
		s.secondsCollapsed = (where & kCollapsed) != 0;
		s.secondsExpanded = (where & kClockTab) != 0;
	}, kBoth};
enum { kMetric, kImperial };
const Pickable kUnits{L"WeatherUnits", [](const SettingValues& s) -> int { return s.weatherFahrenheit ? kImperial : kMetric; }, [](SettingValues& s, int units) { s.weatherFahrenheit = units == kImperial; }, kImperial};
const Pickable* const kAll[] = {&kCollapsedLyrics, &kPosition, &kSize, &kBorder, &kTimeFormat, &kSeconds, &kUnits};
}
void PickSetting(const Pickable& what, int value) {
	if (!what.Accepts(value)) return;
    {
        std::lock_guard picks(g_picksMutex);
        ChangeSettings([&](Settings& s) { what.set(s, value); });
        Wh_SetStringValue(what.stored, PickedOver::Stored(what.get(CurrentSettings()->own), std::to_wstring(value)).c_str());
    }
    if (&what == &Picks::kCollapsedLyrics) Lyrics::g_lyricsWake.Set();   // it may have to look them up
    RequestFrame();
}

// Which pages of a tab show. There is no setting for it in Windhawk.
struct PageList {
    PCWSTR stored;
    std::vector<int> Settings::*pages;
    std::span<const PageName> names;
};
const PageList kWeatherPages{L"WeatherPages", &Settings::weatherPages, Weather::kModeNames};
const PageList kSystemPages{L"SystemPages", &Settings::systemPages, System::kStatNames};
void PickPages(const PageList& list, const std::vector<int>& pages) {
    {
        std::lock_guard picks(g_picksMutex);
        ChangeSettings([&](Settings& s) { s.*list.pages = pages; });
        Wh_SetStringValue(list.stored, TextOfPages(pages, list.names).c_str());
    }
    RequestFrame();
}
std::vector<int> ReadPages(const PageList& list) {
    wchar_t stored[256] = {};
    Wh_GetStringValue(list.stored, stored, std::size(stored));
    return PagesIn(stored, list.names);
}

// As if weather and lyrics were turned off. HttpRequest asks for nothing then either.
void ApplyNetworkBlock(Settings& settings) {
	if (settings.blockNetwork) {
		settings.weather = false;
		settings.collapsedLyrics = false;
		settings.lyricsButton = false;
	}
}

Settings ReadSettings() {
    Settings read;
    ReadSettingValues(WindhawkSettings{}, read);
    read.own = read;
    for (const Pickable* what : Picks::kAll) {
		const auto picked = what->Parse(PickedOver::Read(what->stored, what->get(read.own)));
		if (picked) what->set(read, *picked);
    }
    ApplyNetworkBlock(read);   // after what the menu picked, so that it can't turn the network back on
    read.fontFamily = TrimmedSetting(read.fontFamily);
    if (read.hideShowModifiers) read.hideShowModifiers |= MOD_NOREPEAT;
    read.hideShowVk = HotkeyKey(GetStringSettingCopy(L"Behavior.HotkeyKey"), 'D');
    if (read.openModifiers) read.openModifiers |= MOD_NOREPEAT;
    read.openVk = HotkeyKey(GetStringSettingCopy(L"Behavior.OpenHotkeyKey"), 'I');
    read.tabOrder = ParseTabOrder(GetStringSettingCopy(L"Tabs.Order"));
    read.weatherPages = ReadPages(kWeatherPages);
    read.systemPages = ReadPages(kSystemPages);
    read.zones = FindZones(GetStringSettingCopy(L"Clock.OtherZones"));
    read.mediaExpandBlocklist = ReadAppNames(L"Media.IgnoredApps");
    read.notificationApps = ReadAppNames(L"Alerts.NotificationApps");
    read.hiddenApps = ReadHiddenApps();
    read.showOn = PickedOver::Read(L"ShowOn", read.targetMonitor);
    return read;
}

void TellWhatChanged(const Settings& before, const Settings& now) {
    const auto changed = [&](auto... setting) { return ((now.*setting != before.*setting) || ...); };

    if (now.blockNetwork) HttpRequest::CancelAll();   // ends the requests that are still out
    LookAgain(kEverything);
    RequestFrame();
    PostEvent(Alerts::AlertTimesSet{{now.quickAlertSec, now.readingAlertSec}});
    if (!now.notificationBanners) PostEvent(Alerts::NotificationsCleared{});
    // Turned off, the last reading stays, to fade out with.
    if (now.weather && changed(&Settings::weather, &Settings::weatherCity)) Weather::SettingsChanged();
    if (changed(&Settings::mediaExpandBlocklist)) Media::g_mediaWake.Set();
    if (changed(&Settings::capsLock, &Settings::numLock, &Settings::media)) NotifyInputThreadSettingChanged();
    g_notificationsWake.Set();
    Lyrics::g_lyricsWake.Set();
    // Posted: a hot key can only be changed on its window's thread.
    if (g_hwnd && changed(&Settings::hideShowModifiers, &Settings::hideShowVk, &Settings::openModifiers, &Settings::openVk)) PostMessageW(g_hwnd, WM_APP_APPLY_HOTKEY, 0, 0);
}

// At the start, before there is a window, and on Windhawk's thread after each change.
void LoadSettings() {
    std::shared_ptr<const Settings> before, now;
    {
        std::lock_guard picks(g_picksMutex);
        Settings next = ReadSettings();
        // @testing
        if (g_afterSettingsRead) g_afterSettingsRead();
        // @end testing
        if (!g_islandOn) g_screenScale = GetMonitorDpiScale(GetAnchorMonitorFor(next));   // from then on, the loop does it
        g_motionSpeed = next.motionSpeed;
        Lyrics::LoadLyricsOffset();
        g_bannersEnabled = next.notificationBanners;
        g_respectDnd = next.notificationRespectDnD;

        now = std::make_shared<const Settings>(std::move(next));
        std::lock_guard lock(g_settingsMutex);
        before = std::exchange(g_publishedSettings, now);
    }
    TellWhatChanged(*before, *now);
}
