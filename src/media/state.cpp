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
	std::wstring sourceTitle;      // in a browser: of the window that names the song, and so the site. Empty until one has
	PixelsRef art;
	PixelsRef sourceIcon;
	uint64_t artGeneration = 0;
	uint64_t sourceIconGeneration = 0;
	double artChangedAt = 0.0;
	double titleChangedAt = 0.0;   // or it started playing again
	double songStartedAt = -1.0;   // < 0: not heard yet
	double pausedSince = -1.0;     // < 0: it plays, or it isn't known since when it doesn't
	int64_t positionTicks = 0;
	int64_t endTicks = 0;
	int64_t lastUpdatedTicks = 0;
	double rate = 1.0;             // 2 is twice as fast
	// When the player offers them (Spotify does; most browsers don't).
	bool shuffleSupported = false;
	bool repeatSupported = false;
	// One that offers shuffle or repeat, as Spotify does. A browser video offers neither, and nor does Apple Music, so
	// that one goes by its name.
	bool FromMusicPlayer() const { return shuffleSupported || repeatSupported || sourceAppUserModelId.contains(L"AppleMusic"); }
	bool seekSupported = false;
	bool HasLength() const { return endTicks > 0; }   // a live stream, and some videos, have none
	bool IsLive() const { return endTicks < 0; }      // a browser gives an endless one -1, and 0 for what it doesn't know
	bool CanSeek() const { return seekSupported && HasLength(); }
	Pending<bool> shuffle;
	Pending<int> repeat;        // 0 off, 1 this song, 2 the list (SMTC's MediaPlaybackAutoRepeatMode)
	int run = 0;                // counts up with each song that begins, also the same one again: what is in hand may be of the one before
	// The island's own: a look at the session leaves these alone.
	Skips skips;
	int seeks = 0;              // counts up with each one, so the playback clock jumps along
	bool operator==(const State&) const = default;
};

// A media session the switcher can pick.
struct SourceInfo {
	std::wstring aumid;
	std::wstring name;
	std::wstring badge;
	bool playing = false;
	PixelsRef icon;
	bool operator==(const SourceInfo&) const = default;
};

// A seek from the island that the player didn't make. `moved`: how far it took the clock.
struct SeekRefused { int number = 0; int64_t moved = 0; };

struct Report {
	int64_t rawPosition = -1, stamp = 0;
	int64_t pendingSeek = -1, pendingSeekTick = 0;   // for telling a real seek from a jumpy one
	// The island's own seeks, numbered from 1. The clock goes by them until the player says where it is.
	int lastSeek = 0, firstSeek = 0;   // firstSeek: of those it goes by, 0 without any
	SeekRefused refused;               // the last one while others wait for their answer, with those right before it
};

// One look at the media session. `media` holds what the session reported, its position already
// aged to `tick`; Apply() decides what to believe.
struct Polled {
	State media;
	std::optional<std::vector<SourceInfo>> sources;   // empty: couldn't be read, keep the old list
	bool hasTimeline = false;
	int64_t rawPosition = -1;    // exactly as reported, and the session's stamp for it
	int64_t stamp = 0;
	bool userSwitch = false;     // the user picked a source a moment ago
	int64_t tick = 0;            // GetTickCount64() of the poll
};
enum class Button { Previous, PlayPause, Next, Shuffle, Repeat };   // as in the player's hit regions
struct Pressed { Button button = Button::PlayPause; };
struct Seeked { int64_t position = 0, tick = 0; };   // from the island: shown before the player agrees
struct KeySkipped { bool forward = true; };          // a media key, which Windows passes to the player by itself
using Event = std::variant<Polled, Pressed, Seeked, SeekRefused, KeySkipped>;

// `player`: the app id of the one that showed.
struct Transport { std::wstring player; Button button = Button::PlayPause; };
struct SetShuffle { std::wstring player; bool on = false; };
struct SetRepeat { std::wstring player; int mode = 0; };
struct SeekTo { std::wstring player; int64_t position = 0; SeekRefused ifRefused; };

// How long a click is shown while the player hasn't answered it, in seconds.
constexpr double kPlayPatience = 2.0, kModePatience = 3.0;

struct Ui {
	// Paused long enough that the clock is back (Media.IdleClock). Stays set while the island is open, so the player is
	// one swipe from the clock, and clears when playback resumes.
	Drawn<bool> idle{false};
	Drawn<bool> idleCollapsed{false};   // ... and the island is collapsed: show the clock
	Drawn<bool> lyricsOpen{false};      // beside the player
};
Ui g_ui;

}
