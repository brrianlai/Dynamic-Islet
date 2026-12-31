// Finds the lyrics of the song that is playing, while somebody looks at them.
namespace Lyrics {

std::atomic<double> g_lyricsShownAt{0.0};
bool LyricsShowing(double now) { return now - g_lyricsShownAt.load(std::memory_order_relaxed) < 3.0; }
// Window thread, whenever they are drawn. Wakes the lyrics task when they come up, and for another song.
void LyricsOnScreen(const AppState& state, double now) {
	static std::wstring title, artist, album;
	static int64_t end = 0;
	const auto& media = *state.media;
	const bool another = media.title != title || media.artist != artist || media.albumTitle != album || media.endTicks != end;
	if (another) title = media.title, artist = media.artist, album = media.albumTitle, end = media.endTicks;
	if (now - g_lyricsShownAt.exchange(now, std::memory_order_relaxed) > 1.0 || another) g_lyricsWake.Set();
}

class LyricsWatch {
   public:
	using Ask = Task<Answer> (*)(Wanted);
	explicit LyricsWatch(std::wstring folder, Ask ask = AskLrclib) : cache_(std::move(folder)), ask_(ask) {}

	// Returns how long until the next look, in ms, or Signal::kForGood when something else has to happen first.
	Task<int> Look() {
		const auto settings = CurrentSettings();
		cache_.Allow(static_cast<uint64_t>(std::max(0, settings->lyricsCacheMaxMB)) * 1024 * 1024);
		cache_.ClearIfAsked();
		int wait = Signal::kForGood;
		if ((settings->collapsedLyrics || settings->lyricsButton) && settings->media && LyricsShowing(NowSeconds())) wait = co_await Follow();
		cache_.CleanUpWhenDue(NowSeconds());   // last, so that a song never waits for it
		co_return wait;
	}

   private:
	static constexpr int kAtOnce = 1;

	static std::optional<Wanted> Playing() {
		const auto state = CurrentState();
		const auto& media = *state->media;
		if (!media.available || media.title.empty()) return {};
		return Wanted{.title = media.title, .artist = media.artist, .album = media.albumTitle,
					  .seconds = media.endTicks > 0 ? static_cast<int>(SecondsOf(media.endTicks) + 0.5) : 0};
	}

	Task<int> Follow() {
		std::optional<Wanted> song = Playing();
		if (!song) {
			if (!last_.title.empty()) PostEvent(LyricsCleared{});
			last_ = {};
			failures_ = 0;
			retryAt_ = 0.0;
			old_ = false;
			co_return Signal::kForGood;
		}
		const Compared with = Compare(*song);
		if (with == Compared::Unclear) co_return kStreamMs;
		const bool again = with == Compared::Same;
		if (again) {
			if (retryAt_ <= 0.0) co_return Signal::kForGood;
			if (const double left = retryAt_ - NowSeconds(); left > 0.0) co_return static_cast<int>(left * 1000.0) + 1;
		} else {
			failures_ = 0;
			old_ = false;
			if (song->seconds > 0 && Kept(*song)) co_return kAtOnce;
			// Title, artist, and length don't always change together, so LRCLIB is asked once they have settled.
			if (co_await Pause(1500)) co_return kAtOnce;
			song = Playing();
			if (!song) co_return kAtOnce;
		}
		if (old_ || !Kept(*song)) co_await LookUp(std::move(*song), again);
		co_return kAtOnce;
	}

	// The song now against the one that was looked up last. Another version of it can have the same title and artist, so
	// the album and the length count as well. Those can come late, and are then only noted.
	enum class Compared { Same, Another, Unclear };
	static constexpr int kStreamMs = 15000;
	Compared Compare(const Wanted& song) {
		if (song.title != last_.title || song.artist != last_.artist) return Compared::Another;
		if (last_.album.empty()) last_.album = song.album;
		if (last_.seconds <= 0) last_.seconds = song.seconds, lastAt_ = NowSeconds();
		if (!song.album.empty() && KeyPart(song.album) != KeyPart(last_.album)) return Compared::Another;
		if (KeyOf(song).SecondsFrom(KeyOf(last_))) return Compared::Same;
		// A live stream gets longer as it plays. What is another version after all is found out a little later.
		return GrowsAsItPlays(song.seconds - last_.seconds, NowSeconds() - lastAt_) ? Compared::Unclear : Compared::Another;
	}
	static bool GrowsAsItPlays(int by, double after) { return by > 0 && std::fabs(by - after) <= 10.0; }

