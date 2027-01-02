// The right-click menus.
// One reminder goes from wherever it is listed, all of them from the card that leads there. The circle is only as large as it looks.
void RemindersClearFromTheirMenu() {
    std::shared_ptr<const Settings> before = g_publishedSettings;
    Settings settings = g_testSettings;
    settings.controlCenter = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const auto was = g_store.hits.page;
    const std::vector<Tools::Reminder> kept = ToolsNow().reminders;
    ToolsNow().reminders.clear();
    for (int i = 0; i < 5; ++i) ToolsNow().reminders.push_back({i + 1, UnixNowSeconds() + 86400 * (i + 1), L"One"});
    AppState state;
    const auto on = [&](int id) {   // the menu of what is there
        const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
        for (int i = 0; i < 12; ++i) Draw(state, open, std::nullopt);
        for (const HitRegion& r : g_store.hits.regions) if (r.kind == HitKind::Tool && r.index == id) return ContextMenuItems(*CurrentSettings(), MenuUnder(r, 10, settings));
        CHECK(!"there");
        return MenuItems{};
    };
    const auto clear = [&](int id, const wchar_t* label) {
        const MenuItems items = on(id);
        const auto it = std::find_if(items.begin(), items.end(), [&](const MenuItem& item) { return item.label == label; });
        CHECK(it != items.end());
        if (it != items.end()) it->run();
    };
    const auto left = [&](int64_t id) { return std::any_of(ToolsNow().reminders.begin(), ToolsNow().reminders.end(), [&](const Tools::Reminder& r) { return r.id == id && !r.removed; }); };
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kReminders;
    clear(Tools::ToolHit::kReminderFirst + 1, L"Clear reminder");
    CHECK(left(1) && !left(2) && left(3));
    clear(Tools::ToolHit::kReminderFirst + 1, L"Undo");   // it is still there for a moment
    CHECK(left(2));
    clear(Tools::ToolHit::kReminderFirst + 1, L"Clear reminder");
    CHECK(!left(2));
    on(Tools::ToolHit::kReminderFirst);
    CHECK(Click(Tools::ToolHit::kReminderTick + 1) && left(2));   // its circle brings it back as well
    clear(Tools::ToolHit::kReminderFirst + 1, L"Clear reminder");
    clear(Tools::ToolHit::kReminderFirst, L"Clear reminder");
    CHECK(!left(1) && left(3));
    on(Tools::ToolHit::kReminderFirst);
    for (const HitRegion& r : g_store.hits.regions) {
        if (r.kind == HitKind::Tool && r.index >= Tools::ToolHit::kReminderTick) CHECK(r.r - r.l < 50.0f && r.b - r.t < 50.0f);
    }
    std::erase_if(ToolsNow().reminders, [](const Tools::Reminder& r) { return r.removed; });   // some time later
    // Changing one opens it in the list, wherever the menu was.
    GoToTab(Tab::Calendar);
    clear(Tools::ToolHit::kUpcoming, L"Edit reminder");
    CHECK(CurrentTab(settings) == Tab::Control && Tools::OnEditor() && Tools::g_editor.id == 3);
    Tools::CancelEditor();
    g_store.view.clickExpanded = false, g_store.view.openUntil = 0.0;
    GoToTab(Tab::Calendar);
    clear(Tools::ToolHit::kUpcoming + 1, L"Clear reminder");
    CHECK(left(3) && !left(4) && left(5));
    ToolsNow().reminders.push_back({.id = 9, .dueUnix = UnixNowSeconds() - 1, .message = L"Up now", .firing = true});
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    clear(Tools::ToolHit::kReminders, L"Clear all reminders");
    CHECK(!left(3) && !left(5) && left(9));   // what is up now is answered there
    clear(Tools::ToolHit::kReminders, L"Undo clear");
    CHECK(left(3) && !left(4) && left(5));   // those that went together; the one from before takes another
    CHECK(on(Tools::ToolHit::kReminders)[2].label == L"Undo clear");
    on(Tools::ToolHit::kReminders)[2].run();
    CHECK(left(4));
    clear(Tools::ToolHit::kReminders, L"Clear all reminders");
    ToolsNow().reminders = {ToolsNow().reminders.back()};
    CHECK(Tools::ToolItems(Tools::ToolAt({}, 10), settings).empty());
    ToolsNow().reminders = kept;
    g_store.hits.page = was;
    g_publishedSettings = before;
}

