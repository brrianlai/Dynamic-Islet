// Getting around with the keyboard.
void TheOpenShortcutFollowsKeyboardHandoff() {
    auto& view = g_store.view;
    const auto shortcut = [] { OverlayWndProc(g_testWindow, WM_HOTKEY, ID_OPEN_HOTKEY, 0); };
    const auto lostTo = [](HWND window) { OverlayWndProc(g_testWindow, WM_KILLFOCUS, reinterpret_cast<WPARAM>(window), 0); };
    const HWND before = g_hwnd.exchange(nullptr);
    const auto kinds = g_onIsland.kinds;
    g_onIsland.kinds = {IslandKind::Idle};
    const bool wasClosed = std::exchange(Tools::g_ui.holdClosed, true);
    shortcut();   // the island cannot acquire focus without a window
    CHECK(!view.shortcutExpanded && !g_store.keys.browsing && Tools::g_ui.holdClosed);

    g_hwnd = g_testWindow;
    const bool pretended = std::exchange(IslandKeys::pretend, true);
    view.screenOff = true;
    shortcut();
    CHECK(!view.shortcutExpanded && !IslandKeys::active);
    view.screenOff = false;
    shortcut();
    CHECK(view.shortcutExpanded && IslandKeys::active && g_store.keys.browsing && !Tools::g_ui.holdClosed);
    view.clickExpanded = true;
    shortcut();
    CHECK(!view.shortcutExpanded && !view.clickExpanded && !IslandKeys::active && !g_store.keys.browsing);

    shortcut();
    g_pointerInput.Down(g_testWindow, 1, 1);
    CHECK(!view.shortcutExpanded && view.clickExpanded && !IslandKeys::active && !g_store.keys.browsing);
    ReleaseCapture();
    g_pointerInput.Lost();
    view.clickExpanded = false;

    shortcut();
    g_menu.Show(*g_testRenderer, {200, 200}, *CurrentSettings(), [](const Settings& s) { return ContextMenuItems(s, {}); }, {});
    const HWND menu = FindWindowW(L"DynamicIslet.Menu", nullptr);
    CHECK(g_menu.OwnsFocus(menu));
    lostTo(menu);
    CHECK(view.shortcutExpanded && !IslandKeys::active && !g_store.keys.browsing);
    shortcut();   // ignored while a menu uses the keyboard
    CHECK(view.shortcutExpanded && !IslandKeys::active);
    g_menu.CloseNow(MenuWindow::Keyboard::GiveBack);   // as when the island is hidden
    CHECK(!view.shortcutExpanded && !IslandKeys::active && !g_store.keys.browsing);

    shortcut();
    lostTo(nullptr);
    CHECK(!view.shortcutExpanded && !IslandKeys::active && !g_store.keys.browsing);
    shortcut();   // external focus loss closed it, so the next shortcut opens it again
    CHECK(view.shortcutExpanded && IslandKeys::active && g_store.keys.browsing);
    g_menu.Show(*g_testRenderer, {200, 200}, *CurrentSettings(), [](const Settings& s) { return ContextMenuItems(s, {}); }, {});
    const HWND anotherMenu = FindWindowW(L"DynamicIslet.Menu", nullptr);
    CHECK(g_menu.OwnsFocus(anotherMenu));
    lostTo(anotherMenu);
    CHECK(view.shortcutExpanded && !IslandKeys::active);
    SendMessageW(anotherMenu, WM_ACTIVATE, WA_INACTIVE, 0);
    CHECK(!view.shortcutExpanded && !IslandKeys::active && !g_store.keys.browsing);
    g_menu.CloseNow(MenuWindow::Keyboard::GiveBack);
    shortcut();
    CHECK(view.shortcutExpanded && IslandKeys::active);
    shortcut();
    CHECK(!view.shortcutExpanded && !IslandKeys::active && Tools::g_ui.holdClosed);
    IslandKeys::pretend = pretended;
    Tools::g_ui.holdClosed = wasClosed;
    g_onIsland.kinds = kinds;
    g_hwnd = before;
}
// Windows can keep the keyboard with the app in front. The island then stays open until another app comes there.
void WithoutTheKeyboardTheOpenShortcutEndsWithTheApp() {
    auto& view = g_store.view;
    const auto shortcut = [] { OverlayWndProc(g_testWindow, WM_HOTKEY, ID_OPEN_HOTKEY, 0); };
    const auto window = [] { return CreateWindowExW(WS_EX_NOACTIVATE, L"IslandTest", L"", WS_POPUP | WS_VISIBLE, 0, 0, 40, 40, nullptr, nullptr, nullptr, nullptr); };
    const auto look = [](HWND front) { g_pretendFront = front, RefreshForegroundSuppression(g_testWindow); };
    const HWND first = window(), second = window(), before = g_hwnd.exchange(g_testWindow);
    const auto kinds = std::exchange(g_onIsland.kinds, {IslandKind::Idle});
    const bool wasClosed = Tools::g_ui.holdClosed;
    look(first);
    const auto open = [&] {
        shortcut();
        look(g_pretendFront);
        CHECK(view.shortcutExpanded && !IslandKeys::active);
    };
    open();
    look(second);
    CHECK(!view.shortcutExpanded);
    look(first);
    CHECK(!view.shortcutExpanded);   // coming back to the first one doesn't open it again

    open();
    shortcut();   // and as always
    CHECK(!view.shortcutExpanded);
    open();
    g_pointerInput.Down(g_testWindow, 1, 1);
    CHECK(!view.shortcutExpanded && view.clickExpanded);
    ReleaseCapture();
    g_pointerInput.Lost();
    view.clickExpanded = false;

    // The island's own menu is no other app. What comes to the front afterward is.
    open();
    g_menu.Show(*g_testRenderer, {200, 200}, *CurrentSettings(), [](const Settings& s) { return ContextMenuItems(s, {}); }, {});
    look(FindWindowW(L"DynamicIslet.Menu", nullptr));
    CHECK(view.shortcutExpanded);
    g_menu.CloseNow();
    look(first);
    CHECK(view.shortcutExpanded);
    look(second);
    CHECK(!view.shortcutExpanded);

    // Once it has the keyboard, only losing that ends it.
    const bool pretended = std::exchange(IslandKeys::pretend, true);
    shortcut();
    look(first);
    CHECK(view.shortcutExpanded && IslandKeys::active);
    IslandKeys::Release();
    CHECK(!view.shortcutExpanded);
    IslandKeys::pretend = pretended;
    g_pretendFront = nullptr;
    DestroyWindow(first), DestroyWindow(second);
    Tools::g_ui.holdClosed = wasClosed;
    g_onIsland.kinds = kinds;
    g_hwnd = before;
}
// Browsers make their full-screen window a pixel shorter while the island has the keyboard. That is only allowed for one that
// has covered the screen, not for one that is on the list.
void OnlyOneThatCoveredTheScreenMayBeAPixelShorter() {
    const int wide = GetSystemMetrics(SM_CXSCREEN), high = GetSystemMetrics(SM_CYSCREEN);
    const HWND app = CreateWindowExW(WS_EX_NOACTIVATE, L"IslandTest", L"", WS_POPUP | WS_VISIBLE, 0, 0, wide, high - 1, nullptr, nullptr, nullptr, nullptr);
    auto& view = g_store.view;
    const auto kept = g_publishedSettings;
    const auto covers = [&] { return RefreshForegroundSuppression(g_testWindow), view.front.load().covers; };
    g_pretendFront = app;
    CHECK(!covers());
    UpdateForegroundSuppression(view, app, {.listed = true, .autoHide = true});
    CHECK(!covers());
    MoveWindow(app, 0, 0, wide, high, FALSE);
    CHECK(covers() && view.MakesWay());
    MoveWindow(app, 0, 0, wide, high - 1, FALSE);
    CHECK(covers());
    Settings settings = *kept;
    settings.autoHideFullscreen = false;   // it covers the screen all the same
    g_publishedSettings = std::make_shared<Settings>(settings);
    CHECK(covers() && !view.MakesWay() && !OutOfSight());
    g_publishedSettings = kept;
    g_pretendFront = nullptr;
    DestroyWindow(app);
    RefreshForegroundSuppression(g_testWindow);
}
// The shortcut and the wheel work wherever the island can be seen: over a full-screen app, that is pinned open or brought up.
void TheOpenShortcutWorksOverAFullScreenApp() {
    auto& view = g_store.view;
    const auto shortcut = [] { OverlayWndProc(g_testWindow, WM_HOTKEY, ID_OPEN_HOTKEY, 0); };
    const HWND game = CreateWindowExW(WS_EX_NOACTIVATE, L"IslandTest", L"", WS_POPUP | WS_VISIBLE, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
                                      nullptr, nullptr, nullptr, nullptr);
    const HWND before = g_hwnd.exchange(g_testWindow);
    const auto kinds = std::exchange(g_onIsland.kinds, {IslandKind::Idle});
    const bool wasClosed = Tools::g_ui.holdClosed, pretended = std::exchange(IslandKeys::pretend, true);
    g_pretendFront = game;
    RefreshForegroundSuppression(g_testWindow);
    CHECK(view.MakesWay());
    for (const auto& [pinned, revealed] : {std::pair{false, false}, {true, false}, {false, true}}) {
        view.pinnedExpanded = pinned, view.fullscreenOverrideVisible = revealed;
        shortcut();
        CHECK(view.shortcutExpanded == (pinned || revealed));
        IslandKeys::Release();
    }
    view.pinnedExpanded = view.fullscreenOverrideVisible = false;
    g_pretendFront = nullptr;
    DestroyWindow(game);
    RefreshForegroundSuppression(g_testWindow);
    IslandKeys::pretend = pretended;
    Tools::g_ui.holdClosed = wasClosed;
    g_onIsland.kinds = kinds;
    g_hwnd = before;
}
// After a click on the island, Tab goes through all that can be clicked, row by row, and Enter does what a click does.
void TabGoesThroughTheButtons() {
    AppState state;
    Settings settings = g_testSettings;
    settings.quickToggles = settings.systemTab = settings.controlCenter = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
    const auto draw = [&] { Draw(state, open, std::nullopt); g_testNow += 0.7; Draw(state, open, std::nullopt); };
    const auto key = [](WPARAM k) { OverlayWndProc(g_testWindow, WM_KEYDOWN, k, 0); };
    const auto on = [] { return g_store.keys.on.Value(); };
    g_store.view.open = true;
    g_onIsland.kinds = {IslandKind::Idle};
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    Tools::ResetTimer(), Tools::ClearStopwatch();
    draw();
    key(VK_TAB);
    CHECK(on().kind == HitKind::None);   // the keyboard isn't the island's yet
    IslandKeys::active = true;
    g_store.keys.browsing = true;
    using namespace Tools::ToolHit;
    std::vector<int> seen;
    for (int i = 0; i < 8; ++i) key(VK_TAB), seen.push_back(on().index);
    CHECK((seen == std::vector<int>{kTimer, kStopwatch, kScreenshot, kCalculator, kReminders, kReminderNew, kTimer, kStopwatch}));   // and round again
    g_store.keys.on = Spot{HitKind::Tool, kReminders};
    key(VK_UP);
    CHECK(on().index == kStopwatch || on().index == kScreenshot);   // the nearest above
    // In, and out again. What has gone is not where the keys are.
    StepKeyFocus(1);
    g_store.keys.on = Spot{HitKind::Tool, kTimer};
    draw();
    CHECK(g_testRenderer->lightShown_ > 0.9f && std::fabs((g_testRenderer->light_[2] - g_testRenderer->light_[0]) / (g_testRenderer->light_[3] - g_testRenderer->light_[1]) - 1.0f) < 0.1f);   // around the square
    key(VK_RETURN);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kTimer);
    Draw(state, open, std::nullopt);
    CHECK(g_testRenderer->lightShown_ > 0.05f && g_testRenderer->lightShown_ < 0.95f && g_testRenderer->lightOut_ < 0.0f);   // smaller as it goes
    for (int i = 0; i < 4; ++i) draw();
    CHECK(g_testRenderer->lightShown_ < 0.05f);
    key(VK_TAB);
    CHECK(Tools::g_form.focus == kFieldSeconds);   // the numbers have the keys
    const Tools::ToolMs before = ToolsNow().timer.duration;
    key(VK_UP);
    CHECK(ToolsNow().timer.duration == before + std::chrono::seconds(1));
    key(VK_ESCAPE);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kGrid && g_store.keys.browsing);
    // The other tabs, and a slider.
    key(VK_NEXT);
    CHECK(CurrentTab(settings) != Tab::Control && on().kind == HitKind::None);
    GoToTab(Tab::Toggles);
    state.devices.Edit().wifi.reported = 1, state.devices.Edit().bluetooth.reported = -1;   // it has no Bluetooth
    draw();
    seen.clear();
    using namespace Devices::ToggleHit;
    for (int i = 0; i < 3; ++i) key(VK_TAB), seen.push_back(on().index);
    CHECK((seen == std::vector<int>{kWifi, kBrightness, kSound}));
    state.devices.Edit().bluetooth.reported = 1, state.audio.Edit().micMuted = {.reported = 0};
    draw();
    g_store.keys.on = Spot{};
    seen.clear();
    for (int i = 0; i < 7; ++i) key(VK_TAB), seen.push_back(on().index);   // down the one card, and then the other two
    CHECK((seen == std::vector<int>{kWifi, kBluetooth, kMic, kMicMute, kBrightness, kSound, Devices::ToggleHit::kVolume}));
    state.audio.Edit() = {};
    StateStore::app.audio.Edit().level.reported = 0.5f;
    PublishState();
    g_store.keys.on = Spot{HitKind::Toggle, Devices::ToggleHit::kVolume};
    key(VK_UP);
    CHECK(std::fabs(CurrentState()->audio->level.Shown() - 0.55f) < 0.001f);
    g_store.keys.on = Spot{HitKind::Transport, kSpeaker};
    key(VK_DOWN);
    CHECK(std::fabs(CurrentState()->audio->level.Shown() - 0.50f) < 0.001f);
    // A form has an order of its own, and gives the keys back to the page.
    GoToTab(Tab::Control);
    Tools::OpenEditor(0);
    key(VK_TAB);
    CHECK(Tools::g_form.focus == kChipDate);
    key(VK_TAB);
    CHECK(Tools::g_form.focus == kChipTime);
    Tools::OpenWhen(false);
    key(VK_ESCAPE);
    CHECK(Tools::OnEditor() && IslandKeys::active && g_store.keys.browsing);
    if (!ToolsNow().reminders.empty()) key(VK_ESCAPE);   // the list stays
    key(VK_ESCAPE), key(VK_ESCAPE);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kGrid && !IslandKeys::active && !g_store.keys.browsing);   // the last one hands them back
    // A click is the pointer's turn again.
    IslandKeys::active = g_store.keys.browsing = true;
    draw();
    CHECK(Click(kTimer) && !g_store.keys.browsing && g_store.keys.ready);
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    IslandKeys::Release();
    g_store.view.open = false;
    StateStore::app.audio.Edit() = {};
    PublishState();
    g_publishedSettings = std::make_shared<Settings>(g_testSettings);
}
// With the keys, Enter on the player's speaker opens the slider, which Tab then goes to, and Enter once more mutes. Only going past it
// leaves the buttons in sight, and none of them is skipped after the slider.
void EnterOpensTheVolumeSlider() {
    AppState& app = StateStore::app;
    app.media.Edit() = {.available = true, .title = L"Song", .artist = L"Someone", .endTicks = 2000000000, .positionTicks = 200000000};
    app.media.Edit().shuffleSupported = app.media.Edit().repeatSupported = true;
    app.audio.Edit() = {};
    app.audio.Edit().level.reported = 0.5f;
    PublishState();
    g_store.tabs.mediaViewActive = g_store.view.open = true;
    GoToTab(Tab::Media);
    const Activity open = ActivityForKind(IslandKind::Media, {*g_testRenderer, app, g_testSettings, g_testNow}, false, true);
    const auto draw = [&](int frames) { for (int i = 0; i < frames; ++i) Draw(app, open, std::nullopt); };
    const auto key = [&](WPARAM k) { OverlayWndProc(g_testWindow, WM_KEYDOWN, k, 0), OverlayWndProc(g_testWindow, WM_KEYUP, k, 0), draw(30); };
    const auto on = [](HitKind kind, int index) { return g_store.keys.on == Spot{kind, index}; };
    const auto slider = [] { return RegionOf(g_store.hits.regions, {HitKind::Volume, 0}) != nullptr; };
    const auto muted = [] { return CurrentState()->audio->muted.Shown(); };
    const int first = static_cast<int>(Media::Button::Shuffle), play = static_cast<int>(Media::Button::PlayPause);
    IslandKeys::active = g_store.keys.browsing = true;
    g_store.keys.on = Spot{HitKind::Transport, kSpeaker};
    draw(60);
    CHECK(!slider());
    key(VK_TAB);
    CHECK(on(HitKind::Transport, first) && !slider());
    g_store.keys.on = Spot{HitKind::Transport, kSpeaker};
    key(VK_RETURN);
    CHECK(slider() && !muted());
    draw(200);
    CHECK(slider());                     // for as long as the keys are there
    const HitRegion* under = RegionOf(g_store.hits.regions, {HitKind::Transport, play});
    CHECK(under && under->outOfSight);   // the pointer can't click what the slider covers
    key(VK_RETURN);
    CHECK(slider() && muted());
    key(VK_RETURN);
    CHECK(!muted());
    key(VK_TAB);
    CHECK(on(HitKind::Volume, 0) && slider());
    key(VK_RIGHT);
    CHECK(std::fabs(CurrentState()->audio->level.Shown() - 0.55f) < 0.001f);
    OverlayWndProc(g_testWindow, WM_KEYDOWN, VK_TAB, 0), OverlayWndProc(g_testWindow, WM_KEYUP, VK_TAB, 0);
    draw(20);
    CHECK(on(HitKind::Transport, first) && !slider());
    const HitRegion* back = RegionOf(g_store.hits.regions, {HitKind::Transport, play});
    CHECK(back && !back->outOfSight);
    g_store.keys.on = Spot{HitKind::Transport, kSpeaker};
    draw(30);
    CHECK(!slider());                    // it was closed for good
    IslandKeys::Release();
    g_store.keys.on = Spot{};
    app.media.Edit() = {}, app.audio.Edit() = {};
    PublishState();
    draw(60);
    g_store.tabs.mediaViewActive = g_store.view.open = false;
}
// Every reminder and then its circle, also those that the list has yet to scroll to, and the same again the next time round.
void TabGoesThroughTheReminders() {
    AppState state;
    Settings settings = g_testSettings;
    settings.controlCenter = true;
    g_publishedSettings = std::make_shared<Settings>(settings);
    const std::vector<Tools::Reminder> kept = ToolsNow().reminders;
    ToolsNow().reminders.clear();
    for (int i = 0; i < 5; ++i) ToolsNow().reminders.push_back({i + 1, UnixNowSeconds() + 86400 * (i + 1), L"One"});
    state.tools = StateStore::app.tools;
    const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
    const auto draw = [&] { for (int i = 0; i < 40; ++i) g_testNow += 0.02, Draw(state, open, std::nullopt); };
    const auto step = [&](WPARAM k) {
        OverlayWndProc(g_testWindow, WM_KEYDOWN, k, 0);
        draw();
        return g_store.keys.on.Value().index;
    };
    using namespace Tools::ToolHit;
    g_store.view.open = true;
    g_onIsland.kinds = {IslandKind::Idle};
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kReminders;
    Tools::g_ui.reminderScroll = {};
    draw();
    IslandKeys::active = g_store.keys.browsing = true;
    g_store.keys.on = Spot{};
    std::vector<int> all = {kBack, kReminderNew};
    for (int i = 0; i < 5; ++i) all.push_back(kReminderFirst + i), all.push_back(kReminderTick + i);
    for (int round = 0; round < 3; ++round) {
        for (const int id : all) {
            CHECK(step(VK_TAB) == id);
            const HitRegion* at = RegionOf(g_store.hits.regions, g_store.keys.on);
            CHECK(at && !at->outOfSight);
            if (id >= kReminderFirst && id < kReminderTick) CHECK(at && std::fabs((at->b - at->t) / SizeScale(settings) - 36.0f) < 1.5f);   // all of it
        }
    }
    // And back again.
    g_store.keys.on = Spot{HitKind::Tool, kBack};
    StepKeyFocus(-1);
    CHECK(g_store.keys.on.Value().index == kReminderTick + 4);
    // It fills up while they are on the button: that takes no click, and Tab goes past it. With room again, it is back.
    const std::vector<Tools::Reminder> few = ToolsNow().reminders;
    g_store.keys.on = Spot{HitKind::Tool, kReminderNew};
    while (!ToolsNow().Full()) ToolsNow().reminders.push_back({100 + static_cast<int64_t>(ToolsNow().reminders.size()), UnixNowSeconds() + 86400 * 9, L"More"});
    draw();
    CHECK(!RegionOf(g_store.hits.regions, Spot{HitKind::Tool, kReminderNew}));
    step(VK_RETURN);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kReminders);
    g_store.keys.on = Spot{HitKind::Tool, kBack};
    CHECK(step(VK_TAB) == kReminderFirst);
    ToolsNow().reminders = few;
    draw();
    CHECK(RegionOf(g_store.hits.regions, Spot{HitKind::Tool, kReminderNew}));
    // Beside the calendar, it is the same.
    GoToTab(Tab::Calendar);
    draw();
    g_store.keys.on = Spot{};
    step(VK_TAB), step(VK_TAB);   // the arrows of the month come first
    for (int i = 0; i < 3; ++i) CHECK(step(VK_TAB) == kUpcoming + i && step(VK_TAB) == kReminderTick + i);
    IslandKeys::active = g_store.keys.browsing = false;
    g_store.keys.on = Spot{};
    g_store.view.open = false;
    Tools::g_ui.page = Tools::ToolPage::kGrid;
    Tools::g_ui.reminderScroll = {};
    ToolsNow().reminders = kept;
    g_publishedSettings = std::make_shared<Settings>(g_testSettings);
}
// A timer goes off over a form that is being typed in. The letters still go there, but nothing that is out of sight is
// saved or closed.
void TypingGoesOnUnderAnAlert() {
    ToolsNow().reminders = {{.id = 1, .dueUnix = UnixNowSeconds() + 90000, .message = L"Old"}};
    Tools::OpenEditor(0);
    IslandKeys::active = true;
    const auto key = [](UINT msg, WPARAM k) { OverlayWndProc(g_testWindow, msg, k, 0); };
    for (const wchar_t c : {L'C', L'a'}) key(WM_CHAR, c);
    g_onIsland.kinds = {IslandKind::ToolAlert};
    const size_t reminders = ToolsNow().reminders.size();
    for (const wchar_t c : {L'l', L'l', L'x'}) key(WM_CHAR, c);
    for (const WPARAM k : {VK_BACK, VK_RETURN, VK_ESCAPE, VK_TAB}) key(WM_KEYDOWN, k);
    CHECK(Tools::g_editor.name.text == L"Call" && Tools::OnEditor() && ToolsNow().reminders.size() == reminders);
    CHECK(Tools::g_form.focus == Tools::ToolHit::kFieldName);
    key(WM_SYSKEYDOWN, VK_F4);
    Tools::OpenWhen(true);
    const int minute = Tools::g_form.MinuteOfDay();
    for (int i = 0; i < 3; ++i) OverlayWndProc(g_testWindow, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), 0);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kWhen && Tools::g_form.MinuteOfDay() == minute);
    g_onIsland.kinds = {IslandKind::Idle};
    key(WM_KEYDOWN, VK_ESCAPE);
    CHECK(Tools::OnEditor() && Tools::g_editor.name.text == L"Call");
    key(WM_KEYDOWN, VK_ESCAPE);
    CHECK(Tools::g_ui.page == Tools::ToolPage::kReminders && !Tools::OnEditor());
    IslandKeys::active = false;
    ToolsNow().reminders.clear();
}
