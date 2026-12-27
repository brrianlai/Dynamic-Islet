// For the clock tab and the closed island.
MenuItems ClockMenuItems(const Settings& settings) {
    MenuItems items = Tools::ToolPageItems(settings);
    // With no player to right-click, this is the way back from a chosen source that isn't there.
    if (!Media::GetPreferredMediaSource().empty() || !CurrentState()->mediaSources->empty()) items.push_back({.label = L"Media source", .icon = FluentGlyphs::kSource, .sub = Media::MediaSourceItems()});
    if (!items.empty()) items.push_back(MenuLine());
    items.push_back(TimeFormatItem());
    items.push_back(ShowSecondsItem());
    return items;
}