// Show on lists the screens by name, and ticks the one that counts.
void TheScreensAreInTheMenu() {
    const std::shared_ptr<const Settings> before = g_publishedSettings;
    const auto ticked = [](const std::vector<NamedScreen>& screens) {
        const MenuItems items = ContextMenuItems(*CurrentSettings(), {}, {}, screens);
        const auto on = std::ranges::find(items, L"Show on", &MenuItem::label);
        if (on == items.end()) return std::wstring(L"none");
        CHECK(std::ranges::count_if(on->sub, &MenuItem::checked) == 1);
        return on->detail;
    };
    const auto set = [&](int target, const wchar_t* showOn) {
        Settings settings = *before;
        settings.targetMonitor = target, settings.showOn = showOn;
        g_publishedSettings = std::make_shared<Settings>(settings);
    };
    const std::vector<NamedScreen> two = {{L"a", L"DELL U2720Q"}, {L"b", L""}};
    CHECK(ticked({}) == L"none" && ticked({two[0]}) == L"none");   // nothing to choose from
    set(0, L""); CHECK(ticked(two) == L"Primary monitor");
    set(-1, L""); CHECK(ticked(two) == L"Follow the mouse");
    set(1, L""); CHECK(ticked(two) == L"DELL U2720Q");
    set(2, L""); CHECK(ticked(two) == L"Display 2");
    set(4, L""); CHECK(ticked(two) == L"Primary monitor");
    set(-1, L"B"); CHECK(ticked(two) == L"Display 2");
    set(2, L"primary"); CHECK(ticked(two) == L"Primary monitor");
    set(2, L"unplugged"); CHECK(ticked(two) == L"Primary monitor");
    set(0, L"");
    ShowOnItem(*CurrentSettings(), two).sub[3].run();
    CHECK(CurrentSettings()->showOn == L"a" && ticked(two) == L"DELL U2720Q" && ShowOnItem(*CurrentSettings(), two).sub[3].detail == L"Display 1");
    ShowOnItem(*CurrentSettings(), two).sub[1].run();
    CHECK(ShowOn::FollowsPointer(*CurrentSettings()));
    g_publishedSettings = before;
    // Kept until the setting it was picked over is another one.
    CHECK(PickedOver::From(PickedOver::Stored(-1, L"a b"), -1) == L"a b" && PickedOver::From(PickedOver::Stored(-1, L"a"), 0).empty());
    CHECK(PickedOver::From(PickedOver::Stored(1, L"a"), 0).empty() && PickedOver::From(L"", 0).empty());
    // A real screen has an id and a name, and they go together.
    const std::vector<HMONITOR> screens = Screens();
    const auto known = ScreensByTheirId();
    double took = NowSeconds();
    for (int i = 0; i < 100; ++i) ScreenId(screens.front());
    took = NowSeconds() - took;
    CHECK(took < 0.5);   // it is asked in every frame while the island goes
    if (!screens.empty() && !known.empty()) CHECK(known.contains(ToLowerCopy(ScreenId(screens.front()))));
    if (std::getenv("ISLAND_SAY")) for (const auto& [id, screen] : known) std::printf("SCREEN %ls = %ls (%.3f ms)\n", id.c_str(), screen.name.c_str(), took * 10.0);
}
// The card of a timer or stopwatch that isn't going starts it.
void IdleCardsStartFromTheirMenu() {
    std::shared_ptr<const Settings> before = g_publishedSettings;
    Settings settings = g_testSettings;
    settings.controlCenter = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const auto was = g_store.hits.page;
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    ShowPage(settings);
    Tools::ResetTimer();
    Tools::ClearStopwatch();
    const auto first = [&](int id) { return ContextMenuItems(*CurrentSettings(), MenuUnder({.kind = HitKind::Tool, .index = id}, 10, settings)).front(); };
    const MenuItem timer = first(Tools::ToolHit::kTimer);
    CHECK(timer.label == L"Start timer" && timer.sub.size() == 4);
    if (timer.sub.size() == 4) timer.sub[1].run();
    CHECK(ToolsNow().timer.phase == Tools::TimerState::Phase::Running && ToolsNow().timer.duration == std::chrono::minutes(15));
    CHECK(first(Tools::ToolHit::kTimer).label == L"Pause timer");
    const MenuItem stopwatch = first(Tools::ToolHit::kStopwatch);
    CHECK(stopwatch.label == L"Start stopwatch");
    stopwatch.run();
    CHECK(ToolsNow().stopwatch.running && first(Tools::ToolHit::kStopwatch).label == L"Pause stopwatch");
    // With as many laps as there can be, neither the menu nor the button offers another. Stopped, the button resets.
    const auto offersLap = [&] {
        Tools::g_ui.page = Tools::ToolPage::kStopwatch;
        g_store.view.open = true;
        for (int i = 0; i < 2; ++i) Draw(StateStore::OnWindowThread(), Activity{IslandKind::Idle, kIslandWidth, kIslandHeight}, std::nullopt), g_testNow += 0.7;
        const bool button = RegionOf(g_store.hits.regions, {HitKind::Tool, Tools::ToolHit::kSwLap}) != nullptr;
        const MenuItems items = Tools::LiveToolItems(Tools::LiveTool::Stopwatch);
        const auto lap = std::ranges::find(items, L"Lap", &MenuItem::label);
        return std::pair{button, lap != items.end() && lap->enabled};
    };
    for (size_t i = 1; i < Tools::kMaxLaps; ++i) Tools::Do(Tools::StopwatchLapped{});
    CHECK((offersLap() == std::pair{true, true}));
    Tools::Do(Tools::StopwatchLapped{});
    CHECK(ToolsNow().stopwatch.laps.size() == Tools::kMaxLaps && (offersLap() == std::pair{false, false}));
    Tools::ToggleStopwatch();
    CHECK((offersLap() == std::pair{true, false}));
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    g_store.view.open = false;
    Tools::ResetTimer();
    Tools::ClearStopwatch();
	CHECK(!ToolsNow().stopwatch.Active());
    g_store.hits.page = was;
    g_publishedSettings = before;
}
// A finished timer and a due reminder offer their two buttons on a right click, under the alerts' own words.
void AToolAlertHasItsOwnMenu() {
    const std::vector<IslandKind> kinds = std::exchange(g_onIsland.kinds, {IslandKind::ToolAlert});
    const auto was = std::exchange(g_store.hits.page, std::nullopt);
    Settings settings = g_testSettings;
    settings.snoozeMin = 5;
    for (const bool timer : {true, false}) {
        for (const size_t answer : {0, 1}) {
            StateStore::app.tools.Edit() = {};
            Tools::Do(Tools::AlertTried{timer});
            g_onIsland.item = ToolsNow().alertShownAt;
            const MenuItems items = MenuUnder({}, 10, settings)(settings);
            CHECK(items.size() == 2 && items[0].label == (timer ? L"Start again" : L"Snooze") && items[1].label == (timer ? L"Stop" : L"Done"));
            items[answer].run();
            CHECK(ToolsNow().alerts.empty());
            CHECK(!timer || (ToolsNow().timer.phase == Tools::TimerState::Phase::Running) == (answer == 0));
        }
    }
    Tools::ResetTimer();
    g_onIsland.kinds = kinds;
    g_store.hits.page = was;
}
// Every page has its own items first, then a line, then the ones that are the same everywhere.
void EachPageHasItsOwnMenu() {
    std::shared_ptr<const Settings> before = g_publishedSettings;
    Settings settings = g_testSettings;
    settings.weather = settings.weatherInPill = settings.quickToggles = settings.controlCenter = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const auto was = g_store.hits.page;
    ShowPage(settings);
    using Names = std::vector<std::wstring>;
    // The items of the page itself; the general ones are checked on the way.
    auto page = [&](const HitRegion& hit = {}) {
        if (g_store.hits.page) ShowPage(settings);
        const MenuItems items = ContextMenuItems(*CurrentSettings(), MenuUnder(hit, 10, settings));
        Names names;
        for (const MenuItem& item : items) names.push_back(item.label);
        for (const wchar_t* always : {L"Keep expanded", L"Windhawk settings"})
            CHECK(std::count(names.begin(), names.end(), always) == 1);
        const auto general = std::find(names.begin(), names.end(), L"Keep expanded");
        CHECK(general == names.begin() || items[static_cast<size_t>(general - names.begin()) - 1].line);
        names.erase(general, names.end());
        if (!names.empty()) names.pop_back();
        return names;
    };
    GoToTab(Tab::Weather);
    CHECK((page() == Names{L"Refresh", L"", L"Units", L"Show pages"}));
    GoToTab(Tab::System);
    CHECK(page() == Names{L"Show pages"});
    GoToTab(Tab::Toggles);
    CHECK((page() == Names{L"Output", L"Microphone"}));
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Media);
    CHECK((page() == Names{L"Lyrics on collapsed island", L"", L"Output", L"Media source", L"Lyrics", L"Sleep timer"}));   // nothing is playing
    // A music player has them, unless the song turned out to have none.
    const AppState kept = StateStore::app;
    const auto song = [&](Lyrics::State lyrics) {
        Media::State& media = StateStore::app.media.Edit();
        media.available = media.shuffleSupported = true;
        media.title = L"Song", media.artist = L"Someone";
        StateStore::app.lyrics.Edit() = std::move(lyrics);
        StateStore::published = std::make_shared<AppState>(StateStore::app);
    };
    const std::wstring kFirst = L"Lyrics on collapsed island";   // always there
    song({});
    CHECK((page() == Names{L"Show lyrics", L"Lyrics on collapsed island", L"", L"Output", L"Media source", L"Lyrics", L"Sleep timer"}));
    ContextMenuItems(*CurrentSettings(), MenuUnder({}, 10, settings))[0].run();
    CHECK(Media::g_ui.lyricsOpen && CurrentTab(settings) == Tab::Media && g_store.view.openUntil > NowSeconds() + 1.0);
    song({.matchedTitle = L"Song", .matchedArtist = L"Someone"});
    CHECK(page().front() == L"Hide lyrics");
    ContextMenuItems(*CurrentSettings(), MenuUnder({}, 10, settings))[0].run();
    CHECK(!Media::g_ui.lyricsOpen && page().front() == kFirst);   // none for this song
    song({.fetching = true, .matchedTitle = L"Song", .matchedArtist = L"Someone"});
    CHECK(page().front() == L"Show lyrics");
    song({.matchedTitle = L"The one before", .matchedArtist = L"Someone"});
    CHECK(page().front() == L"Show lyrics");
    // On the closed pill, they are out of sight, also when they are what it opens on.
    Media::g_ui.lyricsOpen = true;
    CHECK(Media::MediaMenuItems(*CurrentSettings(), false).front().label == L"Show lyrics" && Media::MediaMenuItems(*CurrentSettings(), true).front().label == L"Hide lyrics");
    Media::g_ui.lyricsOpen = false;
    settings.lyricsButton = false;
    g_publishedSettings = std::make_shared<Settings>(settings);
    CHECK(page().front() == L"Lyrics on collapsed island");   // it isn't about the button
    // Ticked while they are on, and a click turns them round, also from the closed pill.
    const auto onPill = [] {
        const MenuItems items = Media::MediaMenuItems(*CurrentSettings(), false);
        return *std::ranges::find(items, L"Lyrics on collapsed island", &MenuItem::label);
    };
    for (const bool shown : {true, false}) {
        CHECK(CurrentSettings()->collapsedLyrics == shown && onPill().checked == shown);
        onPill().run();
    }
    CHECK(CurrentSettings()->collapsedLyrics);
    // It is always on the player's page, once. The others have it while there is media on the collapsed pill, unless the song is
    // known to have no lyrics that can be followed along.
    const Lyrics::LyricsLines words(std::vector<Lyrics::LyricsLine>{{.text = L"la"}});
    const auto times = [&](const HitRegion& hit = {}) { return std::ranges::count(page(hit), kFirst); };
    const Tab pages[] = {Tab::Clock, Tab::Calendar, Tab::Weather, Tab::System, Tab::Toggles, Tab::Control, Tab::Media};
    const auto others = [&](bool have) {
        for (const Tab tab : pages) {
            GoToTab(tab);
            CHECK(times() == (have || tab == Tab::Media ? 1 : 0));
        }
    };
    song({});   // not looked up yet
    others(true);
    song({.matchedTitle = L"Song", .matchedArtist = L"Someone"});
    others(false);
    song({.matchedTitle = L"Song", .matchedArtist = L"Someone", .lines = words});   // without times
    others(false);
    song({.synced = true, .matchedTitle = L"Song", .matchedArtist = L"Someone", .lines = words});
    others(true);
    GoToTab(Tab::Calendar);
    CHECK((page() == Names{kFirst}));
    Media::g_ui.idle = true;   // paused for long, the pill is the clock's
    others(false);
    Media::g_ui.idle = false;
    settings.blockNetwork = true;   // then there are none to show
    g_publishedSettings = std::make_shared<Settings>(settings);
    CHECK(!Media::CollapsedLyricsItem(*CurrentSettings()).enabled);
    settings.blockNetwork = false;
    settings.lyricsButton = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    StateStore::app = kept;
    StateStore::published = std::make_shared<AppState>(StateStore::app);
    g_store.view.openUntil = 0.0;
    g_store.view.clickExpanded = false;
    g_store.tabs.mediaViewActive = false;
    GoToTab(Tab::Calendar);
    CHECK(page().empty());

    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kTimer;
    Tools::ResetTimer();
    CHECK(page() == Names{L"Start timer"});
    Tools::StartTimer(Tools::ToolMs(60000), L"");
    CHECK((page() == Names{L"Pause timer", L"Clear timer"}));
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    CHECK(page().empty());
    CHECK((page({.kind = HitKind::Tool, .index = Tools::ToolHit::kTimer}) == Names{L"Pause timer", L"Clear timer"}));
    CHECK((page({.kind = HitKind::Tool, .index = Tools::ToolHit::kTimerStart}) == Names{L"Pause timer", L"Clear timer"}));   // the button on its card
    Tools::ResetTimer();
    Tools::ToggleStopwatch();
    Tools::g_ui.page = Tools::ToolPage::kStopwatch;
    CHECK((page() == Names{L"Pause stopwatch", L"Lap", L"Clear stopwatch"}));
    Sleep(20);   // stopped at zero it would be a stopwatch that never ran
    Tools::ToggleStopwatch();
    CHECK((page() == Names{L"Resume stopwatch", L"Clear stopwatch"}));
    Tools::ClearStopwatch();
    Tools::g_ui.page = Tools::ToolPage::kGrid;

    // Closed, it is about what the pill shows.
    g_store.hits.page.reset();
    CHECK((page() == Names{L"Refresh weather", L"Timer", L"Stopwatch", L"", L"Time format", L"Show seconds", L"Units"}));
    auto publish = [&](bool weatherInPill) {
        settings.weatherInPill = weatherInPill;
        g_publishedSettings = std::make_shared<Settings>(settings);
    };
    publish(false);
    CHECK((page() == Names{L"Timer", L"Stopwatch", L"", L"Time format", L"Show seconds"}));
    // They open the island on their pages, and it waits for the pointer.
    for (const auto& [at, toolPage] : {std::pair{0, Tools::ToolPage::kTimer}, {1, Tools::ToolPage::kStopwatch}}) {
        GoToTab(Tab::Clock);
        ContextMenuItems(*CurrentSettings(), MenuUnder({}, 10, settings))[static_cast<size_t>(at)].run();
        CHECK(CurrentTab(settings) == Tab::Control && Tools::g_ui.page == toolPage);
        CHECK(g_store.view.clickExpanded && g_store.view.openUntil > NowSeconds() + 1.0);
    }
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    g_store.view.openUntil = 0.0;
    g_store.view.clickExpanded = false;
    settings.controlCenter = false;   // then there are no pages to open
    publish(false);
    CHECK((page() == Names{L"Time format", L"Show seconds"}));
    settings.controlCenter = true;

    // It stays about the page it was opened on, also when the island closes behind it.
    publish(true);
    GoToTab(Tab::Toggles);
    ShowPage(settings);
    const MenuBuild opened = MenuUnder({}, 10, settings);
    g_store.hits.page.reset();
    CHECK(opened(settings).size() == 2 && opened(settings)[0].label == L"Output");
    g_store.hits.page = was;
    g_publishedSettings = before;
}

