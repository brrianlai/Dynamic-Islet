// Hit regions
//
// What can be clicked is whatever was drawn: the draw code records each control's
// click area (in client pixels, through whatever transform it was drawn with:
// the hover scale, a tab slide, the player's shrink beside the lyrics pane) and the frame
// publishes the list when it is presented. The window thread's hit tests read
// that list, so they can never drift from the pixels, and a control that is not
// on screen has no hit area at all.
enum class HitKind : uint8_t { None, MediaArt, Transport, Scrubber, SourceBadge, SourceSlot, LyricsButton, WeatherSegment, LyricLine, LyricsList, Toggle, Tool, Volume, Stat };
struct HitRegion {
    HitKind kind = HitKind::None;
    int index = -1;            // which one: transport 0 prev / 1 play / 2 next, dock slot, weather segment
    int priority = 0;          // overlapping regions: the higher wins, then the later drawn
    float l = 0, t = 0, r = 0, b = 0;
    D2D1_RECT_F outline{};     // what it looks like, for the light on it while the keys are there
    float radius = 0.0f;
    int page = 0;              // the page that it is on (Canvas::OnPage)
    int partOf = -1;           // the index of the one of its kind that it lies on: a reminder's circle. Tab goes there right after that
    bool outOfSight = false;   // scrolled away in a list, or under the volume slider: only the keys get there, and bring it back
};

// One control: what it is, and which one of those.
struct Spot {
    HitKind kind = HitKind::None;
    int index = -1;
    bool operator==(const Spot&) const = default;
};
constexpr int kSpeaker = 5;   // of HitKind::Transport, after the player's own buttons

// Frame requests
//
// The loop draws when something changed since its last frame, or while an animation runs.
// Most code never asks: publishing state or settings and writing a Watched field do it.
std::atomic<uint64_t> g_changes{1};
std::atomic<bool> g_repaintAll{true};
enum class Motion : uint8_t { None, Slow, Gentle, Full };
Motion g_animating = Motion::None;   // what the last frame left moving; window thread only

// Any thread: something on screen changed that isn't in the published state or a Watched field.
void RequestFrame() { g_changes.fetch_add(1, std::memory_order_release); }
// Also distrust what is on the surface already (park / unpark, full screen, display or DPI changes).
void RequestFullRepaint() {
    g_repaintAll = true;
    RequestFrame();
}
// Draw code, while something it drew is still moving: draw another frame after this one.
void KeepAnimating() { g_animating = Motion::Full; }
// The same for small, slow things (the waveform, playback time): 60 or so frames a second will do, so a
// 144 or 240 Hz monitor isn't redrawn at its full rate for as long as music plays.
void KeepAnimatingGently() { g_animating = std::max(g_animating, Motion::Gentle); }
// About 40 a second, for the small waveform on the closed island: it is there for hours.
void KeepAnimatingSlowly() { g_animating = std::max(g_animating, Motion::Slow); }

// A value that is drawn: writing a different one asks for a frame. Safe from any thread.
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
// How the island is shown, what the pointer is on, and the requests its buttons made, in one place and grouped by subject.
// (What the workers find out is AppState.) It is the window thread's, but for the few that say otherwise. Drawn and Watched
// fields redraw the island when they change; the others are bookkeeping that doesn't show by itself.
struct IslandStore {
    // How the island is shown: expanded, pinned, hidden, parked.
    struct View {
        Drawn<bool> clickExpanded{false};
        Drawn<double> openUntil{0.0};                    // stays open until (NowSeconds), or until the pointer comes to it
        Drawn<bool> manuallyHidden{false};               // menu or hotkey
        bool autoHiddenParked = false;                   // OS-hidden over a full-screen or hidden app
        bool foregroundAppHidden = false;
        bool open = false;                               // as of the loop's last pass, by the pointer or pinned
        bool opening = false;                            // the pointer has come onto the closed island, which is about to open
        double lastNudgeTime = 0.0;
        // Other threads read these too: BehindFullScreen.
        Watched<bool> pinnedExpanded{false};
        Watched<bool> fullscreenOverrideVisible{false};  // shown over fullscreen by the hotkey
        Watched<bool> isFullscreen{false};
        Watched<bool> screenOff{false};   // Windows turned the display off
    } view;

    // The expanded island's tabs.
    struct Tabs {
        // The open tab, as a Tab value. It stays when the island closes, so it opens where it was left.
        Drawn<int> current{0};
        int visitedFrom = -1;        // where to go back to once the island has closed: it was opened on another tab by pointing at the timer. Or -1
        bool usedThere = false;      // and something has been done there since
        double closedAt = -1.0;      // when the island closed, or -1 while it is open
        bool forgotten = false;      // it has been closed for so long that the tab went back to the first one
        bool playerSetAside = false; // music sat paused long enough that the clock took the player's place
        bool playerChosen = false;   // ... and the user went to the player after that: it is remembered like any other tab
        bool mediaViewActive = false;              // the media tab set is showing
        double wheelAt = 0.0;                      // when the wheel last turned to another tab, or tried to
        std::optional<POINT> wheelFrom;            // where the pointer was then, in client pixels
        std::atomic<bool> routeWheel{false};       // the input thread's hook reads it
    } tabs;

    // Pointer feedback: what is hovered or held.
    struct Pointer {
        Drawn<Spot> hovered{Spot{}}, pressed{Spot{}};
        // Which one of a kind it is, or -1.
        int Hovered(HitKind kind) const { return Of(hovered, kind); }
        int Pressed(HitKind kind) const { return Of(pressed, kind); }
        static int Of(const Spot& spot, HitKind kind) { return spot.kind == kind ? spot.index : -1; }

        Drawn<double> volumeHoldUntil{0.0};                // keep the slider open until (NowSeconds)
        Drawn<bool> scrubbing{false};          // press-dragging the timeline
        Drawn<float> scrubDragFraction{0.0f};  // 0..1 while scrubbing
    } pointer;

    // Going through the buttons with Tab. (What is typed in a form is the form's.)
    struct Keys {
        bool ready = false;                    // the open island was clicked: Tab is for it
        Drawn<bool> browsing{false};           // it has the keyboard for this
        Drawn<Spot> on{Spot{}};                // the button they are on; none at first
        Drawn<bool> volume{false};             // Enter on the player's speaker opened its slider, and they are still on one of the two
        std::optional<POINT> menuAt;           // where a menu goes that one of them opens, on the screen
        bool held = false;                     // the key is being held down: the light jumps along instead of gliding
        double movedAt = 0.0;
        std::atomic<bool> armed{false};        // Tab and the others are the island's just now; the input thread reads it
    } keys;

    // The last presented frame's hit regions.
    struct Hits {
        std::vector<HitRegion> regions;
        float scrubL = 0.0f, scrubR = 0.0f;          // the scrubber bar's ends, client px
        bool scrubValid = false;
    } hits;
};
IslandStore g_store;
constexpr double kVolumeStaysSec = 1.6;   // the player's volume slider, after a key or its menu
constexpr const wchar_t* kPinnedKey = L"PinnedExpanded";   // kept for the next start

// Where a button's menu goes: to the pointer, or under the button if a key was pressed.
POINT MenuPlace() {
    POINT at{};
    GetCursorPos(&at);
    return g_store.keys.menuAt.value_or(at);
}

// A full-screen app is in front and the island isn't shown over it, but for an alert now and then, or the screen is off: what only keeps it up
// to date can wait until it is back.
bool BehindFullScreen() {
    const IslandStore::View& view = g_store.view;
    return view.screenOff || (view.isFullscreen && !view.fullscreenOverrideVisible && !view.pinnedExpanded);
}
