// Tests for what players are called and which programs count as which app (see build/build.py --test).

using namespace Media;

void PlayersHaveTheirNames() {
    const auto called = [](const wchar_t* id, const wchar_t* name, const wchar_t* badge) { return PlayerName(id) == name && PlayerBadge(id, PlayerName(id)) == badge; };
    CHECK(called(L"SpotifyAB.SpotifyMusic_zpdnekdrzrea0!Spotify", L"Spotify", L"SP") && called(L"Spotify.exe", L"Spotify", L"SP"));
    CHECK(called(L"MSEdge", L"Edge", L"ED") && called(L"Microsoft.MicrosoftEdge_8wekyb3d8bbwe!MicrosoftEdge", L"Edge", L"ED"));
    CHECK(called(L"KnowledgeBase.exe", L"KnowledgeBase", L"K"));   // no Edge in it
    CHECK(called(L"308046B0AF4A39CB", L"Firefox", L"FF"));
    CHECK(called(L"MediaMonkey.exe", L"MediaMonkey", L"M"));
    CHECK(called(L"Microsoft.ZuneMusic_8wekyb3d8bbwe!Microsoft.ZuneMusic", L"Media Player", L"M") && called(L"Microsoft.MediaPlayer", L"Media Player", L"M"));
    CHECK(called(L"wmplayer.exe", L"Windows Media", L"W") && called(L"C:\\Program Files\\VideoLAN\\VLC\\vlc.exe", L"VLC", L"VLC"));
    CHECK(called(L"C:\\Music\\foobar2000.v2.exe", L"Foobar2000.v2", L"F") && called(L"", L"Media", L"M"));
    CHECK(PlayerName(L"TheTidal.Tidal_x!App") == L"App" && PlayerName(L"TheTidal.Tidal_x!App", L"TIDAL") == L"TIDAL");
    CHECK(PlayerName(L"Spotify.exe", L"Spotify Music") == L"Spotify");
}
void SomeOfThemAreBrowsers() {
    CHECK(IsBrowser(L"Chrome") && IsBrowser(L"308046B0AF4A39CB") && IsBrowser(L"OperaStable") && IsBrowser(L"C:\\zen\\zen.exe"));
    CHECK(!IsBrowser(L"Spotify.exe") && !IsBrowser(L"Zenith.exe") && !IsBrowser(L""));
    CHECK(SiteBadge(L"Song - YouTube \u2014 Mozilla Firefox") == L"YT" && SiteBadge(L"New tab").empty());
}
// The window that names the song says which site it is, not a shop that is open beside it.
void TheSongsWindowNamesTheSite() {
    const HWND a = reinterpret_cast<HWND>(1), b = reinterpret_cast<HWND>(2);
    const std::vector<MediaWindow> windows{{a, L"Netflix - Edge"}, {b, L"A Song - YouTube - Edge"}};
    CHECK(SiteOf(windows, L"A Song", nullptr) == L"YT" && SiteOf(windows, L"Another", nullptr) == L"NF" && SiteOf(windows, L"Another", b) == L"YT");
    CHECK(SiteOf({{a, L"Netflix - Edge"}, {b, L"A Song - My Radio - Edge"}}, L"A Song", nullptr) == L"WEB" && SiteOf({}, L"A Song", nullptr) == L"WEB");
    CHECK(SiteBadge(L"Amazon.com: shoes").empty() && SiteBadge(L"Prime Video: A Film") == L"PV");
}
void AProgramBelongsToItsPlayer() {
    CHECK(IsProgramOf(L"spotify", L"SpotifyAB.SpotifyMusic_zpdnekdrzrea0!Spotify") && IsProgramOf(L"vlc", L"vlc.exe"));
    CHECK(IsProgramOf(L"firefox", L"308046B0AF4A39CB") && IsProgramOf(L"msedge", L"MSEdge") && IsProgramOf(L"microsoft.media.player", L"Microsoft.ZuneMusic_8wekyb3d8bbwe!Microsoft.ZuneMusic"));
    CHECK(!IsProgramOf(L"chrome", L"MSEdge") && !IsProgramOf(L"", L"vlc.exe") && !IsProgramOf(L"cmd", L"cmdplayer.exe"));
}
void WordsStandAlone() {
    CHECK(HasWords(L"inbox | microsoft teams", L"microsoft teams") && HasWords(L"edge", L"edge") && !HasWords(L"knowledge", L"edge"));
    CHECK(HasWords(L"edges edge", L"edge") && !HasWords(L"edges", L"edge") && !HasWords(L"x", L""));
}
void SomeAppsHideTheIsland() {
    const std::vector<std::wstring> apps = {L"rainbow six.exe", L"c:\\games\\one.exe", L"cs2", L"abc"};
    CHECK(HidesFor(apps, {L"D:\\Ubi\\RainbowSix.exe"}) && HidesFor(apps, {L"C:\\Games\\One.exe"}) && HidesFor(apps, {L"C:\\x\\cs2.exe"}));
    CHECK(!HidesFor(apps, {L"C:\\Other\\One.exe"}) && !HidesFor(apps, {L"C:\\x\\cs2launcher.exe", L"Rainbow Six"}));
    CHECK(HidesFor(apps, {L"", L"Rainbow Six Siege"}) && !HidesFor(apps, {L"", L"abc player"}) && !HidesFor(apps, {}));   // only its title is known
}
void IgnoredAppsAreRead() {
    CHECK((ParseAppNames(L" Firefox.exe, C:\\Apps\\VLC.exe ,,tiktok, ") == std::vector<std::wstring>{L"firefox", L"vlc", L"tiktok"}));
    CHECK(ParseAppNames(L"").empty());
}
// Real programs and windows, on a desktop with none: nothing is found, and nothing breaks.
void WindowsAreAsked() {
    const std::wstring own = ProgramPath(GetCurrentProcessId());
    CHECK(own.ends_with(L".exe") && ProgramPath(DWORD{0}).empty() && ProgramPath(HWND{nullptr}).empty());
    CHECK(FindWindowThat([](HWND) { return false; }) == nullptr && WindowTitle(nullptr).empty());
    CHECK(!IconOfApp(L"") && !IconOfApp(L"Not.There_x!App") && NameOfApp(L"Not.There_x!App").empty());
    CHECK(IconOfWindow(nullptr)->width >= 16);   // the one for any program
    wchar_t folder[MAX_PATH] = {};
    GetWindowsDirectoryW(folder, ARRAYSIZE(folder));
    const PixelsRef explorer = g_programIcons.Of(std::wstring(folder) + L"\\explorer.exe");
    CHECK(HasIcon(std::wstring(folder) + L"\\explorer.exe") && !HasIcon(L"") && !HasIcon(std::wstring(folder) + L"\\System32\\where.exe"));
    CHECK(explorer && explorer->width == kIconSide && explorer == g_programIcons.Of(std::wstring(folder) + L"\\explorer.exe"));
    Settings unplugged;
    unplugged.targetMonitor = 99;
    CHECK(GetMonitorDpiScale(nullptr) >= 1.0f && GetMonitorRefreshRate(PrimaryMonitor()) >= 24 && GetAnchorMonitorFor(unplugged) == PrimaryMonitor());
}

