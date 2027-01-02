namespace Reducer {

bool SameTrack(const Media::State& a, const Media::State& b) {
	return a.title == b.title && a.artist == b.artist && a.sourceAppUserModelId == b.sourceAppUserModelId;
}

// Where the clock is then, which for a song without a length may be past its end.
int64_t PositionAt(const Media::State& media, int64_t tick) {
	return media.positionTicks + (media.playing.reported ? static_cast<int64_t>(static_cast<double>(tick - media.lastUpdatedTicks) * kTicksPerMs * media.rate) : 0);
}

// Another song, or the same one from the top: on repeat, or as another release with the same names.
bool BeganAnew(const Media::State& before, const Media::State& now, int64_t tick) {
	if (!SameTrack(before, now)) return true;
	if (!before.albumTitle.empty() && !now.albumTitle.empty() && before.albumTitle != now.albumTitle) return true;
	constexpr int64_t kStart = 10 * kTicksPerSecond, kBack = 5 * kTicksPerSecond;
	const int64_t at = PositionAt(now, tick);
	return at < kStart && PositionAt(before, tick) - at > kBack;
}

// Whether this song seems to be over and on again, which the next report will tell. Until then, `run` is still the one before.
bool MayHaveBegunAgain(const AppState& app, int64_t tick) {
	constexpr int64_t kStart = 10 * kTicksPerSecond, kEnd = 3 * kTicksPerSecond;
	const int64_t seen = app.report.pendingSeek;
	return seen >= 0 && seen < kStart && PositionAt(*app.media, tick) >= app.media->endTicks - kEnd;
}

// Some players (notably the Spotify desktop app) refresh their timestamp without moving the position, which looks like
// a jump backwards. Hold off until a second poll confirms a real seek. When the report agrees with the running clock,
// its anchor stays, so an uneventful poll changes nothing. False when the position is now the player's.
bool FoldTimeline(AppState& app, Media::Polled& poll) {
	constexpr int64_t kJitterTicks = 15000000LL;    // 1.5 s
	constexpr int64_t kConfirmTicks = 5000000LL;    // 0.5 s
	const Media::State& cur = *app.media;
	Media::Report& core = app.report;
	Media::State& next = poll.media;
	next.lastUpdatedTicks = poll.tick;

	const int64_t reported = next.positionTicks;
	const auto since = [&poll](int64_t tick, double rate) { return static_cast<int64_t>(static_cast<double>(poll.tick - tick) * kTicksPerMs * rate); };
	const int64_t predicted = PositionAt(cur, poll.tick);
	const bool sameSong = SameTrack(cur, next) && cur.endTicks == next.endTicks;
	const bool sameClock = sameSong && cur.playing.reported == next.playing.reported && cur.rate == next.rate;
	const bool sameReport = poll.stamp == core.stamp && poll.rawPosition == core.rawPosition;
	bool keep = sameClock && reported == cur.positionTicks;
	// Paused, playing again or at another speed, it goes on from where it is, until the player says where that was.
	const bool goesOn = sameSong && !sameClock && sameReport && next.endTicks > 0;
	if (goesOn) next.positionTicks = std::min(predicted, next.endTicks);

	if (sameClock && next.endTicks > 0 && core.pendingSeek < 0 && sameReport) {
		// A player may publish the same position for minutes. Keep our running clock until the session actually
		// changes.
		keep = true;
	} else if (sameClock && next.playing.reported && next.endTicks > 0 && reported < next.endTicks &&
			   reported < predicted - kJitterTicks) {
		const int64_t expected = core.pendingSeek + since(core.pendingSeekTick, next.rate);
		const bool confirmed = core.pendingSeek >= 0 && (std::abs(reported - expected) < kConfirmTicks || sameReport);
		if (confirmed) {
			core.pendingSeek = -1;
		} else {
			core.pendingSeek = reported;
			core.pendingSeekTick = poll.tick;
			keep = true;
		}
	} else {
		core.pendingSeek = -1;
	}
	if (keep) {
		next.positionTicks = cur.positionTicks;
		next.lastUpdatedTicks = cur.lastUpdatedTicks;
	}
	return keep || goesOn;
}

Outcome Apply(AppState& app, Media::Polled&& poll, double now) {
	Outcome out;
	const Media::State& cur = *app.media;
	Media::State& next = poll.media;
	if (!poll.hasTimeline || !FoldTimeline(app, poll)) app.report.firstSeek = 0;
	app.report.rawPosition = poll.rawPosition;
	app.report.stamp = poll.stamp;

	// A switch the user asked for is not a new track: it must not open the island.
	const bool sourceChanged = next.sourceAppUserModelId != cur.sourceAppUserModelId;
	const bool userSwitch = poll.userSwitch && sourceChanged && !cur.sourceAppUserModelId.empty();
	const bool audible = next.playing.reported && !next.title.empty();
	const bool started = audible && !cur.playing.reported;
	const bool songChanged = next.title != cur.title || next.artist != cur.artist;
	next.titleChangedAt = cur.titleChangedAt;
	if (!userSwitch && audible && (started || songChanged || sourceChanged || next.albumTitle != cur.albumTitle)) {
		next.titleChangedAt = now;
	}
	out.newTrack = !userSwitch && audible && (started || songChanged);
	next.songStartedAt = songChanged ? -1.0 : cur.songStartedAt;
	if (audible && next.songStartedAt < 0.0) next.songStartedAt = now;

	if (!next.sourceIcon && !sourceChanged) {
		next.sourceIcon = cur.sourceIcon;
		next.sourceIconGeneration = cur.sourceIconGeneration;
	}
	// What was clicked stays until the player agrees. Another player knows nothing of it.
	const auto fold = [now, sourceChanged](auto& to, const auto& from, double patience) {
		if (sourceChanged) return;
		const auto reported = to.reported;
		to = from;
		to.Report(reported, now, patience);
	};
	fold(next.playing, cur.playing, Media::kPlayPatience);
	fold(next.shuffle, cur.shuffle, Media::kModePatience);
	fold(next.repeat, cur.repeat, Media::kModePatience);
	next.skips = cur.skips;
	next.seeks = cur.seeks;
	next.run = cur.run + (BeganAnew(cur, next, poll.tick) ? 1 : 0);
	if (next != cur) {
		app.media.Set(std::move(next));
		out.changed = true;
	}
	if (poll.sources && *poll.sources != *app.mediaSources) {
		app.mediaSources.Set(std::move(*poll.sources));
		out.changed = true;
	}
	return out;
}

Outcome Apply(AppState& app, Media::Seeked&& e, double) {
	Media::State& media = app.media.Edit();
	Media::Report& core = app.report;
	const int64_t before = std::min(PositionAt(media, e.tick), media.endTicks);
	media.positionTicks = e.position;
	media.lastUpdatedTicks = e.tick;
	++media.seeks;
	++core.lastSeek;
	if (core.firstSeek == 0) core.firstSeek = core.lastSeek;
	return {.changed = true, .effects = {Media::SeekTo{media.sourceAppUserModelId, e.position, {core.lastSeek, e.position - before}}}};
}

// The clock goes on from where it would be without that seek. Answers come in order, and a later seek may still be made.
Outcome Apply(AppState& app, Media::SeekRefused&& e, double) {
	Media::Report& core = app.report;
	if (core.firstSeek == 0 || e.number < core.firstSeek) return {};   // the player has said since where it is
	if (core.refused.number == e.number - 1) e.moved += core.refused.moved;
	if (e.number != core.lastSeek) {
		core.refused = e;
		return {};
	}
	core.refused = {};
	core.firstSeek = 0;
	Media::State& media = app.media.Edit();
	media.positionTicks = std::max<int64_t>(0, media.positionTicks - e.moved);
	++media.seeks;
	return {.changed = true};
}

Outcome Apply(AppState& app, Media::Pressed&& e, double now) {
	using Media::Button;
	Media::State& media = app.media.Edit();
	switch (e.button) {
		case Button::Shuffle:
			media.shuffle.Want(!media.shuffle.Shown(), now);
			return {.changed = true, .effects = {Media::SetShuffle{media.sourceAppUserModelId, media.shuffle.Shown()}}};
		case Button::Repeat: {
			const int shown = media.repeat.Shown();
			media.repeat.Want(shown == 0 ? 2 : shown == 2 ? 1 : 0, now);
			return {.changed = true, .effects = {Media::SetRepeat{media.sourceAppUserModelId, media.repeat.Shown()}}};
		}
		case Button::PlayPause: media.playing.Want(!media.playing.Shown(), now); break;
		case Button::Previous:
		case Button::Next:
			media.skips.direction = e.button == Button::Next ? 1 : -1;
			media.skips.at = now;
			break;
	}
	return {.changed = true, .effects = {Media::Transport{media.sourceAppUserModelId, e.button}}};
}

Outcome Apply(AppState& app, Media::KeySkipped&& e, double now) {
	app.media.Edit().skips = {.direction = e.forward ? 1 : -1, .at = now};
	return {.changed = true};
}

constexpr auto kMediaWaits = [](auto& media, const auto& each) {
	each(media.playing, Media::kPlayPatience);
	each(media.shuffle, Media::kModePatience);
	each(media.repeat, Media::kModePatience);
};
bool ExpireMedia(AppState& app, double now) { return ExpireWaits(app.media, kMediaWaits, now); }
double NextMediaExpiry(const AppState& app) { return NextWait(app.media, kMediaWaits); }

}
