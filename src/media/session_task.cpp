// The media task: follows the players, and says what plays.
namespace Media {

// How long until the players are looked at again when none of them says anything.
struct MediaWait {
    bool reachable = false;         // Windows answered
    bool awaitingCover = false;     // a new song's cover may come any moment
    bool titleFromWindow = false;   // read from the player's window, which doesn't tell when it changes
    double coverCheckSec = 1e9;     // a cover that may still be replaced by the right one
    bool behind = false;            // nobody sees the island: it looks again when that is over
};
int MediaWaitMs(const MediaWait& w) {
    if (w.awaitingCover) return 150;
    if (w.behind) return Signal::kForGood;
    if (!w.reachable || w.titleFromWindow) return 1500;
    return std::clamp(static_cast<int>(std::min(w.coverCheckSec, 30.0) * 1000.0 + 0.5), 1, 30000);
}

// VLC often gives no title at all. Its window has one, with the program's name at the end: only there, or a browser tab
// named after VLC would do, and only if the window is VLC's.
std::wstring TitleFromVlcWindow() {
    constexpr std::wstring_view kName = L"VLC media player";
    std::wstring title;
    const HWND window = FindWindowThat([&](HWND hwnd) {
        title = WindowTitle(hwnd);
        title.erase(title.find_last_not_of(L' ') + 1);
        if (!title.ends_with(kName) || !ProgramName(ProgramPath(hwnd)).contains(L"vlc")) return false;
        title.resize(title.size() - kName.size());
        title.erase(title.find_last_not_of(L" -") + 1);
        return !title.empty();
    });
    return window ? title : std::wstring();
}

// What each app is called, and its icon. Neither is free to find, so they are kept for as long as the app is there.
class PlayerLooks {
   public:
    struct Look {
        std::wstring name, badge;
        PixelsRef icon;
        int wait = 0;   // looks to go before the icon is searched for again
    };
    // `search` also when it was looked for just now.
    const Look& Of(const std::wstring& id, bool search = false) {
        Look& look = Named(id);
        if (!look.icon && (search || look.wait-- <= 0)) {
            look.icon = FindIcon(id);
            look.wait = 8;
        }
        return look;
    }
    const std::wstring& NameOf(const std::wstring& id) { return Named(id).name; }
    void Forget(const std::vector<Session>& there) {
        std::erase_if(looks_, [&](const auto& look) { return !std::ranges::contains(there, look.first, IdOf); });
    }

   private:
    Look& Named(const std::wstring& id) {
        auto [at, isNew] = looks_.try_emplace(id);
        Look& look = at->second;
        if (isNew) {
            look.name = PlayerName(id, FindKnownPlayer(id) ? L"" : NameOfApp(id));
            look.badge = PlayerBadge(id, look.name);
        }
        return look;
    }
    static PixelsRef FindIcon(const std::wstring& id) {
        const HWND window = FindWindowThat([&](HWND hwnd) { return IsProgramOf(ProgramName(ProgramPath(hwnd)), id); });
        // Windows' Media Player, as some others from the Store, has no icon in its program but only beside it.
        PixelsRef icon = window && HasIcon(ProgramPath(window)) ? IconOfWindow(window) : IconOfApp(id);
        return !icon && window ? IconOfWindow(window) : icon;
    }
    std::unordered_map<std::wstring, Look> looks_;
};

// The site a song plays on, from the titles of a browser's windows. The one that names the song knows, then the one that
// was `seen` playing last. Without either, it is a guess.
std::wstring SiteOf(const std::vector<MediaWindow>& windows, const std::wstring& song, HWND seen) {
    std::wstring badge;
    if (const auto named = std::ranges::find_if(windows, [&](const MediaWindow& w) { return NamesSong(w, song); }); named != windows.end()) {
        badge = SiteBadge(named->title);
    } else {
        if (const auto last = std::ranges::find(windows, seen, &MediaWindow::hwnd); last != windows.end()) badge = SiteBadge(last->title);
        for (size_t i = 0; badge.empty() && i < windows.size(); ++i) badge = SiteBadge(windows[i].title);
    }
    return badge.empty() ? L"WEB" : badge;
}

// The title of the window that names the song, or nothing: its tab may be behind another one.
std::wstring TitleNaming(const std::vector<MediaWindow>& windows, const std::wstring& song) {
    const auto named = std::ranges::find_if(windows, [&](const MediaWindow& w) { return NamesSong(w, song); });
    return named == windows.end() ? std::wstring() : named->title;
}

// Follows the players Windows knows about, one look at a time.
class PlayerWatch {
    using Properties = winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionMediaProperties;
    using PlaybackInfo = winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackInfo;