// An app that is closing: Windows still has its session, and answers nothing to every question. That is no error to catch.
struct PlaysOn : winrt::implements<PlaysOn, winrt::Windows::Media::Control::IGlobalSystemMediaTransportControlsSessionPlaybackInfo> {
    template <class T> using Maybe = winrt::Windows::Foundation::IReference<T>;
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackControls Controls() { return nullptr; }
    SessionStatus PlaybackStatus() { return SessionStatus::Playing; }
    Maybe<winrt::Windows::Media::MediaPlaybackType> PlaybackType() { return nullptr; }
    Maybe<winrt::Windows::Media::MediaPlaybackAutoRepeatMode> AutoRepeatMode() { return nullptr; }
    Maybe<double> PlaybackRate() { return nullptr; }
    Maybe<bool> IsShuffleActive() { return nullptr; }
};
struct GoneSession : winrt::implements<GoneSession, winrt::Windows::Media::Control::IGlobalSystemMediaTransportControlsSession> {
    template <class T> using Asked = winrt::Windows::Foundation::IAsyncOperation<T>;
    template <class E> using Handler = winrt::Windows::Foundation::TypedEventHandler<Session, E>;
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackInfo playback{nullptr};
    winrt::hstring id = L"Clock";
    int pauses = 0;
    winrt::hstring SourceAppUserModelId() { return id; }
    Asked<winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionMediaProperties> TryGetMediaPropertiesAsync() { return nullptr; }
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionTimelineProperties GetTimelineProperties() { return nullptr; }
    winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackInfo GetPlaybackInfo() { return playback; }
    Asked<bool> TryPlayAsync() { return nullptr; }
    Asked<bool> TryPauseAsync() { return ++pauses, nullptr; }
    Asked<bool> TryStopAsync() { return nullptr; }
    Asked<bool> TryRecordAsync() { return nullptr; }
    Asked<bool> TryFastForwardAsync() { return nullptr; }
    Asked<bool> TryRewindAsync() { return nullptr; }
    Asked<bool> TrySkipNextAsync() { return nullptr; }
    Asked<bool> TrySkipPreviousAsync() { return nullptr; }
    Asked<bool> TryChangeChannelUpAsync() { return nullptr; }
    Asked<bool> TryChangeChannelDownAsync() { return nullptr; }
    Asked<bool> TryTogglePlayPauseAsync() { return nullptr; }
    Asked<bool> TryChangeAutoRepeatModeAsync(winrt::Windows::Media::MediaPlaybackAutoRepeatMode) { return nullptr; }
    Asked<bool> TryChangePlaybackRateAsync(double) { return nullptr; }
    Asked<bool> TryChangeShuffleActiveAsync(bool) { return nullptr; }
    Asked<bool> TryChangePlaybackPositionAsync(int64_t) { return nullptr; }
    winrt::event_token TimelinePropertiesChanged(const Handler<winrt::Windows::Media::Control::TimelinePropertiesChangedEventArgs>&) { return {}; }
    void TimelinePropertiesChanged(const winrt::event_token&) noexcept {}
    winrt::event_token PlaybackInfoChanged(const Handler<winrt::Windows::Media::Control::PlaybackInfoChangedEventArgs>&) { return {}; }
    void PlaybackInfoChanged(const winrt::event_token&) noexcept {}
    winrt::event_token MediaPropertiesChanged(const Handler<winrt::Windows::Media::Control::MediaPropertiesChangedEventArgs>&) { return {}; }
    void MediaPropertiesChanged(const winrt::event_token&) noexcept {}
};
void APlayerThatIsClosingIsNoPlayer() {
    const Session gone = winrt::make<GoneSession>().as<Session>();
    CHECK(IdOf(gone) == L"Clock" && !IsPlaying(gone) && !IsPlaying(nullptr));
    CHECK(SourcesOf({gone}).size() == 1 && !SourcesOf({gone})[0].second && SessionToShow({gone}, gone, L"Clock") == gone);
    // Of several sessions of one app the clicks go to the one that is shown: the one that plays.
    const auto one = winrt::make_self<GoneSession>();
    one->playback = winrt::make<PlaysOn>().as<winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackInfo>();
    const Session playing = one.as<Session>();
    CHECK(SessionOf({gone, playing}, L"Clock") == playing && SessionOf({gone}, L"Clock") == gone && !SessionOf({gone, playing}, L"Other"));
    bool done = false;
    Polled poll;
    PlayerWatch watch;
    Tasks::Run([](PlayerWatch& w, const Session& session, Polled& to, bool& finished) -> Task<> {
        co_await w.ReadPlayer(session, to);
        CHECK(!co_await Answered(session.TryPauseAsync()));
        finished = true;
    }(watch, gone, poll, done));
    CHECK(WaitForSingleObject(Tasks::idle.get(), 5000) == WAIT_OBJECT_0 && done && !poll.media.available);
}
Session SessionFrom(const wchar_t* id, bool plays) {
    const auto made = winrt::make_self<GoneSession>();
    made->id = id;
    if (plays) made->playback = winrt::make<PlaysOn>().as<winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackInfo>();
    return made.as<Session>();
}
// Snipping Tool has a session for the recording it shows. It is no source, also when it is the one Windows calls current.
void SomeAppsAreNoPlayers() {
    const wchar_t* const kSnip = L"Microsoft.ScreenSketch_8wekyb3d8bbwe!App";
    CHECK(!IsPlayer(kSnip) && !IsPlayer(L"C:\\Windows\\System32\\SnippingTool.exe"));
    CHECK(!IsPlayer(L"com.riotgames.RiotGames.RiotClient") && !IsPlayer(L"C:\\Riot Games\\Riot Client\\RiotClientElectron\\Riot Client.exe"));
    CHECK(IsPlayer(L"Spotify.exe") && IsPlayer(L"Microsoft.ZuneMusic_8wekyb3d8bbwe!Microsoft.ZuneMusic") && IsPlayer(L"Clipchamp.Clipchamp_yxz26nhyzhsrt!App"));
    CHECK(IsPlayer(L""));   // one that doesn't say
    const Session snip = SessionFrom(kSnip, true), music = SessionFrom(L"Spotify.exe", false);
    const std::vector<Session> players = PlayersAmong({snip, music});
    CHECK(players.size() == 1 && players[0] == music && SourcesOf(players).size() == 1);
    CHECK(!PlayerOrNone(snip) && PlayerOrNone(music) == music && !PlayerOrNone(nullptr));
    // The paused player shows, though Windows names none that counts.
    CHECK(SessionToShow(players, PlayerOrNone(snip), L"") == music && !SessionToShow({}, PlayerOrNone(snip), L""));
}
// An ignored app that starts playing leaves the player that was there.
void AnIgnoredAppTakesNothingOver() {
    const auto kept = g_publishedSettings;
    const auto ignore = [](std::vector<std::wstring> names) {
        Settings settings;
        settings.mediaExpandBlocklist = std::move(names);
        g_publishedSettings = std::make_shared<Settings>(settings);
    };
    const Session music = SessionFrom(L"Spotify.exe", true), browser = SessionFrom(L"308046B0AF4A39CB", true);
    const auto sources = [](const Polled& poll) { return poll.sources ? poll.sources->size() : 99; };
    ignore({L"firefox"});   // by its name: the id has none
    PlayerWatch watch;
    Polled poll;
    CHECK(watch.PlayerOf({{music}}, music, poll) == music);
    CHECK(watch.PlayerOf({{music, browser}}, browser, poll) == music && sources(poll) == 1);
    CHECK(!watch.PlayerOf({{browser}}, browser, poll) && sources(poll) == 0);   // so the sleep timer leaves it alone too
    CHECK(!watch.PlayerOf(std::nullopt, browser, poll) && watch.PlayerOf(std::nullopt, music, poll) == music);
    ignore({L"308046b0"});
    CHECK(watch.PlayerOf({{music, browser}}, browser, poll) == music);
    ignore({L"a song"});    // the title of one: only what plays can say
    CHECK(watch.PlayerOf({{music, browser}}, browser, poll) == browser && sources(poll) == 2);
    CHECK(MediaExpandBlocked({.title = L"A Song", .sourceName = L"Firefox"}) && !MediaExpandBlocked({.title = L"Another", .sourceName = L"Firefox"}));
    // A site is named by its window, unless another tab is in front there.
    ignore({L"youtube", L"tiktok"});
    const HWND a = reinterpret_cast<HWND>(1), b = reinterpret_cast<HWND>(2);
    const auto blocked = [](std::vector<MediaWindow> windows) { return MediaExpandBlocked({.title = L"A Song", .sourceName = L"Firefox", .sourceTitle = TitleNaming(windows, L"A Song")}); };
    CHECK(blocked({{a, L"News"}, {b, L"A Song - YouTube \u2014 Mozilla Firefox"}}) && blocked({{a, L"A Song | TikTok"}}));
    CHECK(!blocked({{a, L"Another - YouTube"}, {b, L"A Song - My Radio"}}) && !blocked({{a, L"Another - YouTube"}}) && !blocked({}));
    CHECK(!MediaExpandBlocked({.title = L"A Song", .sourceName = L"Spotify"}));
    g_publishedSettings = kept;
}

