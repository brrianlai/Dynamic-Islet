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

// Empty AUMID = Auto. The timestamp tells MediaTask that this title change is not a new track.
void RequestMediaSource(const std::wstring& aumid) {
    {
        std::lock_guard lock(g_mediaSourceMutex);
        // A temporary override, not a lock. MediaTask drops it as soon as something new starts playing or that app goes
        // away.
        g_dockOverrideAumid = aumid;
        g_dockOverrideRev.fetch_add(1);
    }
    g_userSwitchAt.store(NowSeconds());
    g_mediaWake.Set();
}

// Empty AUMID = Auto. A real one locks the island to that app until Auto or another app is picked. Any temporary pick
// is cleared.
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

}
