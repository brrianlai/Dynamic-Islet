// Media commands
//
// Every transport command and seek, in order, on a session manager that is kept, so a click doesn't wait for a new one.
namespace Media {

SessionManager g_mediaCmdManager{nullptr};   // the queue's own

// `player`'s session, by its app id: with that one gone, none, as a command meant for it is for no other. Without an id,
// the island's media source, or else the one Windows calls current, if that is a player. On g_playerWork only.
Task<Session> ResolveMediaSession(std::wstring player) {
	for (const bool again : {false, true}) {
		if (!g_mediaCmdManager) g_mediaCmdManager = co_await Answered(SessionManager::RequestAsync());
		if (!g_mediaCmdManager) co_return nullptr;
		try {
			const Session current = PlayerOrNone(g_mediaCmdManager.GetCurrentSession());
			const std::wstring wanted = player.empty() ? CurrentState()->media->sourceAppUserModelId : player;
			const Session its = wanted.empty() ? nullptr : SessionOf(SessionsOf(g_mediaCmdManager).value_or(std::vector<Session>()), wanted);
			co_return its || !player.empty() ? its : current;
		} catch (...) {
			g_mediaCmdManager = nullptr;   // the kept one no longer answers
			if (again) throw;
		}
	}
	co_return nullptr;
}

// `command` gets the player's session and returns a Task<>. Without a session, nothing is sent, and no media keys are
// simulated. `lookAfter`: the media task looks at once what came of it, also when it failed.
template <class Command>
void AskPlayer(const std::wstring& player, Command command, bool lookAfter = false) {
	g_playerWork.Post([player, command, lookAfter]() -> Task<> {
		const auto look = wil::scope_exit([&] { if (lookAfter) g_mediaWake.Set(); });
		if (const Session session = co_await ResolveMediaSession(player)) co_await command(session);
	});
}

// Also refused without an answer, or with the player gone.
void MovePlayer(const SeekTo& seek) {
	g_playerWork.Post([seek]() -> Task<> {
		auto refused = wil::scope_exit([&] { PostEvent(seek.ifRefused); });
		const Session session = co_await ResolveMediaSession(seek.player);
		if (session && co_await Answered(session.TryChangePlaybackPositionAsync(seek.position))) refused.release();
	});
}
void SwitchShuffle(const std::wstring& player, bool on) {
	AskPlayer(player, [on](Session session) -> Task<> { co_await Answered(session.TryChangeShuffleActiveAsync(on)); }, true);
}
void SwitchRepeat(const std::wstring& player, int mode) {
	AskPlayer(player, [mode](Session session) -> Task<> {
		co_await Answered(session.TryChangeAutoRepeatModeAsync(static_cast<winrt::Windows::Media::MediaPlaybackAutoRepeatMode>(mode)));
	}, true);
}
void SendTransport(const std::wstring& player, Button button) {
	AskPlayer(player, [button](Session session) -> Task<> {
		const bool ok = button == Button::Previous ? co_await Answered(session.TrySkipPreviousAsync())
					  : button == Button::Next     ? co_await Answered(session.TrySkipNextAsync())
												   : co_await Answered(session.TryTogglePlayPauseAsync());
		if (!ok) Wh_Log(L"Media transport command %d was refused by the session.", static_cast<int>(button));
	});
}
// On g_playerWork only.
Task<std::vector<Session>> AllSessions() {
	for (const bool again : {false, true}) {
		if (!g_mediaCmdManager) g_mediaCmdManager = co_await Answered(SessionManager::RequestAsync());
		if (!g_mediaCmdManager) break;
		if (auto sessions = SessionsOf(g_mediaCmdManager)) co_return std::move(*sessions);
		g_mediaCmdManager = nullptr;   // the kept one no longer answers
		if (again) break;
	}
	co_return std::vector<Session>();
}
std::vector<Session> g_askedToPause;   // on g_playerWork only
// By their ids. `again`: only the sessions that were asked before, as the app may have begun another since. If they have
// all closed, as some do between two songs, those that took their place.
void PausePlayers(const std::vector<std::wstring>& players, bool again = false) {
	g_playerWork.Post([players, again]() -> Task<> {
		const auto look = wil::scope_exit([] { g_mediaWake.Set(); });
		// Not in the loop's own line: compiled ahead, as for the tests, Windhawk's compiler makes something of that which crashes.
		const std::vector<Session> sessions = co_await AllSessions();
		std::vector<Session> asked;
		if (again) std::ranges::copy_if(g_askedToPause, std::back_inserter(asked), [&](const Session& session) { return IsThere(session) && std::ranges::contains(players, IdOf(session)); });
		const std::vector<Session> before = asked;
		std::ranges::copy_if(sessions, std::back_inserter(asked), [&](const Session& session) {
			const std::wstring id = IdOf(session);
			return std::ranges::contains(players, id) && !std::ranges::contains(before, id, IdOf);
		});
		g_askedToPause = asked;
		for (const Session& session : asked) {
			try {
				co_await Answered(session.TryPauseAsync());
			} catch (...) {}   // gone meanwhile
		}
	});
}

// Window thread. Shows the new position at once.
void SeekTicks(int64_t position) { Send(Seeked{position, static_cast<int64_t>(GetTickCount64())}); }
// For a browser video, the outer two jump back or forward 10 seconds instead.
void Press(Button button) {
	const auto state = CurrentState();
	const State& media = *state->media;
	if ((button == Button::Previous || button == Button::Next) && UsesSeekButtons(media)) {
		const double sec = ShownPositionSec(media) + (button == Button::Previous ? -10.0 : 10.0);
		return SeekTicks(std::clamp<int64_t>(static_cast<int64_t>(sec * kTicksPerSecond), 0, media.endTicks));
	}
	Send(Pressed{button});
}

// Brings up the window the media plays in. It never starts a player.
void OpenRelevantApp() {
	const auto state = CurrentState();
	const State& media = *state->media;
	const std::wstring& source = media.sourceAppUserModelId;
	const HWND target = ChooseMediaWindow(MediaWindowsOf(source), media.title, media.artist, SeenMediaWindow(source));
	if (target) BringToFront(target);
}

}