// What Windows gives when it is asked for the players.
struct PretendManager : winrt::implements<PretendManager, winrt::Windows::Media::Control::IGlobalSystemMediaTransportControlsSessionManager> {
    template <class E> using Handler = winrt::Windows::Foundation::TypedEventHandler<SessionManager, E>;
    std::vector<Session> sessions;
    Session GetCurrentSession() { return sessions.front(); }
    winrt::Windows::Foundation::Collections::IVectorView<Session> GetSessions() { return winrt::single_threaded_vector(std::vector(sessions)).GetView(); }
    winrt::event_token CurrentSessionChanged(const Handler<winrt::Windows::Media::Control::CurrentSessionChangedEventArgs>&) { return {}; }
    void CurrentSessionChanged(const winrt::event_token&) noexcept {}
    winrt::event_token SessionsChanged(const Handler<winrt::Windows::Media::Control::SessionsChangedEventArgs>&) { return {}; }
    void SessionsChanged(const winrt::event_token&) noexcept {}
};
// As the sleep timer does it: all that an app has, and nothing of any other.
void OnlyTheNamedPlayersArePaused() {
    const auto manager = winrt::make_self<PretendManager>();
    std::vector<winrt::com_ptr<GoneSession>> made;
    for (const wchar_t* id : {L"Spotify.exe", L"Chrome", L"Chrome", L"Ignored"}) {
        made.push_back(winrt::make_self<GoneSession>());
        made.back()->id = id;
        manager->sessions.push_back(made.back().as<Session>());
    }
    g_mediaCmdManager = manager.as<SessionManager>();
    PausePlayers({L"Spotify.exe", L"Chrome"});
    CHECK(WaitForSingleObject(Tasks::idle.get(), 5000) == WAIT_OBJECT_0);
    CHECK(made[0]->pauses == 1 && made[1]->pauses == 1 && made[2]->pauses == 1 && made[3]->pauses == 0);
    PausePlayers({});
    CHECK(WaitForSingleObject(Tasks::idle.get(), 5000) == WAIT_OBJECT_0 && made[0]->pauses == 1);
    g_mediaCmdManager = nullptr;
}
// Asked again, it is the same sessions: not one that the same app has begun since, unless it took the place of the others.
void TheSameSessionsAreAskedAgain() {
    const auto manager = winrt::make_self<PretendManager>();
    const auto begin = [&] {
        const auto made = winrt::make_self<GoneSession>();
        made->id = L"Chrome";
        made->playback = winrt::make<PlaysOn>().as<winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackInfo>();
        manager->sessions.push_back(made.as<Session>());
        return made;
    };
    const auto pause = [](bool again) {
        PausePlayers({L"Chrome"}, again);
        CHECK(WaitForSingleObject(Tasks::idle.get(), 5000) == WAIT_OBJECT_0);
    };
    const auto one = begin(), two = begin();
    g_mediaCmdManager = manager.as<SessionManager>();
    pause(false);
    const auto later = begin();
    pause(true);
    CHECK(one->pauses == 2 && two->pauses == 2 && later->pauses == 0);
    one->playback = two->playback = nullptr;   // closed
    manager->sessions.erase(manager->sessions.begin(), manager->sessions.begin() + 2);
    pause(true);
    CHECK(one->pauses == 2 && two->pauses == 2 && later->pauses == 1);
    pause(false);   // the next time it is one like any other
    CHECK(later->pauses == 2);
    g_mediaCmdManager = nullptr;
}

int main() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    PlayersHaveTheirNames();
    SomeOfThemAreBrowsers();
    AProgramBelongsToItsPlayer();
    TheSongsWindowNamesTheSite();
    WordsStandAlone();
    SomeAppsHideTheIsland();
    IgnoredAppsAreRead();
    WindowsAreAsked();
    APlayerThatIsClosingIsNoPlayer();
    SomeAppsAreNoPlayers();
    AnIgnoredAppTakesNothingOver();
    OnlyTheNamedPlayersArePaused();
    TheSameSessionsAreAskedAgain();
    std::printf(g_failures ? "%d check(s) failed\n" : "all player tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
