// Reads Windhawk's settings, and tells everyone what has changed.

void NotifyInputThreadSettingChanged();   // defined with the input thread

// "A" to "Z", "0" to "9", "Space" or "F1" to "F12". Anything else: `fallback`.
UINT HotkeyKey(const std::wstring& typed, UINT fallback) {
    const std::wstring key = ToLowerCopy(TrimmedSetting(typed));
    if (key == L"space") return VK_SPACE;
    if (key.size() == 1 && key[0] < 128 && iswalnum(key[0])) return towupper(key[0]);
    for (UINT n = 1; n <= 12; ++n) if (key == std::format(L"f{}", n)) return VK_F1 + n - 1;
    return fallback;
}

// The rows of Media.IgnoredApps, joined: names with commas between them, in lower case. "C:\\...\\Firefox.exe" counts as "firefox", so it fits the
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

// Behavior.HiddenApps, a row for each: names and whole paths, in lower case.
std::vector<std::wstring> ReadHiddenApps() {
    std::vector<std::wstring> apps;
    for (int row = 0; row < 128; ++row) {   // an empty row in the middle isn't the end
        std::wstring app = ToLowerCopy(TrimmedSetting(GetStringSettingCopy(std::format(L"Behavior.HiddenApps[{}]", row).c_str())));
        std::ranges::replace(app, L'/', L'\\');
        if (!app.empty()) apps.push_back(std::move(app));
    }
    return apps;
}

std::wstring ReadShowOn(int setting) {
    wchar_t stored[256] = {};
    Wh_GetStringValue(L"ShowOn", stored, std::size(stored));
    std::wstring picked = ShowOn::From(stored, setting);
    if (*stored && picked.empty()) Wh_SetStringValue(L"ShowOn", L"");   // the setting was changed since
    return picked;
}
// From the right-click menu. The island goes there on its next turn.
void PickShowOn(const std::wstring& picked) {
    {
        std::lock_guard lock(g_settingsMutex);
        auto next = std::make_shared<Settings>(*g_publishedSettings);
        next->showOn = picked;
        g_publishedSettings = std::move(next);
    }
    Wh_SetStringValue(L"ShowOn", ShowOn::Stored(CurrentSettings()->targetMonitor, picked).c_str());
    LookAgain(kMonitors);
    RequestFrame();
}

// Without the network, there is no weather and there are no lyrics, as if both were turned off. HttpRequest asks for nothing then either.
void ApplyNetworkBlock(Settings& settings) {
    if (settings.blockNetwork) settings.weather = settings.collapsedLyrics = settings.lyricsButton = false;
}

Settings ReadSettings() {
    Settings read;
    ReadSettingValues(WindhawkSettings{}, read);
    ApplyNetworkBlock(read);
    read.fontFamily = TrimmedSetting(read.fontFamily);
    if (read.hideShowModifiers) read.hideShowModifiers |= MOD_NOREPEAT;
    read.hideShowVk = HotkeyKey(GetStringSettingCopy(L"Behavior.HotkeyKey"), 'D');
    read.tabOrder = ParseTabOrder(GetStringSettingCopy(L"Tabs.Order"));
    read.weatherTabs = Weather::ParseTabs(GetStringSettingCopy(L"Weather.Tabs"));
    read.zones = FindZones(GetStringSettingCopy(L"Clock.OtherZones"));
    read.mediaExpandBlocklist = ReadIgnoredApps();
    read.hiddenApps = ReadHiddenApps();
    read.showOn = ReadShowOn(read.targetMonitor);
    return read;
}

// Tells those who go by a setting that it is another one now.
void TellWhatChanged(const Settings& before, const Settings& now) {
    const auto changed = [&](auto... setting) { return ((now.*setting != before.*setting) || ...); };

    if (now.blockNetwork) HttpRequest::CancelAll();   // what was asked before
    LookAgain(kEverything);
    RequestFrame();
    PostEvent(Alerts::AlertTimesSet{{now.quickAlertSec, now.readingAlertSec}});
    if (!now.notificationBanners) PostEvent(Alerts::NotificationsCleared{});
    // Turned off, the last reading stays, to fade out with. Turned on, it begins anew.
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
    if (!g_islandOn) g_screenScale = GetMonitorDpiScale(GetAnchorMonitorFor(next));   // from then on the loop does it, as the island gets there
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
