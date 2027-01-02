// Hit regions
//
// The draw code records each control's click area as it draws it, in client pixels and through its transform. The frame
// publishes the list once it is on the screen. So click areas always match the picture, and a control that isn't on screen
// has none.
enum class HitKind : uint8_t { None, MediaArt, Transport, Scrubber, SourceBadge, SourceSlot, LyricsButton, Weather, Calendar, LyricLine, LyricsList, Toggle, Tool, Volume, Stat };
struct HitRegion {
	HitKind kind = HitKind::None;
	int index = -1;            // which one: transport 0 prev / 1 play / 2 next, dock slot, and a page or a PageHit on the weather and system tabs
	int priority = 0;          // overlapping regions: the higher wins, then the later drawn
	float l = 0, t = 0, r = 0, b = 0;
	D2D1_RECT_F outline{};     // for the keyboard light
	float radius = 0.0f;
	int page = 0;
	float alpha = 1.0f;        // how much of it there is to see
	int64_t item = 0;          // the ID of the reminder, alert, player or lyric line it was drawn for: another one can take its place
	int partOf = -1;           // the index of the one of its kind that it lies on: a reminder's circle. Tab goes there right after that
	bool outOfSight = false;   // scrolled away in a list, or under the volume slider: only the keys reach it, and bring it back
};

// `index`: which one of its kind.
struct Spot {
	HitKind kind = HitKind::None;
	int index = -1;
	bool operator==(const Spot&) const = default;
};
// On a tab with pages, whose own numbers are the first hits. From kPoint on, a place on the graph, by number: it is only
// pointed at.
namespace PageHit { enum : int { kChoose = 100, kPrevious, kNext, kHourly, kThreeDays, kReload, kPoint = 200, kDayPoint = 300 }; }   // kDayPoint: an hour of the sun's day
constexpr bool IsGraphPoint(const HitRegion& r) { return (r.kind == HitKind::Weather || r.kind == HitKind::Stat) && r.index >= PageHit::kPoint; }
constexpr int kSpeaker = 5;   // of HitKind::Transport, after the player's own buttons

enum class Tab : int;
// A page of the open island, as it was drawn.
struct OpenPage {
	Tab tab{};
	int toolPage = 0;   // a ToolPage, on the Control tab
};

// Frame requests
//
// The loop draws when something changed since its last frame, or while an animation runs. Publishing state or settings
// and writing a Watched field ask for a frame by themselves.
std::atomic<uint64_t> g_changes{1};
std::atomic<bool> g_repaintAll{true};
enum class Motion : uint8_t { None, Slow, Gentle, Full };
Motion g_animating = Motion::None;   // what the last frame left moving; window thread only

// Any thread: something changed that isn't in the published state or a Watched field.
void RequestFrame() { g_changes.fetch_add(1, std::memory_order_release); }
// Also redraws the whole surface (park / unpark, full screen, display or DPI changes).
void RequestFullRepaint() {
	g_repaintAll = true;
	RequestFrame();
}
// Draw code, while something it drew is still moving.
void KeepAnimating() { g_animating = Motion::Full; }
// For small, slow things (the waveform, playback time): some 60 frames a second, whatever the monitor's rate.
void KeepAnimatingGently() { g_animating = std::max(g_animating, Motion::Gentle); }
// About 40 a second, for the closed island's waveform: it is there for hours.
void KeepAnimatingSlowly() { g_animating = std::max(g_animating, Motion::Slow); }

// Writing a different value asks for a frame. Safe from any thread.
template <typename T>
class Watched {
   public:
	Watched(T value) : value_(value) {}
	T load(std::memory_order = std::memory_order_seq_cst) const { return value_.load(); }
	operator T() const { return load(); }
	T exchange(T value, std::memory_order = std::memory_order_seq_cst) {
		const T old = value_.exchange(value);
		if (old != value) RequestFrame();
		return old;
	}
	void store(T value, std::memory_order = std::memory_order_seq_cst) { exchange(value); }
	T operator=(T value) {
		exchange(value);
		return value;
	}

   private:
	std::atomic<T> value_;
};

// @testing
DWORD g_windowThread = 0;            // set by the tests that have more than one
std::atomic<int> g_wrongThread{0};   // how often another one used what is the window thread's
// @end testing
// The same for what only the window thread reads and writes, which is most of it.
template <typename T>
class Drawn {
   public:
	Drawn(T value) : value_(value) {}
	T Value() const {
		Check();
		return value_;
	}
	operator T() const { return Value(); }
	T operator=(T value) {
		Check();
		if (value_ != value) {
			value_ = value;
			RequestFrame();
		}
		return value;
	}
	Drawn& operator=(const Drawn& other) {
		*this = static_cast<T>(other);
		return *this;
	}
	Drawn(const Drawn&) = default;

   private:
	static void Check() {
		// @testing
		if (g_windowThread && GetCurrentThreadId() != g_windowThread) ++g_wrongThread;
		// @end testing
	}
	T value_;
};

