// Tests for the activities: which ones the island shows, and in what order (see build/build.py --test).
void OpenMenu(POINT, const Settings&, MenuBuild, std::function<void()>) {}   // the window it opens isn't in this test
// The timer, stopwatch and reminders are in the state the clicks change.
Tools::State& ToolsNow() { return StateStore::app.tools.Edit(); }

using Kinds = std::vector<IslandKind>;
constexpr double kNow = 100.0;

// Everything at once.
AppState Busy() {
    AppState s;
    s.alerts.Edit().lockKey.active = s.alerts.Edit().output.active = s.alerts.Edit().status.active = s.alerts.Edit().notification.active = true;
    s.alerts.Edit().lockKey.expiresAt = s.alerts.Edit().output.expiresAt = s.alerts.Edit().status.expiresAt = s.alerts.Edit().notification.expiresAt = kNow + 1.0;
    s.media.Edit().available = true;
    s.media.Edit().title = L"Song";
    return s;
}
Settings AllOn() {
    Settings s;
    s.capsLock = s.outputPill = s.batteryAlerts = s.bluetoothAlerts = s.notificationBanners = s.media = true;
    return s;
}

void EveryKindIsRegisteredOnce() {
    std::set<IslandKind> seen;
    for (const ActivityProvider* a : ActivityProviders()) {
        CHECK(seen.insert(a->kind).second);
        CHECK(&ProviderFor(a->kind) == a);
    }
    CHECK(seen.size() == static_cast<size_t>(IslandKind::ToolLive) + 1);
    std::set<std::wstring> names;
    for (const TabProvider* tab : TabProviders()) CHECK(tab && names.insert(tab->name).second);
}
AppState WithTools(AppState s = {}) {
    s.tools = StateStore::app.tools;
    return s;
}
void TheMostPressingComesFirst() {
    ToolsNow().alerts.push_back({.timer = true});
    Tools::StartTimer(std::chrono::minutes(5), L"");
    CHECK((ChooseActivities(WithTools(Busy()), AllOn(), kNow) ==
           Kinds{IslandKind::ToolAlert, IslandKind::LockKey, IslandKind::ToolLive, IslandKind::Media}));
    ToolsNow().alerts.clear();
    // An alert only takes the place of the music. The timer stays where it was, and is there when the music comes back.
    CHECK((ChooseActivities(WithTools(Busy()), AllOn(), kNow) == Kinds{IslandKind::LockKey, IslandKind::ToolLive, IslandKind::Media}));
    CHECK((ChooseActivities(WithTools(Busy()), AllOn(), kNow + 2.0) == Kinds{IslandKind::Media, IslandKind::ToolLive}));
    CHECK((ChooseActivities(WithTools(), AllOn(), kNow) == Kinds{IslandKind::Idle, IslandKind::ToolLive}));
    Tools::ResetTimer();
    CHECK((ChooseActivities(WithTools(), AllOn(), kNow) == Kinds{IslandKind::Idle}));
}
// Pointing at an alert counts as open, but one that waits for an answer doesn't make way for the tabs, so what is beside it stays.
void PointingAtATimerAlertKeepsTheOther() {
    AppState s;
    s.alerts.Edit().lockKey = {.active = true, .on = true, .expiresAt = kNow + 1.0};
    g_store.view.open = true;
    CHECK((ChooseActivities(s, AllOn(), kNow) == Kinds{IslandKind::Idle}));
    s.tools.Edit().alerts.push_back({.timer = true});
    CHECK((ChooseActivities(s, AllOn(), kNow) == Kinds{IslandKind::ToolAlert, IslandKind::LockKey}));
    g_store.view.open = false;
}
void AlertsWaitWhileTyping() {
    IslandKeys::active = true;
    CHECK((ChooseActivities(Busy(), AllOn(), kNow) == Kinds{IslandKind::Media}));
    IslandKeys::active = false;
}
// Each kind of status has its own setting.
void EachStatusHasItsSetting() {
    AppState s;
    s.alerts.Edit().status = {.active = true, .expiresAt = kNow + 1.0};
    for (const auto& [kind, setting] : {std::pair{Alerts::StatusKind::Bluetooth, &Settings::bluetoothAlerts}, {Alerts::StatusKind::Usb, &Settings::usbAlerts},
                                        {Alerts::StatusKind::DoNotDisturb, &Settings::dndAlerts}, {Alerts::StatusKind::Airplane, &Settings::airplaneAlerts}}) {
        s.alerts.Edit().status.kind = kind;
        Settings settings;
        settings.*setting = true;
        CHECK(ChooseActivities(s, settings, kNow).front() == IslandKind::Status);
        settings.*setting = false;
        CHECK(ChooseActivities(s, settings, kNow).front() != IslandKind::Status);
    }
    s.alerts.Edit().status.active = false;
    s.alerts.Edit().batteryAlert = {.active = true, .expiresAt = kNow + 1.0};
    Settings settings;
    settings.batteryAlerts = true;
    CHECK(ChooseActivities(s, settings, kNow).front() == IslandKind::Battery);
    settings.batteryAlerts = false;
    CHECK(ChooseActivities(s, settings, kNow).front() != IslandKind::Battery);
}
// Over a full-screen app, only the battery, reminders, and timers come up, and those can be turned off.
void FewShowInFullScreen() {
    AppState s = Busy();
    Settings on = AllOn();
    on.usbAlerts = on.dndAlerts = on.airplaneAlerts = true;
    const auto first = [&](const Settings& settings) { return ChooseActivities(s, settings, kNow).front(); };
    g_store.view.front = FrontFacts{.covers = true, .autoHide = true};
    s.alerts.Edit().status.active = false;
    s.alerts.Edit().batteryAlert = {.active = true, .expiresAt = kNow + 1.0};
    for (const Alerts::BatteryAlertKind kind : {Alerts::BatteryAlertKind::BatteryLow, Alerts::BatteryAlertKind::LowPower, Alerts::BatteryAlertKind::Charging, Alerts::BatteryAlertKind::Charged}) {
        s.alerts.Edit().batteryAlert.kind = kind;
        CHECK(first(on) == IslandKind::Battery);               // Caps Lock and the sound output don't get in its way
    }
    s.alerts.Edit().batteryAlert.active = false;
    s.alerts.Edit().status.active = true;
    for (const Alerts::StatusKind kind : {Alerts::StatusKind::Bluetooth, Alerts::StatusKind::Usb, Alerts::StatusKind::DoNotDisturb, Alerts::StatusKind::Airplane}) {
        s.alerts.Edit().status.kind = kind;
        CHECK(first(on) == IslandKind::Media);                // nor does the notification show
    }
    g_store.view.fullscreenOverrideVisible = true;            // brought up with the shortcut, it shows them all
    CHECK(first(on) == IslandKind::LockKey);
    g_store.view.fullscreenOverrideVisible = false;
    g_store.view.front = FrontFacts{};
    CHECK(first(on) == IslandKind::LockKey);
    for (const bool wanted : {true, false}) {
        on.alertsInFullscreen = wanted;
        CHECK(ProviderFor(IslandKind::ToolAlert).OverFullScreen(on) == wanted);
        CHECK(ProviderFor(IslandKind::Battery).OverFullScreen(on) == wanted);
        CHECK(!ProviderFor(IslandKind::Media).OverFullScreen(on));
    }
}
void SettingsAndTimeTakeThemOff() {
    AppState charging = Busy();
    charging.alerts.Edit().status.active = false;
    charging.alerts.Edit().batteryAlert = {.active = true, .kind = Alerts::BatteryAlertKind::Charging, .expiresAt = kNow + 1.0};
    CHECK((ChooseActivities(charging, AllOn(), kNow + 2.0) == Kinds{IslandKind::Media}));
    Settings off = AllOn();
    off.capsLock = off.outputPill = off.batteryAlerts = off.notificationBanners = off.media = false;
    CHECK((ChooseActivities(charging, off, kNow) == Kinds{IslandKind::Idle}));
    AppState headset = Busy();
    headset.alerts.Edit().status.kind = Alerts::StatusKind::Bluetooth;
    CHECK((ChooseActivities(headset, off, kNow) == Kinds{IslandKind::Status}));
}
// A media key changes the song like any other way: it stays in the music pill.
void ASkippedSongStaysInThePill() {
    AppState s;
    s.media.Edit().available = true;
    s.media.Edit().title = L"Song";
    Send(Media::KeySkipped{true});
    s.media.Edit().skips = CurrentState()->media->skips;
    const double skipped = s.media->skips.at;
    s.media.Edit().titleChangedAt = s.media.Edit().songStartedAt = skipped + 1.0;
    CHECK((ChooseActivities(s, AllOn(), skipped + 2.0) == Kinds{IslandKind::Media}));
    CHECK(Media::PillTextNow(s, AllOn(), 0.0f, skipped + 2.0) == Media::PillText::Title);
    Media::g_ui.idleCollapsed = true;
    CHECK((ChooseActivities(s, AllOn(), skipped + 2.0) == Kinds{IslandKind::Idle}));
    Media::g_ui.idleCollapsed = false;
}
AppState SongPlaying() {
    AppState s;
    s.media.Edit() = {.available = true, .playing = {true}, .title = L"Song", .artist = L"Someone", .titleChangedAt = kNow, .songStartedAt = kNow};
    return s;
}
void ANewSongShowsItsTitle() {
    AppState s = SongPlaying();
    Settings set = AllOn();
    set.collapsedLyrics = false;
    const auto text = [&](double after, float overflow = 0.0f) { return Media::PillTextNow(s, set, overflow, kNow + after); };
    CHECK(text(3.9) == Media::PillText::Title && text(4.1) == Media::PillText::None);
    CHECK(text(5.9, 56.0f) == Media::PillText::Title && text(6.1, 56.0f) == Media::PillText::None);   // time to scroll
    CHECK(text(8.1, 5000.0f) == Media::PillText::None);                                        // but not for ever
    s.media.Edit().songStartedAt = -1.0;                                                // not heard yet
    CHECK(text(1.0) == Media::PillText::None);
}
void ThenTheLyricsOrNothing() {
    AppState s = SongPlaying();
    Settings set = AllOn();
    set.collapsedLyrics = true;
    const auto text = [&](double after) { return Media::PillTextNow(s, set, 0.0f, kNow + after); };
    CHECK(text(1.0) == Media::PillText::Title && text(5.0) == Media::PillText::None);       // none found: it leaves as well
    s.lyrics.Edit() = {.fetching = true, .matchedTitle = L"Song", .matchedArtist = L"Someone"};
    CHECK(text(5.0) == Media::PillText::Title && text(8.1) == Media::PillText::None);       // still looking: a little longer
    s.lyrics.Edit() = {.hasData = true, .synced = true, .matchedTitle = L"Song", .matchedArtist = L"Someone",
                       .lines = Lyrics::LyricsLines(std::vector<Lyrics::LyricsLine>{{.timeMs = 0, .text = L"La"}})};
    CHECK(text(1.0) == Media::PillText::Title && text(5.0) == Media::PillText::Lyrics);
    set.keepPillTitle = true;
    CHECK(text(5.0) == Media::PillText::Lyrics);
    // Paused on the way the line stays; at the very end, as by the sleep timer, it goes.
    s.media.Edit().playing.reported = false;
    s.media.Edit().endTicks = 200 * 10000000LL;
    s.media.Edit().positionTicks = 120 * 10000000LL;
    CHECK(text(5.0) == Media::PillText::Lyrics);
    s.media.Edit().positionTicks = 199 * 10000000LL;
    CHECK(text(5.0) == Media::PillText::Title);
    set.keepPillTitle = false;
    CHECK(text(5.0) == Media::PillText::None);
    set.keepPillTitle = true;
    s.media.Edit().title = L"Another";                                        // those were for the song before
    CHECK(text(100.0) == Media::PillText::Title);
}
void TheTitleCanBeKept() {
    AppState s = SongPlaying();
    Settings set = AllOn();
    set.keepPillTitle = true;
    for (bool lyrics : {false, true}) {
        set.collapsedLyrics = lyrics;
        CHECK(Media::PillTextNow(s, set, 0.0f, kNow + 500.0) == Media::PillText::Title);
    }
    s.media.Edit().title.clear();
    CHECK(Media::PillTextNow(s, set, 0.0f, kNow + 500.0) == Media::PillText::None);
}
void TabsKeepTheOrderAskedFor() {
    CHECK((ParseTabOrder(L"weather, Clock nonsense weather") == std::array<int, kTabCount>{3, 0, 1, 2, 4, 5, 6}));
    Settings s;
    s.weather = s.quickToggles = s.systemTab = s.controlCenter = false;
    g_store.tabs.mediaViewActive = false;
    CHECK((TabList(s) == std::vector<Tab>{Tab::Clock, Tab::Calendar}));
}

