// Media commands
//
// Every transport command and seek, in order, on a session manager that is kept, so a click doesn't wait for a new one.
namespace Media {

SessionManager g_mediaCmdManager{nullptr};   // the queue's own

// Resolves the SMTC session matching the island's current media source, falling
// back to what Windows reports as the current session, if that is a player. On g_playerWork only.
Task<Session> ResolveMediaSession() {
    for (const bool again : {false, true}) {
        if (!g_mediaCmdManager) g_mediaCmdManager = co_await Answered(SessionManager::RequestAsync());
        if (!g_mediaCmdManager) co_return nullptr;
        try {
            const std::wstring currentAumid = CurrentState()->media->sourceAppUserModelId;
            if (!currentAumid.empty()) {
                if (const Session its = SessionOf(SessionsOf(g_mediaCmdManager).value_or(std::vector<Session>()), currentAumid)) co_return its;
            }
            co_return PlayerOrNone(g_mediaCmdManager.GetCurrentSession());
        } catch (...) {
            g_mediaCmdManager = nullptr;   // the kept one no longer answers
            if (again) throw;
        }
    }
    co_return nullptr;
}

// Asks the player for something: `command` gets its session and returns a Task<>. Through the player's own media session
// only: with none there is nothing to control, so nothing is sent, no simulated media keys either. `lookAfter`: the media
// task looks at once what came of it, also when it failed.
template <class Command>
void AskPlayer(Command command, bool lookAfter = false) {
    g_playerWork.Post([command, lookAfter]() -> Task<> {
        const auto look = wil::scope_exit([&] { if (lookAfter) g_mediaWake.Set(); });
        if (const Session session = co_await ResolveMediaSession()) co_await command(session);
    });
}

// The effects of a click or a seek (events.cpp).
void MovePlayer(int64_t position) {
    AskPlayer([position](Session session) -> Task<> { co_await Answered(session.TryChangePlaybackPositionAsync(position)); });
}
void SwitchShuffle(bool on) {
    AskPlayer([on](Session session) -> Task<> { co_await Answered(session.TryChangeShuffleActiveAsync(on)); }, true);
}
void SwitchRepeat(int mode) {
    AskPlayer([mode](Session session) -> Task<> {
        co_await Answered(session.TryChangeAutoRepeatModeAsync(static_cast<winrt::Windows::Media::MediaPlaybackAutoRepeatMode>(mode)));
    }, true);
}
void SendTransport(Button button) {
    AskPlayer([button](Session session) -> Task<> {
        const bool ok = button == Button::Previous ? co_await Answered(session.TrySkipPreviousAsync())
                      : button == Button::Next     ? co_await Answered(session.TrySkipNextAsync())
                                                   : co_await Answered(session.TryTogglePlayPauseAsync());
        if (!ok) Wh_Log(L"Media transport command %d was refused by the session.", static_cast<int>(button));
    });
}
void PausePlayer() {
    AskPlayer([](Session session) -> Task<> { co_await Answered(session.TryPauseAsync()); }, true);
}

// Window thread. Shows the new position at once.
void SeekTicks(int64_t position) { Send(Seeked{position, static_cast<int64_t>(GetTickCount64())}); }
// A click on one of the player's buttons. For a browser video, the outer two jump back or forward 10 seconds instead.
void Press(Button button) {
    const auto state = CurrentState();
    const State& media = *state->media;
    if ((button == Button::Previous || button == Button::Next) && UsesSeekButtons(media)) {
        const double sec = ShownPositionSec(media) + (button == Button::Previous ? -10.0 : 10.0);
        return SeekTicks(std::clamp<int64_t>(static_cast<int64_t>(sec * kTicksPerSecond), 0, media.endTicks));
    }
    Send(Pressed{button});
}

// Opens the window the media plays in, minimized or not. It only ever brings up a player that is already running.
void OpenRelevantApp() {
    const auto state = CurrentState();
    const State& media = *state->media;
    const std::wstring& source = media.sourceAppUserModelId;
    const HWND target = ChooseMediaWindow(MediaWindowsOf(source), media.title, media.artist, SeenMediaWindow(source));
    if (!target) return;
    if (IsIconic(target)) ShowWindowAsync(target, SW_RESTORE);
    SetForegroundWindow(target);
}

}  // namespace Media
