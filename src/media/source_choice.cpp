namespace Media {

Signal g_mediaWake;   // a session changed, or another source was picked

class MediaSourceChoice {
   public:
    struct Pick {
        std::wstring preferred, temporary;   // AUMIDs, empty = Auto
        unsigned revision = 0;
    };

    std::wstring Preferred() {
        std::lock_guard lock(mutex_);
        return pick_.preferred;
    }
    Pick Current() {
        std::lock_guard lock(mutex_);
        return pick_;
    }
    bool SwitchedRecently(double now) {
        std::lock_guard lock(mutex_);
        return now - switchedAt_ < 4.0;
    }
    void Set(const std::wstring& aumid, bool lockSource) {
        std::lock_guard lock(mutex_);
        if (lockSource) {
            pick_.preferred = aumid;
            pick_.temporary.clear();
        } else {
            pick_.temporary = aumid;
        }
        ++pick_.revision;
        switchedAt_ = NowSeconds();
    }

   private:
    std::mutex mutex_;
    Pick pick_;
    double switchedAt_ = -100.0;
};
MediaSourceChoice g_mediaSourceChoice;

int ActiveMediaSourceIndex(const AppState& state) {
    const auto& sources = *state.mediaSources;
    const auto at = std::ranges::find(sources, state.media->sourceAppUserModelId, &SourceInfo::aumid);
    return at == sources.end() ? -1 : static_cast<int>(at - sources.begin());
}

std::wstring GetPreferredMediaSource() { return g_mediaSourceChoice.Preferred(); }

// The switcher picks until something new plays or the picked player goes away.
void RequestMediaSource(const std::wstring& aumid) {
    g_mediaSourceChoice.Set(aumid, false);
    g_mediaWake.Set();
}

// The menu locks the island to that app. Auto releases it and clears any temporary pick.
void LockMediaSource(const std::wstring& aumid) {
    g_mediaSourceChoice.Set(aumid, true);
    g_mediaWake.Set();
}

}