   public:
    // Posts what it finds. The answer is how long to wait for the players to say something, in ms.
    Task<int> Look() {
        Polled poll;
        titleFromWindow_ = false;
        try {
            if (!manager_) manager_ = co_await Answered(SessionManager::RequestAsync());
            if (manager_) co_await Read(poll);
        } catch (...) {
            manager_ = nullptr;
            if (!std::exchange(loggedUnavailable_, true)) Wh_Log(L"Windows' media sessions can't be reached; there is no player until they can.");
        }
        last_ = poll.media;
        const double now = NowSeconds();
        poll.userSwitch = now - g_userSwitchAt.load() < 4.0;
        PostEvent(std::move(poll));
        co_return MediaWaitMs({.reachable = manager_ != nullptr, .awaitingCover = cover_.Awaited(last_, now),
                               .titleFromWindow = titleFromWindow_, .coverCheckSec = cover_.NextLook(last_, now), .behind = BehindFullScreen()});
    }

   private:
    Task<> Read(Polled& poll) {
        try {
            events_.Follow(manager_);
        } catch (...) {}
        if (const Session session = PlayerOf(SessionsOf(manager_), CurrentOf(manager_), poll)) co_await ReadPlayer(session, poll);
    }

   public:
    // The session to show, or none. `sessions`: nothing if Windows didn't answer.
    Session PlayerOf(std::optional<std::vector<Session>> sessions, Session current, Polled& poll) {
        const auto ignored = [this](const Session& session) {
            const std::wstring id = IdOf(session);
            return !id.empty() && Ignored(looks_.NameOf(id), id);
        };
        std::wstring chosen = GetPreferredMediaSource();
        if (ignored(current)) current = nullptr;
        if (sessions) {
            looks_.Forget(*sessions);
            std::erase_if(*sessions, ignored);
            chosen = Choose(*sessions, current, chosen);
            poll.sources = Sources();   // else the switcher keeps what it has
        }
        return SessionToShow(sessions.value_or(std::vector<Session>()), current, chosen);
    }
    // Leaves `poll` as it is, without a player, if that one has just gone.
    Task<> ReadPlayer(const Session& session, Polled& poll) {
        State& next = poll.media;
        const Properties properties = co_await Answered(session.TryGetMediaPropertiesAsync());
        const PlaybackInfo playback = session.GetPlaybackInfo();
        if (!properties || !playback) co_return;
        ReadSong(session, properties, playback, next);
        ReadTimeline(session, poll);
        NoteStart(next);
        const double now = NowSeconds();
        cover_.Follow(next, last_, now);
        if (cover_.Due(now)) cover_.Take(next, co_await ReadCover(properties), now);
    }

   private:
    std::wstring Choose(const std::vector<Session>& sessions, const Session& current, const std::wstring& locked) {
        picker_.Observe(SourcesOf(sessions), IdOf(current), NowSeconds());
        // A new pick from the switcher, or a reset from the menu.
        if (const unsigned picks = g_dockOverrideRev.load(); std::exchange(picksSeen_, picks) != picks) {
            std::lock_guard lock(g_mediaSourceMutex);
            picker_.Pick(g_dockOverrideAumid);
        }
        return picker_.Choose(locked);
    }
    std::vector<SourceInfo> Sources() {
        std::vector<SourceInfo> sources;
        for (const SourcePicker::Source& source : picker_.Sources()) {
            const PlayerLooks::Look& look = looks_.Of(source.aumid);
            sources.push_back({.aumid = source.aumid, .name = look.name, .badge = look.badge, .playing = source.playing, .icon = look.icon});
        }
        return sources;
    }

