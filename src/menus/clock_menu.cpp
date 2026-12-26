// The clock's part of the right-click menu, on its tab and on the closed island.
MenuItems ClockMenuItems(const Settings& settings) {
    MenuItems items = Tools::ToolPageItems(settings);
    // With no player to right-click, this is the way back from a chosen source that isn't there.
    if (!Media::GetPreferredMediaSource().empty() || !CurrentState()->mediaSources->empty()) items.push_back({.label = L"Media source", .sub = Media::MediaSourceItems()});
    return items;
}
