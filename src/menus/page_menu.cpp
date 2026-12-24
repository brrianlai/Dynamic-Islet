// Menu per page
//
// What a right click is about: the timer, stopwatch or reminder under the pointer, the page that is open, or what the closed
// pill shows. It is settled when the menu opens, so the menu keeps its items if the island closes behind it.
std::function<MenuItems()> MenuUnder(const HitRegion& hit, int x, const Settings& settings) {
    if (const Tools::LiveTool tool = Tools::LiveToolAt(hit, x, settings); tool != Tools::LiveTool::None) return [tool] { return LiveToolItems(tool); };
    if (MenuItems items = Tools::ReminderItemsAt(hit, settings); !items.empty()) return [items = std::move(items)] { return items; };
    if (Tools::IslandLooksOpen(settings)) return [tab = ProviderFor(CurrentTab(settings))] { return tab->Menu(*CurrentSettings()); };
    return [pill = &ProviderFor(g_onIsland.kinds.front())] { return pill->Menu(*CurrentSettings()); };
}