// Paused from the menu, which says until when, and resumed from there.
void AlertsArePausedFromTheMenu() {
    const std::shared_ptr<const Settings> before = g_publishedSettings;
    Settings settings = g_testSettings;
    settings.clockFollowSystem = false, settings.use24HourClock = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const auto pick = [](const wchar_t* label) {
        const MenuItems items = Alerts::PauseItem(*CurrentSettings()).sub;
        const auto it = std::ranges::find(items, label, &MenuItem::label);
        CHECK(it != items.end());
        if (it != items.end()) it->run();
        ApplyEvents();
        PublishState();
    };
    const auto left = [] { return StateStore::app.alerts->pausedUntil - NowSeconds(); };
    CHECK(Alerts::PauseItem(*CurrentSettings()).detail.empty() && Alerts::PauseItem(*CurrentSettings()).sub.front().label == L"For 30 minutes");
    pick(L"For 30 minutes");
    CHECK(std::fabs(left() - 1800.0) < 5.0 && Alerts::PauseItem(*CurrentSettings()).detail.starts_with(L"until ") && Alerts::PauseItem(*CurrentSettings()).sub.front().label == L"Resume alerts");
    pick(L"For 1 hour");   // counted from now, not on top
    CHECK(std::fabs(left() - 3600.0) < 5.0);
    pick(L"Until tomorrow");
    CHECK(left() > 0.0 && left() <= 25.0 * 3600.0 + 1.0 && Alerts::PauseItem(*CurrentSettings()).detail == L"until tomorrow");
    pick(L"Resume alerts");
    CHECK(left() <= 0.0 && Alerts::PauseItem(*CurrentSettings()).detail.empty());
    CHECK(Alerts::PausedNote(UnixFromLocal({.wYear = 2026, .wMonth = 6, .wDay = 3, .wHour = 15, .wMinute = 30}), settings) == L"until 15:30");
    g_publishedSettings = before;
}

