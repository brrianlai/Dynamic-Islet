// What is playing, and the players there are to choose from.
namespace Media {

// The last skip from the island or a media key, so a song change slides the right way.
struct Skips {
    int direction = 1;          // -1 back, 1 forward
    double at = -100.0;
    bool operator==(const Skips&) const = default;
};

struct State {
    bool available = false;
    Pending<bool> playing;
    std::wstring title;
    std::wstring artist;
    std::wstring albumTitle;
    std::wstring sourceAppUserModelId;
    std::wstring sourceName;
    std::wstring sourceBadge;
    std::wstring sourceTitle;      // in a browser: of the window that names the song, which names the site too. Empty until one has
    PixelsRef art;
    PixelsRef sourceIcon;
    uint64_t artGeneration = 0;
    uint64_t sourceIconGeneration = 0;
    double artChangedAt = 0.0;
    double titleChangedAt = 0.0;   // or it started playing again
    double songStartedAt = -1.0;   // when this song was first heard; < 0: not yet
    int64_t positionTicks = 0;
    int64_t endTicks = 0;
    int64_t lastUpdatedTicks = 0;
    double rate = 1.0;             // how fast it plays: 2 is twice as fast
    // Shuffle and repeat, when the player offers them (Spotify does; most browsers don't).
    bool shuffleSupported = false;
    bool repeatSupported = false;
    // One that offers shuffle or repeat, as Spotify does. A browser playing a video offers neither, and nor does
    // Apple Music, so that one goes by its name.
    bool FromMusicPlayer() const { return shuffleSupported || repeatSupported || sourceAppUserModelId.contains(L"AppleMusic"); }
    bool seekSupported = false;   // the session accepts a new position
    bool CanSeek() const { return seekSupported && endTicks > 0; }
    Pending<bool> shuffle;
    Pending<int> repeat;        // 0 off, 1 this song, 2 the list (SMTC's MediaPlaybackAutoRepeatMode)
    // The island's own: a look at the session leaves these alone.
    Skips skips;
    int seeks = 0;              // counts up with each one, so the playback clock jumps along
    bool operator==(const State&) const = default;
};

// One SMTC media session the dock can switch to.
struct SourceInfo {
    std::wstring aumid;
    std::wstring name;
    std::wstring badge;
    bool playing = false;
    PixelsRef icon;
    bool operator==(const SourceInfo&) const = default;
};

// The player's last report, for telling a real seek from a jumpy one.
struct Report {
    int64_t rawPosition = -1, stamp = 0;
    int64_t pendingSeek = -1, pendingSeekTick = 0;
};

// One look at the media session. `media` holds what the session reported, its position already
// aged to `tick`; Apply() decides what to believe.
struct Polled {
    State media;
    std::optional<std::vector<SourceInfo>> sources;   // empty: couldn't be read, keep the old list
    bool hasTimeline = false;
    int64_t rawPosition = -1;    // the position exactly as reported, and the session's stamp for it
    int64_t stamp = 0;
    bool userSwitch = false;     // the user picked a source a moment ago
    int64_t tick = 0;            // GetTickCount64() of the poll
};
enum class Button { Previous, PlayPause, Next, Shuffle, Repeat };   // the player's, as in its hit regions
struct Pressed { Button button = Button::PlayPause; };
struct Seeked { int64_t position = 0, tick = 0; };   // from the island: shown at once, before the player agrees
struct KeySkipped { bool forward = true; };          // a media key, which Windows passes to the player by itself
using Event = std::variant<Polled, Pressed, Seeked, KeySkipped>;

struct Transport { Button button = Button::PlayPause; };
struct SetShuffle { bool on = false; };
struct SetRepeat { int mode = 0; };
struct SeekTo { int64_t position = 0; };

// How long a click is shown while the player hasn't answered it, in seconds.
constexpr double kPlayPatience = 2.0, kModePatience = 3.0;

// How the player is shown.
struct Ui {
    // Paused long enough that the clock is back (Media.IdleClock). Stays set while the island is open, so hovering keeps
    // the player one swipe from the clock; clears the moment playback resumes.
    Drawn<bool> idle{false};
    Drawn<bool> idleCollapsed{false};   // ... and the island is collapsed: show the clock
    Drawn<bool> lyricsOpen{false};      // the lyrics pane beside the player
};
Ui g_ui;

}  // namespace Media
