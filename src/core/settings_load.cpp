void NotifyInputThreadSettingChanged();   // defined with the input thread

// "A" to "Z", "0" to "9", "Space" or "F1" to "F12". Anything else: `fallback`.
UINT HotkeyKey(const std::wstring& typed, UINT fallback) {
    const std::wstring key = ToLowerCopy(TrimmedSetting(typed));
    if (key == L"space") return VK_SPACE;
    if (key.size() == 1 && key[0] < 128 && iswalnum(key[0])) return towupper(key[0]);
    for (UINT n = 1; n <= 12; ++n) if (key == std::format(L"f{}", n)) return VK_F1 + n - 1;
    return fallback;
}

// Media.IgnoredApps, joined with commas in lower case. "C:\\...\\Firefox.exe" becomes "firefox", which fits the
// player's name and its app id too.
std::vector<std::wstring> ParseIgnoredApps(const std::wstring& typed) {
    std::vector<std::wstring> apps;
    for (const auto part : std::views::split(typed, L',')) {
        std::wstring app = ToLowerCopy(BaseNameFromPath(TrimmedSetting(std::wstring(std::wstring_view(part)))));
        if (app.size() > 4 && (app.ends_with(L".exe") || app.ends_with(L".com"))) app.resize(app.size() - 4);
        if (!app.empty()) apps.push_back(std::move(app));
    }
    return apps;
}

std::vector<std::wstring> ReadIgnoredApps() {
    std::wstring all;
    for (int row = 0; row < 128; ++row) all += GetStringSettingCopy(std::format(L"Media.IgnoredApps[{}]", row).c_str()) + L",";
    return ParseIgnoredApps(all);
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
    ChangeSettings([&](Settings& s) { s.showOn = picked; });
    Wh_SetStringValue(L"ShowOn", PickedOver::Stored(CurrentSettings()->targetMonitor, picked).c_str());
    LookAgain(kMonitors);
    RequestFrame();
}

void PickCollapsedLyrics(bool shown) {
    ChangeSettings([&](Settings& s) { s.collapsedLyrics = shown; });
    Wh_SetStringValue(L"CollapsedLyrics", PickedOver::Stored(CurrentSettings()->collapsedLyricsSet, shown ? L"1" : L"0").c_str());
    Lyrics::g_lyricsWake.Set();
    RequestFrame();
}

// As if weather and lyrics were turned off. HttpRequest asks for nothing then either.
void ApplyNetworkBlock(Settings& settings) {
    if (settings.blockNetwork) settings.weather = settings.collapsedLyrics = settings.lyricsButton = false;
}

Settings ReadSettings() {
    Settings read;
    ReadSettingValues(WindhawkSettings{}, read);
    read.collapsedLyricsSet = read.collapsedLyrics;
    if (const std::wstring picked = PickedOver::Read(L"CollapsedLyrics", read.collapsedLyricsSet); !picked.empty()) read.collapsedLyrics = picked == L"1";
    ApplyNetworkBlock(read);   // after what the menu picked, so that it can't turn the network back on
    read.fontFamily = TrimmedSetting(read.fontFamily);
    if (read.hideShowModifiers) read.hideShowModifiers |= MOD_NOREPEAT;
    read.hideShowVk = HotkeyKey(GetStringSettingCopy(L"Behavior.HotkeyKey"), 'D');
    read.tabOrder = ParseTabOrder(GetStringSettingCopy(L"Tabs.Order"));
    read.weatherTabs = Weather::ParseTabs(GetStringSettingCopy(L"Weather.Tabs"));
    read.zones = FindZones(GetStringSettingCopy(L"Clock.OtherZones"));
    read.mediaExpandBlocklist = ReadIgnoredApps();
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
    if (now.weather && changed(&Settings::weather, &Settings::weatherCity, &Settings::weatherFahrenheit)) Weather::SettingsChanged();
    if (changed(&Settings::mediaExpandBlocklist)) Media::g_mediaWake.Set();
    if (changed(&Settings::capsLock, &Settings::media)) NotifyInputThreadSettingChanged();
    g_notificationsWake.Set();
    Lyrics::g_lyricsWake.Set();
    // Posted: a hot key can only be changed on its window's thread.
    if (g_hwnd && changed(&Settings::hideShowModifiers, &Settings::hideShowVk)) PostMessageW(g_hwnd, WM_APP_APPLY_HOTKEY, 0, 0);
}

// At the start, before there is a window, and on Windhawk's thread after each change.
void LoadSettings() {
    Settings next = ReadSettings();
    if (!g_islandOn) g_screenScale = GetMonitorDpiScale(GetAnchorMonitorFor(next));   // from then on, the loop does it
    g_motionSpeed = next.motionSpeed;
    Lyrics::PublishLyricsOffsets(next.lyricsOffsetMs);
    g_bannersEnabled = next.notificationBanners;
    g_respectDnd = next.notificationRespectDnD;

    const auto now = std::make_shared<const Settings>(std::move(next));
    std::shared_ptr<const Settings> before;
    {
        std::lock_guard lock(g_settingsMutex);
        before = std::exchange(g_publishedSettings, now);
    }
    TellWhatChanged(*before, *now);
}