// Hidden pages don't show. Nothing it knows: all of them. The order is always the same.
void PagesCanBeHidden() {
	CHECK(System::PageForHit(System::kBack) == System::Page::Overview);
	for (int stat = 0; stat < System::kStats; ++stat) {
		CHECK(System::PageForHit(System::kCells + stat) == System::PageForHit(stat + 1));
	}
    CHECK((PagesIn(L"Wind, uv index; nonsense conditions wind", Weather::kModeNames) == std::vector<int>{0, 2, 3}));
    CHECK((PagesIn(L"", Weather::kModeNames) == std::vector<int>{0, 1, 2, 3, 4, 5, 6, 7}));
    CHECK(TextOfPages({0, 2, 3}, Weather::kModeNames) == L"conditions, wind, uv" && (PagesIn(L"conditions, wind, uv", Weather::kModeNames) == std::vector<int>{0, 2, 3}));
    Settings s;
    s.weatherPages = {0, 2};
    Weather::mode = 2;
    CHECK(Weather::ShownMode(s) == 2);
    Weather::mode = 5;                       // hidden while it was open
    CHECK(Weather::ShownMode(s) == 0);
    const auto after = [](int shown, std::vector<int> pages) { Weather::mode = shown, Weather::PagesChanged({0, 2, 3, 5}, pages); return Weather::mode.Value(); };
    CHECK(after(5, {0, 2, 3}) == 3 && after(5, {0, 2}) == 2 && after(0, {2, 3, 5}) == 2);   // the one before it, or the first
    CHECK(after(5, {2, 5}) == 5 && after(1, {0}) == 1);   // still there, or never was
    Weather::mode = 0;

    // The system's, with the page of all of them first. A single one has only its own.
    using System::kBattery, System::kCpu, System::kGpu;
    CHECK((System::ViewsOf({kCpu, kGpu}) == std::vector<int>{0, 1, 2}) && (System::ViewsOf({kGpu}) == std::vector<int>{2}));
    const std::vector<int> desktop{0, 1, 2, 3, 4};
    CHECK((PagesShown({kCpu, kBattery}, desktop) == std::vector<int>{kCpu}) && PagesShown({kBattery}, desktop) == desktop);
    const auto then = [](int shown, std::vector<int> pages) { System::shown = shown, System::PagesChanged({0, 1, 2, 3, 4, 5}, pages); return System::shown.Value(); };
    CHECK(then(3, {0, 1, 3}) == 2 && then(1, {1, 2}) == 0 && then(2, {1, 2}) == 2 && then(0, {4}) == 5 && then(0, {1, 2}) == 0);
    System::shown = 0;
}

