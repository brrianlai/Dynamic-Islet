// Menu contents
void ShowAudioOutputPopup(POINT at, std::function<void()> closed) {
    OpenMenu(at, [] { return Devices::DeviceItems(false); }, std::move(closed));
}

void ShowMediaSourcePopup(POINT at) { OpenMenu(at, Media::MediaSourceItems); }

void OpenWindhawk() {
    // Launch the Windhawk UI: windhawk.exe, found beside our own host executable
    // (Windhawk 2 runs tool mods in a separate windhawk-mod.exe next to it).
    wchar_t windhawkPath[MAX_PATH] = {};
    const DWORD pathLen =
        GetModuleFileNameW(nullptr, windhawkPath, ARRAYSIZE(windhawkPath));
    if (pathLen == 0 || pathLen >= ARRAYSIZE(windhawkPath)) {
        Wh_Log(L"Could not resolve the Windhawk directory (GetModuleFileNameW: %lu).",
               pathLen);
        return;
    }

    wchar_t* lastSlash = wcsrchr(windhawkPath, L'\\');
    if (!lastSlash) {
        Wh_Log(L"Unexpected module path with no directory separator.");
        return;
    }
    *(lastSlash + 1) = L'\0';  // keep the trailing slash

    if (wcscat_s(windhawkPath, ARRAYSIZE(windhawkPath), L"windhawk.exe") != 0) {
        Wh_Log(L"Windhawk directory path is too long to append the executable name.");
        return;
    }
    if (GetFileAttributesW(windhawkPath) == INVALID_FILE_ATTRIBUTES) {
        // Not beside the host: walk up from the engine DLL to the folder holding windhawk.exe.
        windhawkPath[0] = L'\0';
        wchar_t engine[MAX_PATH] = {};
        HMODULE engineModule = GetModuleHandleW(L"windhawk.dll");
        const DWORD engineLen = engineModule ? GetModuleFileNameW(engineModule, engine, ARRAYSIZE(engine)) : 0;
        if (engineLen > 0 && engineLen < ARRAYSIZE(engine)) {
            std::wstring dir(engine, engineLen);
            for (int up = 0; up < 5 && windhawkPath[0] == L'\0'; ++up) {
                const size_t slash = dir.rfind(L'\\');
                if (slash == std::wstring::npos || slash < 3) break;
                dir.resize(slash);
                const std::wstring candidate = dir + L"\\windhawk.exe";
                if (candidate.size() < MAX_PATH && GetFileAttributesW(candidate.c_str()) != INVALID_FILE_ATTRIBUTES) {
                    wcscpy_s(windhawkPath, candidate.c_str());
                }
            }
        }
        if (windhawkPath[0] == L'\0') {
            Wh_Log(L"Could not find windhawk.exe.");
            return;
        }
    }

    HINSTANCE result = ShellExecuteW(nullptr, L"open",
                                     windhawkPath,
                                     nullptr,
                                     nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(result) <= 32) {
        Wh_Log(L"Failed to open Windhawk settings (%s).", windhawkPath);
    }
}

// The clock's part. With no player to right-click, this is the way back from a chosen source that isn't there.
MenuItems ClockMenuItems() {
    if (Media::GetPreferredMediaSource().empty() && CurrentState()->mediaSources->empty()) return {};
    return {{.label = L"Media source", .sub = Media::MediaSourceItems()}};
}

// An alert that goes by itself is on the island, or waiting for it to close.
bool AnAlertIsUp(const Settings& settings) {
    const auto state = CurrentState();
    const double now = NowSeconds();
    const auto& all = ActivityProviders();
    return std::any_of(all.begin(), all.end(), [&](const ActivityProvider* a) { return a->Passing() && a->Active(*state, settings, now); });
}

// The screens the island can be on, by name. They are asked for once, as a menu opens, so its rows stay as they are.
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
    MenuItems items = {{.label = L"Primary monitor", .run = pick(ShowOn::kPrimary), .checked = !follows && place < 0},
                       {.label = L"Follow the mouse", .run = pick(ShowOn::kPointer), .checked = follows}, MenuLine()};
    for (int i = 0; i < static_cast<int>(screens.size()); ++i) {
        const auto& [id, name] = screens[static_cast<size_t>(i)];
        const std::wstring number = std::format(L"Display {}", i + 1);
        items.push_back({.label = name.empty() ? number : name, .detail = name.empty() ? L"" : number, .run = pick(id), .checked = place == i, .enabled = !id.empty()});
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

// The whole menu: what `page` has, then what is there everywhere. `alert`: there is one to dismiss. `screens`: to choose from.
MenuItems ContextMenuItems(const std::function<MenuItems()>& page, bool alert = false, const std::vector<NamedScreen>& screens = {}) {
    MenuItems items;
    if (page) items = page();
    if (!items.empty()) items.push_back(MenuLine());
    items.push_back({.label = L"Keep expanded", .run = [] {
        const bool pinned = !g_store.view.pinnedExpanded.load();
        g_store.view.pinnedExpanded.store(pinned);
        Wh_SetIntValue(kPinnedKey, pinned ? 1 : 0);
    }, .checked = g_store.view.pinnedExpanded.load()});
    if (g_hotkeyRegistered) {   // without the shortcut there would be no way back
        items.push_back({.label = g_store.view.manuallyHidden ? L"Show island" : L"Hide island", .run = [] {
            if (g_hotkeyRegistered) g_store.view.manuallyHidden = !g_store.view.manuallyHidden;
        }});
    }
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
    items.push_back({.label = L"Windhawk settings", .run = OpenWindhawk});
    return items;
}
void ShowContextMenu(POINT at, std::function<MenuItems()> page) {
    // Settled when the menu opens: an alert that ends meanwhile must not change its rows.
    const bool alert = AnAlertIsUp(*CurrentSettings());
    OpenMenu(at, [page = std::move(page), alert, screens = NamedScreens()] { return ContextMenuItems(page, alert, screens); });
}