	static SongKey KeyOf(const Wanted& song) { return SongKey::Of(song.title, song.artist, song.album, song.seconds); }
	void Handled(const Wanted& song) {
		retryAt_ = 0.0;
		last_ = song;
		lastAt_ = NowSeconds();
	}

	bool Kept(const Wanted& song) {
		const SongKey key = KeyOf(song);
		auto kept = cache_.Find(key, song.title, song.artist);
		if (!kept) return false;
		Wh_Log(L"Lyrics: found in the cache.");
		Handled(song);
		if (kept->askAgain && !cache_.HasNone(key, NowSeconds())) {
			old_ = true;
			retryAt_ = NowSeconds() + 1.5;   // when the details have settled
		}
		PostEvent(LyricsChanged{std::move(kept->lyrics)});
		return true;
	}

	Task<> LookUp(Wanted song, bool again) {
		Handled(song);
		const SongKey key = KeyOf(song);
		State lyrics{.matchedTitle = song.title, .matchedArtist = song.artist};
		const bool old = std::exchange(old_, false);   // the words are on screen: only better ones take their place
		if (const auto none = cache_.HasNone(key, NowSeconds())) {
			if (old) co_return;
			Wh_Log(L"Lyrics: there were none a while ago.");
			lyrics.instrumental = none->instrumental;
			PostEvent(LyricsChanged{std::move(lyrics)});
			co_return;
		}
		if (!again) {
			lyrics.fetching = true;
			PostEvent(LyricsChanged{lyrics});
			lyrics.fetching = false;
		}
		Wh_Log(L"Lyrics: requesting (attempt %d).", failures_ + 1);
		Answer answer = co_await ask_(std::move(song));
		if (answer.over && !answer.lyrics.synced) {   // should it come back, it is asked for from the start
			last_ = {};
			co_return;
		}
		if (answer.lyrics) {
			failures_ = 0;
			lyrics.hasData = true;
			lyrics.synced = answer.lyrics.synced;
			lyrics.lines = LyricsLines(std::move(answer.lyrics.lines));
			// Not if the search was cut short: there may still be lyrics with times.
			if (lyrics.synced || answer.heard) cache_.Keep(key, lyrics);
		} else if (answer.heard) {
			failures_ = 0;
			lyrics.instrumental = answer.lyrics.instrumental;
			cache_.KeepNone(key, NowSeconds(), lyrics.instrumental);
			Wh_Log(L"Lyrics: none available for this track.");
		} else if (!old) {
			static constexpr double kWaits[] = {4.0, 10.0, 30.0, 60.0};
			retryAt_ = NowSeconds() + kWaits[std::min(failures_, 3)];
			lyrics.fetching = ++failures_ < 3;   // after that it says that there are none, and goes on trying
			Wh_Log(L"Lyrics: request failed (#%d), retrying later.", failures_);
		}
		if (!old || lyrics.synced) PostEvent(LyricsChanged{std::move(lyrics)});
	}

	Cache cache_;
	Ask ask_;
	Wanted last_;                   // the song that was looked up last
	double lastAt_ = 0.0;           // when it had that length
	double retryAt_ = 0.0;          // 0: no need to
	int failures_ = 0;
	bool old_ = false;              // its kept lyrics are shown, and asked for again
};

Task<> LyricsTask() {
	if (co_await Pause(3000)) co_return;
	LyricsWatch watch(CacheFolderPath());
	while (!Tasks::Stopping()) {
		const int wait = co_await watch.Look();
		co_await g_lyricsWake.Wait(wait);
	}
}

}
