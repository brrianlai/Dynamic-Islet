// The media sessions that Windows knows about.
namespace Media {

using SessionManager = winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionManager;
using Session = winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession;
using SessionStatus = winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackStatus;

// A session may be gone by the time it is asked. Then it is none, and plays nothing. While its app closes there may be no error
// either, but nothing where the answer should be: using that would crash.
std::wstring IdOf(const Session& session) {
    try {
        return session ? std::wstring(session.SourceAppUserModelId()) : std::wstring();
    } catch (...) {
        return {};
    }
}
bool IsPlaying(const Session& session) {
    try {
        const auto playback = session ? session.GetPlaybackInfo() : nullptr;
        return playback && playback.PlaybackStatus() == SessionStatus::Playing;
    } catch (...) {
        return false;
    }
}
Session CurrentOf(const SessionManager& manager) {
    try {
        return manager.GetCurrentSession();
    } catch (...) {
        return nullptr;
    }
}
// Nothing if Windows didn't answer, which isn't the same as no sessions.
std::optional<std::vector<Session>> SessionsOf(const SessionManager& manager) {
    try {
        const auto live = manager.GetSessions();
        if (!live) return std::nullopt;
        return std::vector<Session>(begin(live), end(live));
    } catch (...) {
        return std::nullopt;
    }
}

// Each app once, and whether anything of it plays.
std::vector<std::pair<std::wstring, bool>> SourcesOf(const std::vector<Session>& sessions) {
    std::vector<std::pair<std::wstring, bool>> sources;
    for (const Session& session : sessions) {
        std::wstring id = IdOf(session);
        if (id.empty()) continue;
        const bool playing = IsPlaying(session);
        const auto same = std::ranges::find(sources, id, &std::pair<std::wstring, bool>::first);
        if (same == sources.end()) sources.emplace_back(std::move(id), playing);
        else same->second |= playing;
    }
    return sources;
}

// The session of an app, which may have several: the one that plays, or else the first.
Session SessionOf(const std::vector<Session>& sessions, const std::wstring& id) {
    Session paused{nullptr};
    for (const Session& session : sessions) {
        if (IdOf(session) != id) continue;
        if (IsPlaying(session)) return session;
        if (!paused) paused = session;
    }
    return paused;
}
// The one to show: `chosen` if it is there, playing or not. Else one that plays, first the one Windows calls current: that
// is often a paused one of another player. Without any, the current one.
Session SessionToShow(const std::vector<Session>& sessions, const Session& current, const std::wstring& chosen) {
    if (!chosen.empty()) {
        if (const Session its = SessionOf(sessions, chosen)) return its;
    }
    if (IsPlaying(current)) return current;
    const auto playing = std::ranges::find_if(sessions, IsPlaying);
    return playing != sessions.end() ? *playing : current;
}

// Wakes the media task when a session comes or goes, and when one of them has something new.
class SessionEvents {
   public:
    SessionEvents() = default;
    SessionEvents(const SessionEvents&) = delete;
    ~SessionEvents() { Clear(); }

    // Listens to each session anew when Windows said that there are others: an app that starts again has the same name but
    // not the same session.
    void Follow(const SessionManager& manager) {
        if (manager_ != manager) {
            Clear();
            manager_ = manager;
            others_->store(true);
            sessionsChanged_ = manager.SessionsChanged([others = others_](auto&&, auto&&) {
                others->store(true);
                g_mediaWake.Set();
            });
            currentChanged_ = manager.CurrentSessionChanged(Wake);
        }
        const bool others = others_->exchange(false);   // before they are read, so none is missed
        const auto sessions = SessionsOf(manager);
        if (!sessions) return others_->store(true);
        if (!others && sessions->size() == heard_.size()) return;
        StopHearing();
        for (const Session& session : *sessions) {
            try {
                heard_.push_back({session, session.MediaPropertiesChanged(Wake), session.PlaybackInfoChanged(Wake), session.TimelinePropertiesChanged(Wake)});
            } catch (...) {}   // gone again
        }
    }
    void Clear() {
        StopHearing();
        if (!manager_) return;
        try {
            manager_.SessionsChanged(sessionsChanged_);
            manager_.CurrentSessionChanged(currentChanged_);
        } catch (...) {}
        manager_ = nullptr;
    }

   private:
    struct Heard {
        Session session{nullptr};
        winrt::event_token song, playback, timeline;
    };
    static constexpr auto Wake = [](auto&&, auto&&) { g_mediaWake.Set(); };
    void StopHearing() {
        for (const Heard& one : heard_) {
            try {
                one.session.MediaPropertiesChanged(one.song);
                one.session.PlaybackInfoChanged(one.playback);
                one.session.TimelinePropertiesChanged(one.timeline);
            } catch (...) {}
        }
        heard_.clear();
    }

    SessionManager manager_{nullptr};
    winrt::event_token sessionsChanged_, currentChanged_;
    std::vector<Heard> heard_;
    std::shared_ptr<std::atomic<bool>> others_ = std::make_shared<std::atomic<bool>>(true);   // the event may outlive this
};

}  // namespace Media
