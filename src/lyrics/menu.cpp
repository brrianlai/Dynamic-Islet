// The lyrics part of the right-click menu.
namespace Lyrics {

// The song that is playing was looked up.
bool LookedUp(const AppState& state) {
    const State& found = *state.lyrics;
    return !found.fetching && !found.matchedTitle.empty() && found.matchedTitle == state.media->title &&
           found.matchedArtist == state.media->artist;
}
// It was, and there are none.
bool NoLyricsFor(const AppState& state) { return LookedUp(state) && state.lyrics->lines.empty(); }
// It was, and there are none to follow along with, which is all the collapsed pill shows.
bool NoSyncedLyricsFor(const AppState& state) { return NoLyricsFor(state) || (LookedUp(state) && !state.lyrics->synced); }

MenuItems LyricsMenuItems() {
    // Shows and adjusts whichever output profile is active right now.
    const bool bt = g_defaultOutputIsBluetooth.load(std::memory_order_relaxed);
    const int offset = (bt ? g_lyricsEffectiveOffsetBtMs : g_lyricsEffectiveOffsetMs).load(std::memory_order_relaxed);
    auto nudge = [](const wchar_t* label, int ms) {
        return MenuItem{.label = label, .run = [ms] { AdjustLyricsNudge(ms); }, .stays = true};
    };
    MenuItems sync = {{.label = bt ? L"Bluetooth" : L"Speakers", .detail = std::format(L"{:+d} ms", offset), .enabled = false},
                      MenuLine(),
                      nudge(L"Earlier by 10 ms", 10), nudge(L"Earlier by 50 ms", 50), nudge(L"Earlier by 250 ms", 250),
                      MenuLine(),
                      nudge(L"Later by 10 ms", -10), nudge(L"Later by 50 ms", -50), nudge(L"Later by 250 ms", -250),
                      MenuLine(),
                      {.label = L"Reset", .run = ResetLyricsNudge, .stays = true}};
    // Counters are maintained by the lyrics task; nothing is scanned here.
    std::wstring cache;
    if (g_cacheStatus.counted) {
        const int songs = g_cacheStatus.songs;
        const uint64_t bytes = g_cacheStatus.bytes;
        cache = bytes >= 1048576ull ? std::format(L"{} songs, {:.1f} MB", songs, static_cast<double>(bytes) / 1048576.0)
                                    : std::format(L"{} songs, {} KB", songs, (bytes + 1023ull) / 1024ull);
    }
    return {{.label = L"Sync", .sub = std::move(sync)},
            // Only sets a flag: the lyrics task does the deletion and resets the counters. Lyrics on screen stay.
            {.label = L"Clear cache", .detail = std::move(cache), .run = [] { g_cacheStatus.clear = true; g_lyricsWake.Set(); },
             .enabled = CurrentSettings()->lyricsCacheMaxMB > 0}};
}

}  // namespace Lyrics
