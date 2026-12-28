// What a right click is about: the timer, stopwatch, or reminder under the pointer, the open page, or what the closed
// pill shows. Settled when the menu opens, so it keeps its items if the island closes.
std::function<MenuItems()> MenuUnder(const HitRegion& hit, int x, const Settings& settings) {
    // The player's menu always has its lyrics option. The others get it while there is media on the collapsed pill,
    // unless the song is known to have no lyrics for it. Paused for long, the pill is the clock's.
    const auto state = CurrentState();
    const bool wanted = Media::HasPlayer(*state, settings) && !Media::g_ui.idle && !Lyrics::NoSyncedLyricsFor(*state);
    const auto withLyrics = [wanted](std::function<MenuItems()> page) -> std::function<MenuItems()> {
        if (!wanted) return page;
        return [page = std::move(page)] {
            MenuItems items = page();
            if (!items.empty()) items.push_back(MenuLine());
            items.push_back(Media::CollapsedLyricsItem());
            return items;
        };
    };
    if (MenuItems items = Tools::AlertItemsAt(x, settings); !items.empty()) return withLyrics([items = std::move(items)] { return items; });
    if (const Tools::LiveTool tool = Tools::LiveToolAt(hit, x, settings); tool != Tools::LiveTool::None) return withLyrics([tool] { return LiveToolItems(tool); });
    if (MenuItems items = Tools::IdleToolItemsAt(hit, settings); !items.empty()) return withLyrics([items = std::move(items)] { return items; });
    if (MenuItems items = Tools::ReminderItemsAt(hit, settings); !items.empty()) return withLyrics([items = std::move(items)] { return items; });
    if (Tools::IslandLooksOpen(settings)) {
        const Tab tab = CurrentTab(settings);
        const auto page = [open = ProviderFor(tab)] { return open->Menu(*CurrentSettings()); };
        return tab == Tab::Media ? page : withLyrics(page);
    }
    const IslandKind kind = g_onIsland.kinds.front();
    const auto pill = [shown = &ProviderFor(kind)] { return shown->Menu(*CurrentSettings()); };
    return kind == IslandKind::Media ? pill : withLyrics(pill);
}
