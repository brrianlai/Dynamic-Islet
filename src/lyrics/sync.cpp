// Lyrics sync offset: positive = EARLIER, negative = LATER. Draw code only reads the atomics.
namespace Lyrics {

Watched<int> g_lyricsOffsetMs{0};   // picked in the right-click menu, and kept

constexpr double kLyricsBaseLookaheadSec = 0.49;  // built-in baseline; the user offset is added on top
constexpr int kLyricsOffsetLimitMs = 3000;
constexpr const wchar_t* kOffsetKey = L"LyricsNudgeMs";

// It was a setting once, and Windhawk keeps its value: what was typed there is added to the menu's, once.
void LoadLyricsOffset() {
    int offset = Wh_GetIntValue(kOffsetKey, 0);
    if (!Wh_GetIntValue(L"LyricsOffsetMoved", 0)) {
        offset = std::clamp(offset + Wh_GetIntSetting(L"Lyrics.OffsetMs"), -kLyricsOffsetLimitMs, kLyricsOffsetLimitMs);
        Wh_SetIntValue(kOffsetKey, offset);
        Wh_SetIntValue(L"LyricsOffsetMoved", 1);
    }
    g_lyricsOffsetMs.store(offset, std::memory_order_relaxed);
}

// Seconds added to the reported playback position.
double LyricsLookaheadSec() {
    return kLyricsBaseLookaheadSec + static_cast<double>(g_lyricsOffsetMs.load(std::memory_order_relaxed)) / 1000.0;
}

void SetLyricsOffset(int offsetMs) {
    offsetMs = std::clamp(offsetMs, -kLyricsOffsetLimitMs, kLyricsOffsetLimitMs);
    Wh_SetIntValue(kOffsetKey, offsetMs);
    g_lyricsOffsetMs.store(offsetMs, std::memory_order_relaxed);
}
void AdjustLyricsOffset(int deltaMs) { SetLyricsOffset(g_lyricsOffsetMs.load(std::memory_order_relaxed) + deltaMs); }
void ResetLyricsOffset() { SetLyricsOffset(0); }

// Where the lyrics are in the song, in ms: the shown position plus the lookahead. That stays on while paused, so
// pausing never pulls the lyrics back.
int64_t LyricsPositionMs(const AppState& state) {
    const double sec = ShownPositionSec(*state.media) + LyricsLookaheadSec() * state.media->rate;
    return std::max<int64_t>(0, static_cast<int64_t>(sec * 1000.0));
}

// -1 before the first line.
int LyricLineAt(const LyricsLines& lines, int64_t posMs) {
    return static_cast<int>(std::ranges::upper_bound(lines.vec(), posMs, {}, &LyricsLine::timeMs) - lines.vec().begin()) - 1;
}

// For the song that is playing, not for the one before it.
bool HasLyrics(const AppState& state) {
    const State& lyrics = *state.lyrics;
    return lyrics.hasData && !lyrics.lines.empty() && lyrics.matchedTitle == state.media->title && lyrics.matchedArtist == state.media->artist;
}
bool HasSyncedLyrics(const AppState& state) { return state.lyrics->synced && HasLyrics(state); }

Signal g_lyricsWake;   // lyrics came up on screen, for another song, or the settings changed

}