// Settings that can be picked from the menu: the choice that counts is ticked and at the right, and a click changes it.
void SettingsCanBePicked() {
    const std::shared_ptr<const Settings> before = g_publishedSettings;
    g_publishedSettings = std::make_shared<Settings>();
    const auto ticked = [](const MenuItem& item) {
        std::wstring all;
        for (const MenuItem& i : item.sub) if (i.checked) all += i.label;
        return all;
    };
    for (const auto item : {SizeItem, PositionItem, TimeFormatItem, ShowSecondsItem, UnitsItem}) {
        for (size_t i = 0; i < item(*CurrentSettings()).sub.size(); ++i) {
            const MenuItem choice = item(*CurrentSettings()).sub[i];
            CHECK(choice.stays && choice.enabled);
            choice.run();
            CHECK(item(*CurrentSettings()).detail == choice.label && ticked(item(*CurrentSettings())) == choice.label);
        }
    }
    CHECK(CurrentSettings()->baseSizeScale == 2.0f && CurrentSettings()->position == Position::BottomRight && CurrentSettings()->use24HourClock);
    CHECK(CurrentSettings()->secondsCollapsed && CurrentSettings()->secondsExpanded && CurrentSettings()->weatherFahrenheit);
    CHECK(CurrentSettings()->own.baseSizeScale == 1.0f && !CurrentSettings()->own.weatherFahrenheit);   // Windhawk's own stay as they are

    // Pages are ticked on and off, down to the last one.
    const auto pages = [] { return ShowPagesItem(kSystemPages, *CurrentSettings(), {0, 1, 2, 3, 4}); };   // no battery here
    CHECK(pages().detail == L"5 of 5" && pages().sub.size() == 5);
    for (const size_t i : {0, 1, 3, 4}) pages().sub[i].run();
    CHECK(pages().detail == L"1 of 5" && ticked(pages()) == L"Memory" && !pages().sub[2].enabled && pages().sub[0].enabled);
    CHECK((CurrentSettings()->systemPages == std::vector<int>{2, 5}));   // the battery stays as it was
    pages().sub[0].run();
    CHECK(pages().detail == L"2 of 5" && pages().sub[2].enabled && (CurrentSettings()->systemPages == std::vector<int>{0, 2, 5}));
    const auto snapshot = CurrentSettings();
    g_publishedSettings = std::make_shared<Settings>();
    CHECK(ProviderFor(Tab::System)->Menu(*snapshot).front().detail ==
          ShowPagesItem(kSystemPages, *snapshot, System::StatsNow()).detail);
    CHECK(ProviderFor(Tab::System)->Menu(*snapshot).front().detail != ProviderFor(Tab::System)->Menu(*CurrentSettings()).front().detail);
    g_publishedSettings = before;
}

