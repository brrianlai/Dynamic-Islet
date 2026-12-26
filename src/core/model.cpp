// How tall the closed island is with something on it: music or a small alert. A timer beside it gets no taller either, and
// the open island's content starts out from here.
constexpr float kPillHeight = 44.0f;

// Layout for the collapsed idle strip (the clock, and optionally a weather
// reading beside it).
//
// The loop and IdleStrip::Draw use the same measurements so
// the collapsed strip fits the clock, weather and other active items.
namespace IdleStripLayout {
    constexpr float kPadX = 14.0f;         // inner padding at each end
    constexpr float kGap = 19.0f;          // between the clock, the weather and the battery
    constexpr float kDateGap = 10.0f;      // between the date and the clock, which belong together
    constexpr float kIconGap = 5.0f;       // from an icon to its text

    constexpr float kHeight = 36.0f;

    // The stadium cap is kHeight/2 at each end, so anything below ~2x the height
    // stops reading as a pill. The ceiling has room for everything at once, and
    // only keeps a very long date format from turning the island into a bar.
    constexpr float kMinWidth = 72.0f;
    constexpr float kMaxWidth = 560.0f;

    // Measured widths are rounded up to this so sub-pixel text metrics can't
    // resize the island every frame.
    constexpr float kWidthQuantum = 2.0f;
}

// Layout for the collapsed media pill when the optional clock is shown. A clock
// section is added on the LEFT of the normal pill: [clock | divider] then the
// usual cover ... spectrum. MeasureMediaPill (sizer) and DrawMusicIsland (painter)
// both read these so they cannot drift apart. With the option off, the section
// is 0 wide, and on the way there or back something in between.
namespace MediaPillLayout {
    constexpr float kBaseWidth = 150.0f;    // no clock: the cover at one end, the waveform at the other
    constexpr float kClockedWidth = 96.0f;  // beside the clock the two sit close together
    constexpr float kTextLeft = 48.0f;      // the cover, before the lyrics or the title
    constexpr float kTextRight = 52.0f;     // the waveform, after them
    constexpr float kClockPadLeft = 14.0f;  // left edge -> clock text
    constexpr float kSlotGap = 9.0f;        // clock text -> divider
    constexpr float kDividerWidth = 1.0f;
    constexpr float kDividerInsetY = 10.0f;
    constexpr float kWidthQuantum = 2.0f;
}

enum class IslandKind {
    Idle,
    Media,
    Notification,
    CapsLock,
    Output,     // the default audio output just changed
    Status,     // battery and Bluetooth alerts
    ToolAlert,  // a reminder that is due, or a timer that finished: waits for a tap
    ToolLive,   // a running timer or stopwatch, as a small pill beside the main one
};

inline bool AtBottom(Position p) { return p == Position::BottomCenter || p == Position::BottomLeft || p == Position::BottomRight; }
inline bool AtLeft(Position p) { return p == Position::TopLeft || p == Position::BottomLeft; }
inline bool AtRight(Position p) { return p == Position::TopRight || p == Position::BottomRight; }

constexpr int kSpectrumBands = 24;  // of Spectrum, in g_bands

constexpr int kTabCount = 7;   // the expanded island's tabs (enum class Tab)

// Another time zone on the clock tab.
struct ZoneChoice {
    std::wstring id;     // as Windows calls it: "Tokyo Standard Time". Empty: none
    std::wstring city;   // what the island shows beside the time
    bool operator==(const ZoneChoice&) const = default;
};
// The settings as the rest of the mod uses them. SettingValues is made from mod/settings.yaml; the ones here are
// worked out from what was typed in, by LoadSettings.
struct Settings : SettingValues {
    std::array<int, kTabCount> tabOrder{0, 1, 2, 3, 4, 6, 5};   // Tabs.Order, as Tab values
    std::vector<int> weatherTabs{0, 1, 2, 3, 4, 5, 6};          // Weather.Tabs, as in Weather::mode
    UINT hideShowVk = 'D';               // Behavior.HotkeyKey
    std::vector<ZoneChoice> zones;       // Clock.OtherZones
    std::wstring showOn;                 // picked in the right-click menu, instead of targetMonitor: see PickedOver
    bool collapsedLyricsSet = true;      // Lyrics.InPill itself. collapsedLyrics is what counts: the menu can pick over it
    std::vector<std::wstring> hiddenApps;             // Behavior.HiddenApps: names and whole paths, lower case
    std::vector<std::wstring> mediaExpandBlocklist;   // Media.IgnoredApps, lower case
};

namespace Weather {
// The mode the tab is on. One that has been taken off the list gives way to the first.
int ShownMode(const Settings& settings) {
    const std::vector<int>& tabs = settings.weatherTabs;
    const int at = mode;
    return std::find(tabs.begin(), tabs.end(), at) != tabs.end() ? at : tabs.front();
}
}  // namespace Weather

// The scaling of the monitor the island is on. Island.Size is relative to it.
Watched<float> g_screenScale{1.0f};
float ScreenScale() { return g_screenScale.load(); }
float SizeScale(const Settings& settings) { return settings.baseSizeScale * ScreenScale(); }

struct Activity {
    IslandKind kind = IslandKind::Idle;
    float width = 120.0f;
    float height = 36.0f;
    D2D1_SIZE_F rest{};   // the size it is on its way to, while the small pill changes from one thing to another
    D2D1_SIZE_F Rest() const { return rest.width > 0.0f ? rest : D2D1_SIZE_F{width, height}; }
};

inline std::wstring Widen(const char* utf8) { return SharedJson::FromUtf8(utf8 ? utf8 : ""); }

// Everything the workers have found out, one piece per feature. Only the reducer (reducer.cpp) changes it; everyone
// else reads an immutable copy from CurrentState(). The spectrum moves with every audio packet, so it stays outside, in
// g_bands.
struct AppState {
    Part<Media::State> media;
    Part<std::vector<Media::SourceInfo>> mediaSources;   // stable dock order
    Part<Lyrics::State> lyrics;
    Part<Weather::State> weather;
    Part<Alerts::State> alerts;
    Part<AudioState> audio;
    Part<Devices::State> devices;
    Part<System::Readings> system;
    Part<Tools::State> tools;
    Media::Report report;   // the reducer's own

    void Seal() {
        media.Seal();
        mediaSources.Seal();
        lyrics.Seal();
        weather.Seal();
        alerts.Seal();
        audio.Seal();
        devices.Seal();
        system.Seal();
        tools.Seal();
    }
};
