// Settings that can be picked in the right-click menu too, each with what is picked at its right.
MenuItem PickItem(const Settings& settings, std::wstring label, const Pickable& what, std::initializer_list<std::pair<const wchar_t*, int>> choices) {
	const int now = what.get(settings);
	MenuItem item{.label = std::move(label)};
	for (const auto& [name, value] : choices) {
		item.sub.push_back(MenuChoice(name, value == now, [&what, value] { PickSetting(what, value); }));
		if (value == now) item.detail = name;
	}
	return item;
}
MenuItem SizeItem(const Settings& settings) {
	return PickItem(settings, L"Size", Picks::kSize, {{L"75%", 75}, {L"100%", 100}, {L"125%", 125}, {L"150%", 150}, {L"175%", 175}, {L"200%", 200}});
}
MenuItem BorderItem(const Settings& settings) { return PickItem(settings, L"Border", Picks::kBorder, {{L"Off", 0}, {L"1 px", 1}, {L"2 px", 2}}); }
MenuItem PositionItem(const Settings& settings) {
	const auto at = [](Position p) { return static_cast<int>(p); };
	return PickItem(settings, L"Position", Picks::kPosition, {{L"Top center", at(Position::TopCenter)}, {L"Top left", at(Position::TopLeft)}, {L"Top right", at(Position::TopRight)},
												   {L"Bottom center", at(Position::BottomCenter)}, {L"Bottom left", at(Position::BottomLeft)}, {L"Bottom right", at(Position::BottomRight)}});
}
MenuItem TimeFormatItem(const Settings& settings) {
	return PickItem(settings, L"Time format", Picks::kTimeFormat, {{L"Follow Windows", Picks::kFollowWindows}, {L"12-hour", Picks::k12Hour}, {L"24-hour", Picks::k24Hour}});
}
MenuItem ShowSecondsItem(const Settings& settings) {
	return PickItem(settings, L"Show seconds", Picks::kSeconds, {{L"Off", Picks::kNowhere}, {L"Collapsed island", Picks::kCollapsed}, {L"Clock tab", Picks::kClockTab}, {L"Both", Picks::kBoth}});
}
MenuItem UnitsItem(const Settings& settings) { return PickItem(settings, L"Units", Picks::kUnits, {{L"Metric", Picks::kMetric}, {L"Imperial", Picks::kImperial}}); }

// The last visible page cannot be hidden.
MenuItem ShowPagesItem(const PageList& list, const Settings& settings, std::vector<int> availablePages) {
	std::erase_if(availablePages, [&](int page) { return page < 0 || static_cast<size_t>(page) >= list.names.size(); });
	const std::vector<int>& selectedPages = settings.*list.pages;
	const std::vector<int> shown = PagesShown(selectedPages, availablePages);
	MenuItem item{.label = L"Show pages", .detail = std::format(L"{} of {}", shown.size(), availablePages.size())};
	for (const int page : availablePages) {
		const bool shows = std::ranges::contains(shown, page);
		std::vector<int> next;   // keep selections for temporarily unavailable pages
		for (int i = 0; i < static_cast<int>(list.names.size()); ++i) {
			const auto& selection = std::ranges::contains(availablePages, i) ? shown : selectedPages;
			if (std::ranges::contains(selection, i) != (i == page)) next.push_back(i);
		}
		MenuItem choice = MenuChoice(list.names[static_cast<size_t>(page)].label, shows, [&list, next] { PickPages(list, next); });
		choice.enabled = !shows || shown.size() > 1;
		item.sub.push_back(std::move(choice));
	}
	return item;
}