void ClickMenu(MenuWindow& menu, int level, int row) {
    const HWND window = FindWindowW(L"DynamicIslet.Menu", nullptr);
    RECT box = {};
    GetWindowRect(window, &box);
    const D2D1_POINT_2F at = menu.menu_.RowBox(menu.menu_.Panels()[static_cast<size_t>(level)], row).Center();
    const LPARAM there = MAKELPARAM(static_cast<int>(at.x) - box.left, static_cast<int>(at.y) - box.top);
    for (const UINT message : {WM_LBUTTONDOWN, WM_LBUTTONUP}) MenuWindow::Proc(window, message, 0, there);
    menu.Frame(NowSeconds());
}

// What was picked shows in the open menu: its tick fades in, the text at the right rolls, and what gave way is gone after that.
void TheMenuShowsWhatWasPicked() {
    static int s_picked;
    s_picked = 0;
    const auto build = [](const Settings&) {
        MenuItem item{.label = L"Size", .detail = s_picked ? L"200%" : L"100%"};
        for (int i = 0; i < 2; ++i) item.sub.push_back(MenuChoice(i ? L"200%" : L"100%", s_picked == i, [i] { s_picked = i; }));
        item.sub[0].enabled = s_picked == 0;
        return MenuItems{item};
    };
    MenuWindow menu;
    if (!menu.Prepare(*g_testRenderer, {200, 200}, g_testSettings, build, {})) {
        std::printf("menu test skipped: no compositor\n");
        ++g_failures;
        return;
    }
    const auto click = [&](int level, int row) { ClickMenu(menu, level, row); };
    click(0, 0);
    CHECK(menu.views_.size() == 2 && menu.views_[1].rows[0].checked && !menu.views_[1].rows[1].checked && menu.views_[1].rows[1].tick);
    click(1, 1);
    CHECK(menu.Open() && s_picked == 1 && menu.views_[1].rows[1].checked && !menu.views_[1].rows[0].checked && !menu.views_[1].rows[0].enabled);
    CHECK(menu.views_[0].rows[0].detail.text == L"200%" && menu.gone_.size() == 1);
    menu.Frame(NowSeconds() + 1.0);
    CHECK(menu.gone_.empty() && menu.Open());
    menu.CloseNow();
}

