// Media source selection
namespace Media {

Signal g_mediaWake;           // a session changed, or another source was picked
std::mutex g_mediaSourceMutex;                     // leaf lock for the two strings below
std::wstring g_preferredMediaSource;               // AUMID the user picked; empty = Auto
std::atomic<unsigned> g_dockOverrideRev{0};        // counts up with every pick or return to Auto
std::atomic<double> g_userSwitchAt{-100.0};
std::wstring g_dockOverrideAumid;                  // temporary pick from the switcher; guarded by g_mediaSourceMutex

int ActiveMediaSourceIndex(const AppState& state) {
    for (size_t i = 0; i < state.mediaSources->size(); ++i) {
        if ((*state.mediaSources)[i].aumid == state.media->sourceAppUserModelId) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::wstring GetPreferredMediaSource() {
    std::lock_guard lock(g_mediaSourceMutex);
    return g_preferredMediaSource;
}

// Instant switch. Empty AUMID = Auto. The timestamp tells MediaTask this title
// change is not a "new track": no auto-expand, no 5s recentTrackChange window.
void RequestMediaSource(const std::wstring& aumid) {
    {
        std::lock_guard lock(g_mediaSourceMutex);
        // Dock pick: a temporary override, not a lock. MediaTask drops it as soon as
        // something new starts playing or that app goes away, so Auto keeps working.
        g_dockOverrideAumid = aumid;
        g_dockOverrideRev.fetch_add(1);
    }
    g_userSwitchAt.store(NowSeconds());
    g_mediaWake.Set();
}

// Right-click menu pick. Empty AUMID = Auto. A real AUMID locks the island to that app
// until Auto or another app is picked; what starts playing elsewhere is ignored.
// Any temporary dock pick is cleared, so "Auto" really means "newest playing app".
void LockMediaSource(const std::wstring& aumid) {
    {
        std::lock_guard lock(g_mediaSourceMutex);
        g_preferredMediaSource.assign(aumid);
        g_dockOverrideAumid.clear();
        g_dockOverrideRev.fetch_add(1);
    }
    g_userSwitchAt.store(NowSeconds());
    g_mediaWake.Set();
}

}  // namespace Media
