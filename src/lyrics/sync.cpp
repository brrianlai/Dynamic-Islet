// Lyrics sync offset: positive = EARLIER, negative = LATER. Draw code only reads the atomics.
namespace Lyrics {

Watched<int> g_lyricsEffectiveOffsetMs{0};        // speakers / wired
Watched<int> g_lyricsEffectiveOffsetBtMs{0};      // Bluetooth

constexpr double kLyricsBaseLookaheadSec = 0.49;  // built-in baseline; the user offset is added on top
constexpr int kLyricsOffsetLimitMs = 3000;
constexpr const wchar_t* NudgeKey(bool bluetooth) { return bluetooth ? L"LyricsNudgeBtMs" : L"LyricsNudgeMs"; }

// Effective offset = setting + right-click nudge, clamped. Speakers and Bluetooth each have a nudge of their own.
void PublishLyricsOffsets(int settingMs) {
    const auto publish = [settingMs](Watched<int>& to, const wchar_t* nudge) {
        to.store(std::clamp(settingMs + Wh_GetIntValue(nudge, 0), -kLyricsOffsetLimitMs, kLyricsOffsetLimitMs), std::memory_order_relaxed);
    };
    publish(g_lyricsEffectiveOffsetMs, NudgeKey(false));
    publish(g_lyricsEffectiveOffsetBtMs, NudgeKey(true));
}

// Seconds added to the reported playback position.
double LyricsLookaheadSec() {
    const int offsetMs = g_defaultOutputIsBluetooth.load(std::memory_order_relaxed)
                             ? g_lyricsEffectiveOffsetBtMs.load(std::memory_order_relaxed)
                             : g_lyricsEffectiveOffsetMs.load(std::memory_order_relaxed);
    return kLyricsBaseLookaheadSec + static_cast<double>(offsetMs) / 1000.0;
}

// For the profile that is active right now (Bluetooth or speakers). Stored apart from the setting.
void AdjustLyricsNudge(int deltaMs) {
    const bool bt = g_defaultOutputIsBluetooth.load(std::memory_order_relaxed);
    const wchar_t* key = NudgeKey(bt);
    const int setting = CurrentSettings()->lyricsOffsetMs;
    // Keeps setting + nudge in range, so repeated presses never pile up invisibly.
    const int nudge = std::clamp(Wh_GetIntValue(key, 0) + deltaMs,
                               -kLyricsOffsetLimitMs - setting, kLyricsOffsetLimitMs - setting);
    Wh_SetIntValue(key, nudge);
    PublishLyricsOffsets(setting);
}

void ResetLyricsNudge() {
    const bool bt = g_defaultOutputIsBluetooth.load(std::memory_order_relaxed);
    Wh_SetIntValue(NudgeKey(bt), 0);
    PublishLyricsOffsets(CurrentSettings()->lyricsOffsetMs);
}

// Where the lyrics are in the song, in ms: the shown position plus the lookahead. That stays on while paused, so
// pausing never pulls the lyrics back.
int64_t LyricsPositionMs(const AppState& state) {
    const double sec = ShownPositionSec(*state.media) + LyricsLookaheadSec() * state.media->rate;
    return std::max<int64_t>(0, static_cast<int64_t>(sec * 1000.0));
}

// -1 before the first line.
int LyricLineAt(const LyricsLines& lines, int64_t posMs) {
    int lo = 0, hi = static_cast<int>(lines.size());
    while (lo < hi) {
        const int mid = (lo + hi) / 2;
        if (lines[mid].timeMs <= posMs) lo = mid + 1; else hi = mid;
    }
    return lo - 1;
}

// For the song that is playing, not for the one before it.
bool HasLyrics(const AppState& state) {
    const State& lyrics = *state.lyrics;
    return lyrics.hasData && !lyrics.lines.empty() && lyrics.matchedTitle == state.media->title && lyrics.matchedArtist == state.media->artist;
}
bool HasSyncedLyrics(const AppState& state) { return state.lyrics->synced && HasLyrics(state); }

Signal g_lyricsWake;   // lyrics came up on screen, for another song, or the settings changed

}