// The settings change while a menu is made, and again while a submenu is open. All of its rows are from one copy, and a pick brings the newest.
void AMenuIsFromOneCopyOfTheSettings() {
    const std::shared_ptr<const Settings> before = g_publishedSettings;
    const auto publish = [](float size, bool fahrenheit) {
        Settings settings = g_testSettings;
        settings.baseSizeScale = size, settings.weatherFahrenheit = fahrenheit;
        g_publishedSettings = std::make_shared<Settings>(settings);
    };
    publish(1.0f, false);
    static bool s_reload;
    s_reload = true;
    const auto page = [publish](const Settings& settings) {
        MenuItems items{SizeItem(settings)};
        if (std::exchange(s_reload, false)) publish(2.0f, true);
        items.push_back(UnitsItem(settings));
        return items;
    };
    MenuWindow menu;
    const auto opened = CurrentSettings();
    if (!menu.Prepare(*g_testRenderer, {200, 200}, *opened, page, {})) {
        std::printf("menu test skipped: no compositor\n");
        ++g_failures;
        return;
    }
    const auto details = [&] { return menu.views_[0].rows[0].detail.text + L" " + menu.views_[0].rows[1].detail.text; };
    CHECK(details() == L"100% Metric");
    ClickMenu(menu, 0, 0);
    publish(1.5f, true);
    ClickMenu(menu, 1, 2);   // 125%
    CHECK(menu.Open() && menu.views_.size() == 2 && details() == L"125% Imperial");
    menu.CloseNow();
    g_publishedSettings = before;
}

// Windhawk's thread reads the settings again while a Show pages submenu is open, and a page is picked in between. The menu
// keeps its rows, and the pick stays.
void APickDuringAReloadStays() {
    const std::shared_ptr<const Settings> before = g_publishedSettings;
    const float scale = g_screenScale;
    static const HANDLE s_read = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    static const PageList* s_list;
    for (const PageList* list : {&kWeatherPages, &kSystemPages}) {
        s_list = list;
        g_publishedSettings = std::make_shared<Settings>(g_testSettings);
        MenuWindow menu;
        if (!menu.Prepare(*g_testRenderer, {200, 200}, *CurrentSettings(), [](const Settings& settings) { return MenuItems{ShowPagesItem(*s_list, settings, {0, 1, 2})}; }, {})) {
            std::printf("menu test skipped: no compositor\n");
            ++g_failures;
            return;
        }
        ClickMenu(menu, 0, 0);
        g_afterSettingsRead = [] {
            SetEvent(s_read);
            Sleep(100);   // long enough for the pick, if nothing holds it back
        };
        std::thread reload(LoadSettings);
        CHECK(WaitForSingleObject(s_read, 10000) == WAIT_OBJECT_0);
        ClickMenu(menu, 1, 0);   // hides the first page
        reload.join();
        g_afterSettingsRead = nullptr;
        for (int again = 0; again < 2; ++again) {   // and a later reload finds it stored
            menu.Frame(NowSeconds() + 1.0);
            CHECK(menu.Open() && menu.views_.size() == 2 && menu.views_[1].rows.size() == 3);
            CHECK(!menu.views_[1].rows[0].checked && menu.views_[1].rows[1].checked && menu.views_[1].rows[2].checked);
            CHECK((PagesShown(CurrentSettings().get()->*list->pages, {0, 1, 2}) == std::vector<int>{1, 2}));
            LoadSettings();
        }
        menu.CloseNow();
    }
    g_publishedSettings = before;
    g_screenScale = scale;
}

