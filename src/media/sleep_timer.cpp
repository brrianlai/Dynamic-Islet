// Sleep timer
//
// Pauses everything that plays after a set time, or the player when its current song ends. Checked by the loop (same thread as the menu), also
// while the island is hidden.
namespace Media {

double g_sleepAt = 0.0;             // NowSeconds() to pause at; 0 = off

// Pauses a moment before the current song ends, so nothing of the next one is heard. A skip moves it to the song that
// plays then. If the next song begins all the same, it pauses that. Without music for a while, it is off, so that it
// never stops a song that is started later. Plain logic (tests/tools_test.cpp).
class SongEnd {
   public:
	void Set(const State& media, int64_t tick) {
		*this = {};
		on_ = !media.title.empty();
		Look(media, tick);
		skips_ = media.skips.at;
		heardAt_ = tick;
	}
	void Clear() { *this = {}; }
	bool On() const { return on_; }

	// `tick` as in GetTickCount64. True once: now is the time.
	bool Step(const State& media, int64_t tick) {
		if (!on_) return false;
		if (playing_) heardAt_ = tick;   // until now: nobody may have asked for a while
		const bool here = media.available && !media.title.empty(), playing = here && media.playing.reported;
		if (playing && media.title == title_ && media.endTicks > 0 && std::fabs(LeftOf(media, tick)) <= kEarly) return Clear(), true;
		if (std::exchange(skips_, media.skips.at) != media.skips.at) skippedAt_ = tick;
		const double left = Left(tick);
		const bool another = here && media.title != title_;
		const bool back = here && !another && media.seeks == seeks_ && left <= kAtEnd && LeftOf(media, tick) > left + 5.0;
		// One song fades into the next some seconds early.
		if (another ? left <= kFading && tick - skippedAt_ > kMomentMs : playing_ && end_ > 0 && left <= kAtEnd && (!playing || back)) endedAt_ = tick;
		// Between two songs, there may be nothing for a moment.
		if (endedAt_ > 0) {
			if (tick - endedAt_ > kMomentMs) return Clear(), false;
			if (playing && (another || back || !playing_)) return Clear(), true;
		} else if (tick - heardAt_ > (here_ ? 5 * 60 * 1000 : kMomentMs)) {
			return Clear(), false;
		}
		if (playing) heardAt_ = tick;
		here_ = here;
		if (here) Look(media, tick);
		playing_ = playing;
		return false;
	}

	// How many seconds until it has to be asked again, if nothing about the player changes.
	double NextLook(const State& media, int64_t tick) const {
		if (!on_ || !media.playing.reported || media.endTicks <= 0) return kForever;
		const double left = LeftOf(media, tick);
		return left > 0.0 ? std::max(0.0, left - 0.5 * kEarly) : kForever;
	}

   private:
	static constexpr int64_t kMomentMs = 5000;   // how long nothing may play between two songs, and a skip counts
	static constexpr double kEarly = 0.8;   // seconds
	static constexpr double kAtEnd = 3.0, kFading = 15.0;
	static double LeftOf(const State& media, int64_t tick) {
		if (media.endTicks <= 0) return 0.0;   // no length given: any end will do
		return SecondsOf(media.endTicks - media.positionTicks) / media.rate - (media.playing.reported ? static_cast<double>(tick - media.lastUpdatedTicks) / 1000.0 : 0.0);
	}
	// Of the song as it was last seen.
	double Left(int64_t tick) const { return left_ - (playing_ ? static_cast<double>(tick - lookedAt_) / 1000.0 : 0.0); }
	void Look(const State& media, int64_t tick) {
		title_ = media.title;
		end_ = media.endTicks;
		seeks_ = media.seeks;
		left_ = LeftOf(media, tick);
		lookedAt_ = tick;
		playing_ = media.playing.reported;
	}

	bool on_ = false, playing_ = false, here_ = true;
	std::wstring title_;
	int64_t end_ = 0, lookedAt_ = 0, heardAt_ = 0, endedAt_ = 0, skippedAt_ = -10000;
	int seeks_ = 0;
	double left_ = 0.0, skips_ = 0.0;
};
SongEnd g_songEnd;

// The ids of those that play. An app the settings ignore is never among them, as the island doesn't know it (PlayerWatch).
std::vector<std::wstring> PlayersThatPlay(const AppState& app) {
	std::vector<std::wstring> ids;
	if (app.media->playing.reported) ids.push_back(app.media->sourceAppUserModelId);
	for (const SourceInfo& source : *app.mediaSources) if (source.playing && !std::ranges::contains(ids, source.aumid)) ids.push_back(source.aumid);
	return ids;
}

// Asks the player to pause, or all that play, and again those that play on: between two songs one may not listen. Not one whose
// play button the user has pressed. What is started after the first time is left alone, as is a player that has paused and plays again.
class PauseForSleep {
   public:
	void Start(const AppState& app, double now, bool all) {
		players_ = all ? PlayersThatPlay(app) : std::vector{app.media->sourceAppUserModelId};
		tries_ = 0;
		Ask(now);
	}
	// True: ask now.
	bool Step(const AppState& app, double now) {
		if (tries_ == 0) return false;
		const auto playing = PlayersThatPlay(app);
		const bool pressed = app.media->playing.wantedAt > startedAt_;
		std::erase_if(players_, [&](const std::wstring& id) { return !std::ranges::contains(playing, id) || (pressed && id == app.media->sourceAppUserModelId); });
		if (players_.empty()) return tries_ = 0, false;
		if (now < askedAt_ + kWait) return false;
		if (tries_ >= kTries) return tries_ = 0, false;
		Ask(now);
		return true;
	}
	const std::vector<std::wstring>& Players() const { return players_; }
	double NextLook(double now) const { return tries_ ? std::max(0.0, askedAt_ + kWait - now) : kForever; }

   private:
	static constexpr double kWait = 1.5;   // seconds
	static constexpr int kTries = 4;
	void Ask(double now) {
		if (tries_++ == 0) startedAt_ = now;
		askedAt_ = now;
	}
	std::vector<std::wstring> players_;   // those that haven't paused yet, by their ids
	int tries_ = 0;
	double startedAt_ = 0.0, askedAt_ = 0.0;
};
PauseForSleep g_sleepPause;

void PauseForSleepTimer(const AppState& app, bool all) {
	Wh_Log(L"Sleep timer: pausing");
	g_sleepPause.Start(app, NowSeconds(), all);
	PausePlayers(g_sleepPause.Players());
}
double SecondsToSleep(const State& media, double now) {
	return std::min({g_sleepAt > 0.0 ? std::max(0.0, g_sleepAt - now) : kForever, g_songEnd.NextLook(media, static_cast<int64_t>(GetTickCount64())),
					 g_sleepPause.NextLook(now)});
}

void CheckSleepTimer(const AppState& app, double now) {
	if (g_sleepPause.Step(app, now)) PausePlayers(g_sleepPause.Players(), true);
	if (g_sleepAt > 0.0 && now >= g_sleepAt) {
		g_sleepAt = 0.0;
		if (!PlayersThatPlay(app).empty()) PauseForSleepTimer(app, true);
	}
	if (g_songEnd.Step(*app.media, static_cast<int64_t>(GetTickCount64()))) PauseForSleepTimer(app, false);
}

}
