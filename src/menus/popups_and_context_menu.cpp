void ShowAudioOutputPopup(POINT at, std::function<void()> closed) {
    OpenMenu(at, [] { return Devices::DeviceItems(false); }, std::move(closed));
}

void ShowMediaSourcePopup(POINT at) { OpenMenu(at, Media::MediaSourceItems); }

// Looks in the module's folder, and then in each one above it. Empty if it isn't there.
std::wstring WindhawkAbove(HMODULE module) {
    wchar_t path[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(module, path, ARRAYSIZE(path));
    if (length == 0 || length == ARRAYSIZE(path)) return {};
    std::wstring folder(path, length);
    for (size_t slash; (slash = folder.rfind(L'\\')) != folder.npos;) {
        folder.resize(slash);
        std::wstring windhawk = folder + L"\\windhawk.exe";
        if (GetFileAttributesW(windhawk.c_str()) != INVALID_FILE_ATTRIBUTES) return windhawk;
    }
    return {};
}
void OpenWindhawk() {
    // Beside our own host executable (Windhawk 2 runs tool mods in a separate windhawk-mod.exe next to it), or else above
    // the engine's DLL.
    std::wstring windhawk = WindhawkAbove(nullptr);
    if (const HMODULE engine = GetModuleHandleW(L"windhawk.dll"); windhawk.empty() && engine) windhawk = WindhawkAbove(engine);
    if (windhawk.empty()) {
        Wh_Log(L"Could not find windhawk.exe.");
        return;
    }
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", windhawk.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32) {
        Wh_Log(L"Failed to open Windhawk settings (%s).", windhawk.c_str());
    }
}

// On the island, or waiting for it to close.
bool AnAlertIsUp(const Settings& settings) {
    const auto state = CurrentState();
    const double now = NowSeconds();
    const auto& all = ActivityProviders();
    return std::ranges::any_of(all, [&](const ActivityProvider* a) { return a->Passing() && a->Active(*state, settings, now); });
}

// Asked for once, as a menu opens, so its rows stay as they are.
struct NamedScreen { std::wstring id, name; };
std::vector<NamedScreen> NamedScreens() {
    const std::vector<HMONITOR> screens = Screens();
    if (screens.size() < 2) return {};
    const std::map<std::wstring, std::wstring> names = ScreenNames();
    std::vector<NamedScreen> named;
    for (HMONITOR screen : screens) {
        const std::wstring id = ScreenId(screen);
        const auto name = names.find(ToLowerCopy(id));
        named.push_back({id, name == names.end() ? L"" : name->second});
    }
    return named;
}
MenuItem ShowOnItem(const std::vector<NamedScreen>& screens) {
    const auto settings = CurrentSettings();
    const bool follows = ShowOn::FollowsPointer(*settings);
    int place = -1;   // of the chosen one. An unplugged one has none: the island is on the primary one then
    for (int i = 0; i < static_cast<int>(screens.size()); ++i) {
        if (settings->showOn.empty() ? settings->targetMonitor == i + 1 : EqualsNoCase(settings->showOn, screens[static_cast<size_t>(i)].id)) place = i;
    }
    const auto pick = [](const std::wstring& what) { return [what] { PickShowOn(what); }; };
    MenuItems items = {MenuChoice(L"Primary monitor", !follows && place < 0, pick(ShowOn::kPrimary)),
                       MenuChoice(L"Follow the mouse", follows, pick(ShowOn::kPointer)), MenuLine()};
    for (int i = 0; i < static_cast<int>(screens.size()); ++i) {
        const auto& [id, name] = screens[static_cast<size_t>(i)];
        const std::wstring number = std::format(L"Display {}", i + 1);
        MenuItem item = MenuChoice(name.empty() ? number : name, place == i, pick(id));
        if (!name.empty()) item.detail = number;
        item.enabled = !id.empty();
        items.push_back(std::move(item));
    }
    const std::wstring now = std::ranges::find_if(items, &MenuItem::checked)->label;
    return {.label = L"Show on", .detail = now, .sub = std::move(items)};
}

// @testing
MenuItems TestAlertItems();   // in test_menu.cpp
MenuItems PretendBatteryItems();
MenuItems AnimationSpeedItems();
MenuItem EnterIdleItem();
// @end testing

// What `page` has, then what is there everywhere. `alert`: there is one to dismiss. `screens`: to choose from.
MenuItems ContextMenuItems(const std::function<MenuItems()>& page, bool alert = false, const std::vector<NamedScreen>& screens = {}) {
    MenuItems items;
    if (page) items = page();
    if (!items.empty()) items.push_back(MenuLine());
    items.push_back(MenuChoice(L"Keep expanded", g_store.view.pinnedExpanded.load(), [] {
        const bool pinned = !g_store.view.pinnedExpanded.load();
        g_store.view.pinnedExpanded.store(pinned);
        Wh_SetIntValue(kPinnedKey, pinned ? 1 : 0);
    }));
    if (g_hotkeyRegistered) {   // without the shortcut there would be no way back
        items.push_back({.label = g_store.view.manuallyHidden ? L"Show island" : L"Hide island", .run = [] {
            if (g_hotkeyRegistered) g_store.view.manuallyHidden = !g_store.view.manuallyHidden;
        }});
    }
    items.push_back(Alerts::PauseItem());
    if (screens.size() > 1) items.push_back(ShowOnItem(screens));
    if (alert) {
        items.push_back({.label = L"Dismiss alert", .run = [] {
            PostEvent(Alerts::AlertsDismissed{});
            g_store.view.clickExpanded = false;
        }});
    }
    items.push_back(MenuLine());
    // @testing
    items.push_back({.label = L"Test alerts", .sub = TestAlertItems()});
    items.push_back({.label = L"Pretend battery", .sub = PretendBatteryItems()});
    items.push_back({.label = L"Animation speed", .sub = AnimationSpeedItems()});
    items.push_back(EnterIdleItem());
    // @end testing
    items.push_back({.label = L"Appearance", .sub = {SizeItem(), PositionItem(), BorderItem()}});
    items.push_back({.label = L"Windhawk settings", .run = OpenWindhawk});
    return items;
}
void ShowContextMenu(POINT at, std::function<MenuItems()> page) {
    // Settled when the menu opens: an alert that ends meanwhile must not change its rows.
    const bool alert = AnAlertIsUp(*CurrentSettings());
    OpenMenu(at, [page = std::move(page), alert, screens = NamedScreens()] { return ContextMenuItems(page, alert, screens); });
}