// The graphics can be made anew between two openings. What draws the ticks and arrows must not be from before.
void AMenuDrawsWithNewGraphics() {
    MenuWindow menu;
    const auto build = [](const Settings&) { return MenuItems{MenuChoice(L"Ticked", true, [] {})}; };
    Renderer another;
    CHECK(another.Initialize(g_testWindow));
    for (Renderer* with : {g_testRenderer, &another}) {
        CHECK(menu.Prepare(*with, {200, 200}, g_testSettings, build, {}));
        ComPtr<ID2D1Factory> from;
        if (auto* round = menu.ui_.Round()) round->GetFactory(&from);
        CHECK(from.Get() == static_cast<ID2D1Factory*>(with->d2dFactory_.Get()));
        menu.CloseNow();
    }
}

// Its window is no taller than the screen, and the rows move in it.
void TheWheelScrollsALongMenu() {
    MenuWindow menu;
    const auto build = [](const Settings&) {
        MenuItems items;
        for (int i = 0; i < 90; ++i) items.push_back(i % 10 == 9 ? MenuLine() : MenuChoice(std::format(L"Row {}", i), i == 80, [] {}));
        return items;
    };
    CHECK(menu.Prepare(*g_testRenderer, {200, 200}, g_testSettings, build, {}));
    const HWND window = FindWindowW(L"DynamicIslet.Menu", nullptr);
    const auto panel = [&]() -> const MenuPanel& { return menu.menu_.Panels()[0]; };
    MONITORINFO screen = {sizeof(screen)};
    GetMonitorInfoW(MonitorFromPoint({200, 200}, MONITOR_DEFAULTTONEAREST), &screen);
    CHECK(panel().most > 0.0f && panel().box.top >= screen.rcWork.top && panel().box.bottom <= screen.rcWork.bottom);
    const D2D1_POINT_2F middle = panel().box.Center();
    MenuWindow::Proc(window, WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA), MAKELPARAM(static_cast<int>(middle.x), static_cast<int>(middle.y)));
    CHECK(panel().scroll > 0.0f);
    menu.Frame(NowSeconds());
    CHECK(menu.Open() && menu.views_[0].scroll == panel().scroll);
    menu.CloseNow();
}

// The island goes back on top when another app's window covers it, and its menu has to stay in front of it then.
void TheMenuStaysInFrontOfTheIsland() {
    const HWND before = g_hwnd.exchange(g_testWindow);
    MenuWindow menu;
    if (menu.Prepare(*g_testRenderer, {200, 200}, *CurrentSettings(), [](const Settings& s) { return ContextMenuItems(s, {}); }, {})) {
        const HWND window = FindWindowW(L"DynamicIslet.Menu", nullptr);
        ShowWindow(window, SW_SHOWNA);
        auto inFront = [&] {
            for (HWND w = GetWindow(g_testWindow, GW_HWNDPREV); w; w = GetWindow(w, GW_HWNDPREV)) if (w == window) return true;
            return false;
        };
        RaiseIsland(g_testWindow);
        CHECK(inFront());
        menu.Close();   // and while it fades
        RaiseIsland(g_testWindow);
        CHECK(inFront());
    } else {
        std::printf("menu test skipped: no compositor\n");
        ++g_failures;
    }
    menu.CloseNow();
    ShowWindow(g_testWindow, SW_HIDE);
    g_hwnd = before;
}

// Clicks, hovering, and the menu ask the same function, and it goes by what is drawn, also while the island is on its way or changes size.
// While one page gives way to another, a right click is about the one there is more to see of.
void AMenuIsOfThePageOnTheScreen() {
    Settings settings = g_testSettings;
    settings.controlCenter = true;
    const Settings kept = std::exchange(g_testSettings, settings);
    AppState state;
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, g_testSettings, g_testNow}, false, true);
    const auto shown = [] { return g_store.hits.page ? std::pair(g_store.hits.page->tab, g_store.hits.page->toolPage) : std::pair(Tab::Clock, -1); };
    const auto settle = [&] { for (int i = 0; i < 20; ++i) Draw(state, open, std::nullopt); };
    // Turns from what is shown to `next`, and says how many frames still went by the old one.
    const auto turn = [&](const std::function<void()>& go, std::pair<Tab, int> next) {
        settle();
        const auto old = shown();
        CHECK(old != next);
        go();
        int before = 0;
        bool turned = false;
        for (int i = 0; i < 100; ++i) {
            g_testNow += 0.01;
            g_testRenderer->Render(state, g_testSettings, open, std::nullopt, 0.0f, open.width, open.height, false, false, g_testNow);
            const auto now = shown();
            turned |= now == next;
            CHECK(now == (turned ? next : old));   // it changes once, and to nothing else
            before += !turned;
        }
        CHECK(turned && before >= 2 && before < 60);
    };
    GoToTab(Tab::Clock);
    Tools::g_ui.page = Tools::ToolPage::kTimer;
    turn([] { GoToTab(Tab::Control); }, {Tab::Control, Tools::ToolPage::kTimer});
    turn([] { Tools::g_ui.page = Tools::ToolPage::kGrid; }, {Tab::Control, Tools::ToolPage::kGrid});
    turn([] { Tools::g_ui.page = Tools::ToolPage::kStopwatch; }, {Tab::Control, Tools::ToolPage::kStopwatch});
    turn([] { GoToTab(Tab::Clock); }, {Tab::Clock, 0});
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    settle();
    g_testSettings = kept;
}

