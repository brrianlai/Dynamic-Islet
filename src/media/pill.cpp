// The small pill: what it says, and for how long.
namespace Media {

struct MediaPillMetrics {
    float clockWidth = 0.0f;
    float shown = 0.0f;          // 0..1, how much of that block there is: it comes and goes with the setting
    float fullWidth = 0.0f;      // clock + divider block on the left, all of it
    float sectionWidth = 0.0f;   // and as wide as it is now
};

// Collapsed-pill lyrics
//
// Width of the collapsed media pill while it carries a lyric line and no clock (content px). With the clock it takes
// the expanded island's width instead.
constexpr float kCollapsedLyricsWidth = 320.0f;

// When a new song's title has had its time on the pill; 0 when it gets none.
double PillTitleEnds(const AppState& state, const Settings& settings, float overflow) {
    constexpr double kSeconds = 4.0, kMostSeconds = 8.0;
    const State& media = *state.media;
    if (media.songStartedAt < 0.0) return 0.0;
    const bool looking = settings.collapsedLyrics && state.lyrics->fetching && state.lyrics->matchedTitle == media.title;
    const double scrolled = overflow > 0.0f && !ReduceMotion() ? kMarqueeHold + overflow / kTitleSpeed + 1.0 : 0.0;
    return media.songStartedAt + (looking ? kMostSeconds : std::clamp(scrolled, kSeconds, kMostSeconds));
}

// What the collapsed pill says between the cover and the waveform. A new song shows its title for a moment, then the
// lyrics if there are any. Otherwise the title leaves too, unless the settings keep it. A title that runs `overflow`
// px past its room stays until it has scrolled by, within reason, and so does one whose lyrics are being looked up.
enum class PillText { None, Title, Lyrics };
PillText PillTextNow(const AppState& state, const Settings& settings, float overflow, double now) {
    const State& media = *state.media;
    if (!settings.media || !media.available || media.title.empty()) return PillText::None;
    // Stopped at the very end, by the sleep timer or for want of another song: its last line doesn't stay behind.
    const bool over = !media.playing.Shown() && media.endTicks > 0 && static_cast<double>(media.endTicks) / 1e7 - ShownPositionSec(media) < 3.0;
    const bool lyrics = settings.collapsedLyrics && Lyrics::HasSyncedLyrics(state) && !over;
    if (now < PillTitleEnds(state, settings, overflow)) return PillText::Title;
    return lyrics ? PillText::Lyrics : settings.keepPillTitle ? PillText::Title : PillText::None;
}

}  // namespace Media
