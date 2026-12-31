// What a right click is about: the timer, stopwatch, or reminder under the pointer, the open page, or what the closed
// pill shows. Settled when the menu opens, so it keeps its items if the island closes.
MenuBuild MenuUnder(const HitRegion& hit, int x, const Settings& settings) {
	// The player's menu always has its lyrics option. The others get it while there is media on the collapsed pill,
	// unless the song is known to have no lyrics for it. Paused for long, the pill is the clock's.
	const auto state = CurrentState();
	const bool wanted = Media::HasPlayer(*state, settings) && !Media::g_ui.idle && !Lyrics::NoSyncedLyricsFor(*state);
	const auto withLyrics = [wanted](MenuBuild page) -> MenuBuild {
		if (!wanted) return page;
		return [page = std::move(page)](const Settings& settings) {
			MenuItems items = page(settings);
			if (!items.empty()) items.push_back(MenuLine());
			items.push_back(Media::CollapsedLyricsItem(settings));
			return items;
		};
	};
	if (MenuItems items = Tools::ToolItems(Tools::ToolAt(hit, x), settings); !items.empty()) return withLyrics([items = std::move(items)](const Settings&) { return items; });
	if (g_store.hits.page) {
		const Tab tab = g_store.hits.page->tab;
		const auto page = [open = ProviderFor(tab)](const Settings& settings) { return open->Menu(settings); };
		return tab == Tab::Media ? page : withLyrics(page);
	}
	const IslandKind kind = g_onIsland.kinds.front();
	const auto pill = [shown = &ProviderFor(kind)](const Settings& settings) { return shown->Menu(settings); };
	return kind == IslandKind::Media ? pill : withLyrics(pill);
}
