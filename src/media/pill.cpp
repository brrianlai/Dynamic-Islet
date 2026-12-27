namespace Media {

struct MediaPillMetrics {
    float clockWidth = 0.0f;     // as wide as it is now, on its way to another format
    float shown = 0.0f;          // 0..1: it comes and goes with the setting
    float fullWidth = 0.0f;      // clock and divider, all of it, once the format has settled
    float wideNow = 0.0f;        // the same on its way there
    float sectionWidth = 0.0f;   // as wide as it is now
};

// With a lyric line and no clock, in content px. With the clock, it takes the expanded island's width instead.
constexpr float kCollapsedLyricsWidth = 320.0f;

// 0 when it gets none.
double PillTitleEnds(const AppState& state, const Settings& settings, float overflow) {
    constexpr double kSeconds = 4.0, kMostSeconds = 8.0;
    const State& media = *state.media;
    if (media.songStartedAt < 0.0) return 0.0;
    const bool looking = settings.collapsedLyrics && state.lyrics->fetching && state.lyrics->matchedTitle == media.title;
    const double scrolled = overflow > 0.0f && !ReduceMotion() ? kMarqueeHold + overflow / kTitleSpeed + 1.0 : 0.0;
    return media.songStartedAt + (looking ? kMostSeconds : std::clamp(scrolled, kSeconds, kMostSeconds));
}

// A new song shows its title for a moment, then the lyrics if there are any. Otherwise, the title leaves too, unless
// the settings keep it. A title that runs `overflow` px past its room stays until it has scrolled by, within reason,
// and so does one whose lyrics are being looked up.
enum class PillText { None, Title, Lyrics };
PillText PillTextNow(const AppState& state, const Settings& settings, float overflow, double now) {
    const State& media = *state.media;
    if (!settings.media || !media.available || media.title.empty()) return PillText::None;
    // Stopped at the very end: the last line doesn't stay behind.
    const bool over = !media.playing.Shown() && media.endTicks > 0 && SecondsOf(media.endTicks) - ShownPositionSec(media) < 3.0;
    const bool lyrics = settings.collapsedLyrics && Lyrics::HasSyncedLyrics(state) && !over;
    if (now < PillTitleEnds(state, settings, overflow)) return PillText::Title;
    return lyrics ? PillText::Lyrics : settings.keepPillTitle ? PillText::Title : PillText::None;
}

}