void AClickIsForThePillItLandsOn() {
    OnIsland on;
    CHECK(!on.IsBeside(500.0f) && on.At(500.0f).kind == IslandKind::Idle);
    on.kinds = {IslandKind::Media, IslandKind::ToolLive};
    CHECK(!on.IsBeside(500.0f));   // the second one isn't out yet
    on.split = 300.0f;
    CHECK(!on.IsBeside(299.0f) && on.At(299.0f).kind == IslandKind::Media);
    CHECK(on.IsBeside(301.0f) && on.At(301.0f).kind == IslandKind::ToolLive);
}

// Caps Lock and another output only confirm what was just done. They don't take an open island away for that.
void SmallNewsLeavesAnOpenIslandAlone() {
    AppState s = Busy();
    s.alerts.Edit().status.active = s.alerts.Edit().notification.active = false;
    CHECK(ChooseActivities(s, AllOn(), kNow).front() == IslandKind::LockKey);
    g_store.view.open = true;
    CHECK((ChooseActivities(s, AllOn(), kNow) == Kinds{IslandKind::Media}));
    s.alerts.Edit().notification.active = true;
    CHECK(ChooseActivities(s, AllOn(), kNow).front() == IslandKind::Notification);   // that one is news
    g_store.view.open = false;
}

// Told once for each time a device connects, however many connections that is. The name says nothing about which it is.
void ADeviceConnectsOnce() {
    using namespace Alerts::BluetoothWatch;
    const winrt::guid one{1, 0, 0, {}}, two{2, 0, 0, {}};
    Connections all;
    all.known = {{L"classic", {L"Buds", false, one}}, {L"le", {L"Buds", false, one}}, {L"other", {L"Buds", false, two}}, {L"plain", {L"Buds"}}, {L"plain2", {L"Buds"}}, {L"unnamed", {L"", false, two}}};
    const auto told = [&](const wchar_t* id, bool on) { return all.Change(id, on, {}).has_value(); };
    CHECK(told(L"classic", true) && !told(L"le", true) && !told(L"classic", true));
    CHECK(told(L"other", true));                             // the same name
    CHECK(!told(L"classic", false) && !told(L"classic", true));   // the other one was there all along
    CHECK(!told(L"classic", false) && !told(L"le", false) && told(L"le", true));   // right after
    CHECK(told(L"plain", true) && told(L"plain2", true));    // without a container, each counts
    CHECK(!told(L"other", false) && !told(L"unnamed", true) && told(L"other", true));   // one without a name was never told of
    // Which device it belongs to can come by itself.
    CHECK(!all.Change(L"plain", {}, one) && !told(L"plain", false) && !told(L"plain", true));
    CHECK(!told(L"unknown", true));
}

int main() {
    ADeviceConnectsOnce();
    SmallNewsLeavesAnOpenIslandAlone();
    AClickIsForThePillItLandsOn();
    PagesCanBeHidden();
    EveryKindIsRegisteredOnce();
    TheMostPressingComesFirst();
    PointingAtATimerAlertKeepsTheOther();
    AlertsWaitWhileTyping();
    FewShowInFullScreen();
    EachStatusHasItsSetting();
    SettingsAndTimeTakeThemOff();
    ASkippedSongStaysInThePill();
    ANewSongShowsItsTitle();
    ThenTheLyricsOrNothing();
    TheTitleCanBeKept();
    TabsKeepTheOrderAskedFor();
    std::printf(g_failures ? "%d check(s) failed\n" : "all activity tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
