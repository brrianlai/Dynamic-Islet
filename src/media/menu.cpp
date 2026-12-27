// Media source menu
//
// Ticks: "Auto" = automatic mode, an app = the one currently being controlled.
namespace Media {

MenuItems MediaSourceItems() {
    const auto state = CurrentState();
    MenuItems items = {{.label = L"Auto", .run = [] { LockMediaSource(L""); }, .checked = GetPreferredMediaSource().empty()}};
    if (!state->mediaSources->empty()) items.push_back(MenuLine());
    for (const SourceInfo& source : *state->mediaSources) {
        items.push_back({.label = source.name, .run = [aumid = source.aumid] { LockMediaSource(aumid); },
                         .checked = source.aumid == state->media->sourceAppUserModelId});
    }
    return items;
}

void SetSleepTimer(int minutes) {   // 0: off
    g_songEnd.Clear();
    g_sleepAt = minutes > 0 ? NowSeconds() + minutes * 60.0 : 0.0;
}
MenuItems SleepMenuItems() {
    auto in = [](const wchar_t* label, int minutes) { return MenuItem{.label = label, .run = [minutes] { SetSleepTimer(minutes); }}; };
    return {{.label = L"Off", .run = [] { SetSleepTimer(0); }, .checked = g_sleepAt <= 0.0 && !g_songEnd.On()},
            MenuLine(),
            in(L"In 15 minutes", 15), in(L"In 30 minutes", 30), in(L"In 45 minutes", 45), in(L"In 1 hour", 60),
            {.label = L"When this song ends", .run = [] {
                SetSleepTimer(0);
                g_songEnd.Set(*CurrentState()->media, static_cast<int64_t>(GetTickCount64()));
            }, .checked = g_songEnd.On()}};
}

void ShowLyrics() {
    OpenOnTab(Tab::Media);
    g_ui.lyricsOpen = true;
}

// Always on the player's page. MenuUnder says when it is on the others.
MenuItem CollapsedLyricsItem() {
    const auto settings = CurrentSettings();
    return {.label = L"Lyrics on collapsed pill", .icon = FluentGlyphs::kLyricsPill, .run = [] { PickCollapsedLyrics(!CurrentSettings()->collapsedLyrics); },
            .checked = settings->collapsedLyrics, .enabled = !settings->blockNetwork};
}

// `open`: the player is there to see, not just the pill.
MenuItems MediaMenuItems(bool open) {
    const auto state = CurrentState();
    CheckSleepTimer(*state->media, NowSeconds());   // it may be over by now
    MenuItems items;
    if (CurrentSettings()->lyricsButton && state->media->FromMusicPlayer()) {   // as for the button in the player
        if (open && g_ui.lyricsOpen) items = {{.label = L"Hide lyrics", .icon = FluentGlyphs::kLyrics, .run = [] { g_ui.lyricsOpen = false; }}};
        else if (!Lyrics::NoLyricsFor(*state)) items = {{.label = L"Show lyrics", .icon = FluentGlyphs::kLyrics, .run = ShowLyrics}};
    }
    items.push_back(CollapsedLyricsItem());
    items.push_back(MenuLine());
    std::wstring left;
    if (g_sleepAt > 0.0) left = std::format(L"{} min", std::max(1, static_cast<int>(std::ceil((g_sleepAt - NowSeconds()) / 60.0))));
    else if (g_songEnd.On()) left = L"End of song";
    items.push_back(OutputItem());
    items.push_back({.label = L"Media source", .icon = FluentGlyphs::kSource, .sub = MediaSourceItems()});
    items.push_back({.label = L"Lyrics", .icon = FluentGlyphs::kLyricsSettings, .sub = Lyrics::LyricsMenuItems()});
    items.push_back({.label = L"Sleep timer", .detail = std::move(left), .icon = FluentGlyphs::kDoNotDisturb, .sub = SleepMenuItems()});
    return items;
}

}