void AToolIsTheOneOnTheScreen() {
    using What = Tools::ToolHere::What;
    AppState state;
    Settings large = g_testSettings;
    large.baseSizeScale = 2.0f;
    const auto at = [](int x, const HitRegion& hit = {}) { return Tools::ToolAt(hit, x).what; };
    const Tools::State kept = *StateStore::app.tools;
    Tools::ResetTimer();
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kTimer;
    const PillContext context{*g_testRenderer, state, g_testSettings, g_testNow};
    const Activity open = ActivityForKind(IslandKind::Idle, context, false, true), closed = ActivityForKind(IslandKind::Idle, context);
    // Closed, but as tall as at twice the size: it is still a pill.
    g_testRenderer->scaling_ = DrawnSize{2.0f, 2.0f};
    const Activity twice = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, large, g_testNow});
    Draw(state, twice, std::nullopt);
    CHECK(!g_store.hits.page && at(static_cast<int>(g_pillClientRect.left) + 20) == What::None);
    g_testRenderer->scaling_.reset();
    // On its way open or closed, it is on the page for as long as the page's buttons answer.
    int pages = 0, none = 0;
    for (float height = closed.height; height <= open.height; height += 8.0f) {
        Activity between = open;
        between.height = height;
        Draw(state, between, std::nullopt);
        const bool page = at(static_cast<int>(g_pillClientRect.left) + 20) == What::Timer;
        CHECK(page == !g_store.hits.regions.empty());
        ++(page ? pages : none);
    }
    CHECK(pages > 5 && none > 1);
    // The small pill beside the clock is the timer. The clock is no tool.
    Tools::StartTimer(Tools::ToolMs(60000), L"");
    Draw(state, closed, ActivityForKind(IslandKind::ToolLive, context, true));
    CHECK(at(static_cast<int>(g_pillClientRect.right) - 20) == What::Timer && at(static_cast<int>(g_pillClientRect.left) + 20) == What::None);
    // It stays the timer until the next frame, also when the stopwatch has taken over since.
    const int beside = static_cast<int>(g_pillClientRect.right) - 20;
    Tools::ToggleStopwatch();
    Tools::ResetTimer();
    CHECK(Tools::LiveToolNow(ToolsNow()) == Tools::LiveTool::Stopwatch && at(beside) == What::Timer);
    // Nor does it change before the stopwatch is what can be seen there: 0.1 s is less than half of the way, and 0.2 s is more.
    Draw(state, closed, ActivityForKind(IslandKind::ToolLive, context, true));
    CHECK(at(beside) == What::Timer);
    Draw(state, closed, ActivityForKind(IslandKind::ToolLive, context, true));
    CHECK(at(beside) == What::Stopwatch);
    // Cleared, there is nothing to click while its pill leaves.
    Tools::ToggleStopwatch();
    Tools::ClearStopwatch();
    Draw(state, closed, ActivityForKind(IslandKind::ToolLive, context, true));
    CHECK(at(beside) == What::None);
    // So does the page, when another page or tab was picked since.
    const auto first = [] { return MenuUnder({}, static_cast<int>(g_pillClientRect.left) + 20, g_testSettings)(g_testSettings).front().label; };
    Draw(state, open, std::nullopt);
    CHECK(first() == L"Start timer");
    Tools::g_ui.page = Tools::ToolPage::kReminders;
    CHECK(first() == L"Start timer");
    Tools::g_ui.page = Tools::ToolPage::kTimer;
    GoToTab(Tab::Toggles);
    CHECK(first() == L"Start timer");
    Draw(state, open, std::nullopt);
    CHECK(first() == L"Output");
    GoToTab(Tab::Control);
    // The alert that shows, and not one that came since.
    Tools::Do(Tools::AlertTried{true});
    Draw(state, ActivityForKind(IslandKind::ToolAlert, context), std::nullopt);
    CHECK(at(static_cast<int>(g_pillClientRect.left) + 20) == What::Alert);
    ToolsNow().alertShownAt += 1.0;
    CHECK(at(static_cast<int>(g_pillClientRect.left) + 20) == What::None);
    StateStore::app.tools.Edit() = kept;
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    Draw(state, closed, std::nullopt);
}