    void ReadSong(const Session& session, const Properties& properties, const PlaybackInfo& playback, State& next) {
        next.available = true;
        next.playing.reported = playback.PlaybackStatus() == SessionStatus::Playing;
        if (const auto controls = playback.Controls()) {
            next.shuffleSupported = controls.IsShuffleEnabled();
            next.repeatSupported = controls.IsRepeatEnabled();
            next.seekSupported = controls.IsPlaybackPositionEnabled();
        }
        if (const auto rate = playback.PlaybackRate(); rate && rate.Value() >= 0.1 && rate.Value() <= 16.0) next.rate = rate.Value();   // some say 0 while paused
        if (const auto shuffle = playback.IsShuffleActive()) next.shuffle.reported = shuffle.Value();
        if (const auto repeat = playback.AutoRepeatMode()) next.repeat.reported = static_cast<int>(repeat.Value());
        next.title = properties.Title().c_str();
        next.artist = properties.Artist().c_str();
        next.albumTitle = properties.AlbumTitle().c_str();
        next.sourceAppUserModelId = session.SourceAppUserModelId().c_str();
        ReadSource(next);
        if (next.title.empty() && next.sourceName == L"VLC") {
            titleFromWindow_ = true;
            next.title = TitleFromVlcWindow();
        }
    }
    void ReadSource(State& next) {
        const std::wstring& id = next.sourceAppUserModelId;
        const bool same = id == last_.sourceAppUserModelId;
        const PlayerLooks::Look& look = looks_.Of(id, !same);
        next.sourceName = look.name;
        next.sourceBadge = !IsBrowser(id) ? look.badge : same && !OtherSong(next, last_) ? last_.sourceBadge : SiteOf(MediaWindowsOf(id), next.title, SeenMediaWindow(id));
        FindTitle(next);
        next.sourceIcon = look.icon;
        next.sourceIconGeneration = next.sourceIcon->generation;
    }

    // For the sites among the "Ignore these apps". What was seen for a song stays, also once another tab is in front. The browser
    // may be a moment behind with the title, and doesn't say when it has changed.
    void FindTitle(State& next) {
        constexpr double kLateSec = 10.0;
        if (!IsBrowser(next.sourceAppUserModelId) || CurrentSettings()->mediaExpandBlocklist.empty()) return;
        const double now = NowSeconds();
        if (OtherSong(next, last_) || next.sourceAppUserModelId != last_.sourceAppUserModelId) songSeenAt_ = now;
        else next.sourceTitle = last_.sourceTitle;
        if (next.sourceTitle.empty()) next.sourceTitle = TitleNaming(MediaWindowsOf(next.sourceAppUserModelId), next.title);
        if (next.sourceTitle.empty() && now - songSeenAt_ < kLateSec) titleFromWindow_ = true;
    }

    static void ReadTimeline(const Session& session, Polled& poll) {
        const auto timeline = session.GetTimelineProperties();
        if (!timeline) return;
        State& next = poll.media;
        const auto updated = timeline.LastUpdatedTime();
        poll.hasTimeline = true;
        poll.rawPosition = next.positionTicks = timeline.Position().count();
        poll.stamp = updated.time_since_epoch().count();
        poll.tick = static_cast<int64_t>(GetTickCount64());
        next.endTicks = timeline.EndTime().count();
        // The report is as old as its stamp: count on from there.
        if (next.playing.reported && poll.stamp > 0 && next.endTicks > poll.rawPosition && poll.rawPosition >= 0) {
            const int64_t age = static_cast<int64_t>(static_cast<double>((winrt::clock::now() - updated).count()) * next.rate);
            if (age > 0 && age < next.endTicks - poll.rawPosition) next.positionTicks += age;
        }
    }

    // Which window it plays in, for a click on the cover.
    void NoteStart(const State& next) const {
        const bool other = OtherSong(next, last_), started = !last_.playing.reported;
        if (!next.playing.reported || !(other || started)) return;
        // Not from the island's own buttons: those leave whatever is in front alone.
        const auto state = CurrentState();
        const double ours = std::max(state->media->playing.wantedAt, state->media->skips.at);
        NoteMediaWindow(next.sourceAppUserModelId, next.title, started && other && NowSeconds() - ours > 5.0);
    }

    // Empty without one. A picture that goes away meanwhile is no reason to lose the song.
    static Task<std::vector<uint8_t>> ReadCover(Properties properties) {
        try {
            if (const auto thumbnail = properties.Thumbnail()) co_return co_await ReadWinRtStreamBytes(thumbnail);
        } catch (...) {}
        co_return std::vector<uint8_t>();
    }

    double songSeenAt_ = -100.0;
    SessionManager manager_{nullptr};
    SessionEvents events_;
    SourcePicker picker_;
    unsigned picksSeen_ = 0;
    PlayerLooks looks_;
    SongCover cover_;
    State last_;   // what the look before found
    bool titleFromWindow_ = false, loggedUnavailable_ = false;
};

Task<> MediaTask() {
    PlayerWatch watch;
    while (!Tasks::Stopping()) {
        const int wait = co_await watch.Look();
        co_await g_mediaWake.Wait(wait);
    }
}

}  // namespace Media