// UI state
//
// How the island is shown, what the pointer is on, and the requests its buttons made. (What the workers find out is
// AppState.) It belongs to the window thread, but for the few marked otherwise. Drawn and Watched fields redraw the
// island when they change.
struct IslandStore {
	struct View {
		Drawn<bool> clickExpanded{false};
		Drawn<bool> shortcutExpanded{false};
		Drawn<double> openUntil{0.0};                    // in NowSeconds, or until the pointer comes to it
		Drawn<bool> manuallyHidden{false};               // menu or hotkey
		bool autoHiddenParked = false;                   // over a full-screen or hidden app
		HWND frontWindow = nullptr;                      // the one that `front` is about, and the reveal belongs to
		bool open = false;                               // as of the loop's last pass
		bool opening = false;                            // the pointer is on the closed island, which is about to open
		double lastNudgeTime = 0.0;
		// Other threads read these too: OutOfSight.
		Watched<bool> pinnedExpanded{false};
		Watched<bool> pinSetAside{false};                // by the hotkey, over the window in front
		Watched<bool> fullscreenOverrideVisible{false};  // by the hotkey
		Watched<FrontFacts> front{FrontFacts{}};         // as last looked at (RefreshForegroundSuppression)
		Watched<bool> screenOff{false};
		bool Pinned() const { return pinnedExpanded && !pinSetAside; }
		bool MakesWay() const { return front.load().MakesWay(); }
		// What any thread may ask for; the loop knows the rest.
		ScreenFacts Facts() const { return {.front = front, .revealed = fullscreenOverrideVisible, .pinned = Pinned(), .screenOff = screenOff}; }
	} view;

	struct Tabs {
		// A Tab value. It stays when the island closes, so it opens where it was left.
		Drawn<int> current{0};
		int visitedFrom = -1;        // the tab to go back to once the island has closed: it was opened on another one by pointing at the timer. Or -1
		bool usedThere = false;      // and something has been done there since
		Drawn<bool> choosing{false}; // all pages of the open tab show as a grid
		int backTo = -1;             // the tab that Back returns to from the page that something on it led to, or -1
		double closedAt = -1.0;      // -1 while it is open
		bool forgotten = false;      // closed for so long that the tab went back to the first one
		bool playerSetAside = false; // music sat paused long enough that the clock took the player's place
		bool playerChosen = false;   // ... and the user went to the player after that: it is remembered like any other tab
		bool mediaViewActive = false;              // the media tab set is showing
		double wheelAt = 0.0;                      // when the wheel last turned to another tab, or tried to
		std::optional<POINT> wheelFrom;            // where the pointer was then, in client pixels
		std::atomic<bool> routeWheel{false};       // the input thread's hook reads it
	} tabs;

	// What is hovered or held.
	struct Pointer {
		Drawn<Spot> hovered{Spot{}}, pressed{Spot{}};
		// -1: none.
		int Hovered(HitKind kind) const { return Of(hovered, kind); }
		int Pressed(HitKind kind) const { return Of(pressed, kind); }
		static int Of(const Spot& spot, HitKind kind) { return spot.kind == kind ? spot.index : -1; }

		Drawn<double> volumeHoldUntil{0.0};                // in NowSeconds
		Drawn<bool> scrubbing{false};
		Drawn<float> scrubDragFraction{0.0f};  // 0..1 while scrubbing
	} pointer;

	// Going through the buttons with Tab. (What is typed in a form is the form's.)
	struct Keys {
		bool ready = false;                    // the open island was clicked: Tab is for it
		Drawn<bool> browsing{false};           // it has the keyboard for this
		Drawn<Spot> on{Spot{}};                // none at first
		Drawn<bool> volume{false};             // Enter on the speaker opened its slider, and the keys are still on one of the two
		std::optional<POINT> menuAt;           // for a menu that a key opens, on the screen
		bool held = false;                     // the key is held down: the light jumps instead of gliding
		double movedAt = 0.0;
		std::atomic<bool> armed{false};        // the island listens for Tab and the others; the input thread reads it
	} keys;

	struct Hits {
		std::vector<HitRegion> regions;
		float scrubL = 0.0f, scrubR = 0.0f;          // the scrubber bar's ends, client px
		bool scrubValid = false;
		std::optional<OpenPage> page;                // there to be clicked, also between its buttons. None on a closed island
	} hits;
};
IslandStore g_store;
constexpr double kVolumeStaysSec = 1.6;   // the player's volume slider, after a key or its menu
constexpr const wchar_t* kPinnedKey = L"PinnedExpanded";   // kept for the next start

// To the pointer, or under the button if a key was pressed.
POINT MenuPlace() {
	POINT at{};
	GetCursorPos(&at);
	return g_store.keys.menuAt.value_or(at);
}

// The island isn't shown over the app in front, or the screen is off.
bool OutOfSight() { return OutOfSight(g_store.view.Facts()); }
// The weather, the player, and what else only matters once it is seen.
bool UpdatesCanWait() { return OutOfSight(); }
