// Playback position
//
// One clock for the scrubber, the time labels, and the lyrics (window thread only). Play and pause act on the click,
// while the player catches up. Its reports are then folded in: gaps under 0.5 s over a few seconds, larger ones over
// about 0.3 s without running backwards. Seeks, track changes, and gaps over 3 s snap.
struct PlaybackClock {
    double shownSec = 0.0;
    double lastNow = -1.0;
    std::wstring title, artist, source;
    int64_t endTicks = -1;
    int seeks = 0;
    bool wasPlaying = false;   // when last asked: nothing asks while it is paused and still
};
PlaybackClock g_playbackClock;

double ShownPositionSec(const Media::State& media) {
    PlaybackClock& c = g_playbackClock;
    const double now = NowSeconds();
    const double endSec = media.endTicks > 0 ? SecondsOf(media.endTicks) : 1e9;
    double reported = SecondsOf(media.positionTicks);
    if (media.playing.reported && media.lastUpdatedTicks > 0) reported += (GetTickCount64() - media.lastUpdatedTicks) / 1000.0 * media.rate;
    reported = std::clamp(reported, 0.0, endSec);

    const bool playing = media.playing.Shown();
    const bool newTrack = media.title != c.title || media.artist != c.artist ||
                          media.sourceAppUserModelId != c.source || media.endTicks != c.endTicks;
    if (c.lastNow < 0.0 || newTrack || c.seeks != media.seeks) {
        c.title = media.title;
        c.artist = media.artist;
        c.source = media.sourceAppUserModelId;
        c.endTicks = media.endTicks;
        c.seeks = media.seeks;
        c.shownSec = reported;
        c.lastNow = now;
        c.wasPlaying = playing;
        return reported;
    }
    const double dt = std::clamp(now - c.lastNow, 0.0, 0.25);
    c.lastNow = now;
    if (dt <= 0.0) return c.shownSec;

    double next = c.shownSec + (std::exchange(c.wasPlaying, playing) && playing ? dt * media.rate : 0.0);
    // Until the player answers the click, its reports are stale.
    if (playing == media.playing.reported) {
        const double err = reported - next;
        if (std::fabs(err) > 3.0) {
            next = reported;
        } else if (std::fabs(err) > 0.5) {
            double step = err * (1.0 - std::exp(-dt / 0.3));
            if (playing) step = std::max(step, -dt * media.rate);  // hold still rather than count backwards
            next += step;
        } else if (playing) {
            next += err * (1.0 - std::exp(-dt / 4.0));
        }
    }
    c.shownSec = std::clamp(next, 0.0, endSec);
    return c.shownSec;
}

// In whole seconds. What is left is counted from the elapsed time as shown, so both change at the same moment.
struct TrackTimes { int64_t elapsed = 0, left = 0, total = 0; };
TrackTimes ShownTrackTimes(double positionSec, double durationSec) {
    TrackTimes t;
    t.total = durationSec > 0.0 ? static_cast<int64_t>(durationSec) : 0;
    t.elapsed = positionSec > 0.0 ? std::min(static_cast<int64_t>(positionSec), t.total) : 0;
    t.left = t.total - t.elapsed;
    return t;
}

// Browser videos skip 10 seconds in place of previous and next. A browser offers no shuffle or repeat, which tells it
// apart from a music player. The session must also accept a new position.
bool UsesSeekButtons(const Media::State& media) {
    return media.CanSeek() && !media.shuffleSupported && !media.repeatSupported;
}
