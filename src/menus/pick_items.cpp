// Settings that can be picked in the right-click menu too, each with what is picked at its right.
MenuItem PickItem(std::wstring label, const Pickable& what, std::initializer_list<std::pair<const wchar_t*, int>> choices) {
    const int now = what.get(*CurrentSettings());
    MenuItem item{.label = std::move(label)};
    for (const auto& [name, value] : choices) {
        item.sub.push_back(MenuChoice(name, value == now, [&what, value] { PickSetting(what, value); }));
        if (value == now) item.detail = name;
    }
    return item;
}
MenuItem SizeItem() {
    return PickItem(L"Size", Picks::kSize, {{L"75%", 75}, {L"100%", 100}, {L"125%", 125}, {L"150%", 150}, {L"175%", 175}, {L"200%", 200}});
}
MenuItem BorderItem() { return PickItem(L"Border", Picks::kBorder, {{L"Off", 0}, {L"1 px", 1}, {L"2 px", 2}}); }
MenuItem PositionItem() {
    const auto at = [](Position p) { return static_cast<int>(p); };
    return PickItem(L"Position", Picks::kPosition, {{L"Top center", at(Position::TopCenter)}, {L"Top left", at(Position::TopLeft)}, {L"Top right", at(Position::TopRight)},
                                                   {L"Bottom center", at(Position::BottomCenter)}, {L"Bottom left", at(Position::BottomLeft)}, {L"Bottom right", at(Position::BottomRight)}});
}
MenuItem TimeFormatItem() {
    return PickItem(L"Time format", Picks::kTimeFormat, {{L"Follow Windows", Picks::kFollowWindows}, {L"12-hour", Picks::k12Hour}, {L"24-hour", Picks::k24Hour}});
}
MenuItem ShowSecondsItem() {
    return PickItem(L"Show seconds", Picks::kSeconds, {{L"Off", Picks::kNowhere}, {L"Collapsed island", Picks::kCollapsed}, {L"Clock tab", Picks::kClockTab}, {L"Both", Picks::kBoth}});
}
MenuItem UnitsItem() { return PickItem(L"Units", Picks::kUnits, {{L"Metric", Picks::kMetric}, {L"Imperial", Picks::kImperial}}); }

// `there`: the ones there are now. The last one that shows can't be hidden.
MenuItem ShowPagesItem(const PageList& list, const Settings& settings, const std::vector<int>& there) {
    const std::vector<int>& chosen = settings.*list.pages;
    const std::vector<int> shown = PagesShown(chosen, there);
    MenuItem item{.label = L"Show pages", .detail = std::format(L"{} of {}", shown.size(), there.size())};
    for (const int page : there) {
        const bool shows = std::ranges::contains(shown, page);
        std::vector<int> next;   // those that aren't there now stay as they were chosen
        for (int i = 0; i < static_cast<int>(list.names.size()); ++i) {
            const bool now = std::ranges::contains(std::ranges::contains(there, i) ? shown : chosen, i);
            if (now != (i == page)) next.push_back(i);
        }
        MenuItem choice = MenuChoice(list.names[static_cast<size_t>(page)].label, shows, [&list, next] { PickPages(list, next); });
        choice.enabled = !shows || shown.size() > 1;
        item.sub.push_back(std::move(choice));
    }
    return item;
}
