// How tall the closed island is with music or a small alert on it. The open island's content starts out from here.
constexpr float kPillHeight = 44.0f;

// The collapsed idle strip. The loop and IdleStrip::Draw share these, so the pill fits what is on it.
namespace IdleStripLayout {
    constexpr float kPadX = 14.0f;
    constexpr float kGap = 19.0f;          // between the clock, the weather and the battery
    constexpr float kDateGap = 10.0f;      // between the date and the clock, which belong together
    constexpr float kIconGap = 5.0f;       // from an icon to its text

    constexpr float kHeight = 36.0f;

    // Below about 2x the height, it stops looking like a pill. The ceiling only keeps a very long date format from
    // turning the island into a bar.
    constexpr float kMinWidth = 72.0f;
    constexpr float kMaxWidth = 560.0f;

    // Widths are rounded up to this, so sub-pixel text metrics can't resize the island every frame.
    constexpr float kWidthQuantum = 2.0f;
}

// The collapsed media pill, with an optional clock: [clock | divider] cover ... spectrum. MeasureMediaPill and
// DrawMusicIsland share these. Without the clock, that section is 0 wide.
namespace MediaPillLayout {
    constexpr float kBaseWidth = 150.0f;    // no clock: only the cover and the waveform
    constexpr float kClockedWidth = 96.0f;  // beside the clock, the two sit closer
    constexpr float kTextLeft = 48.0f;      // the cover, before the lyrics or the title
    constexpr float kTextRight = 52.0f;     // the waveform, after them
    constexpr float kClockPadLeft = 14.0f;  // left edge -> clock text
    constexpr float kSlotGap = 9.0f;        // clock text -> divider
    constexpr float kDividerWidth = 2.0f;
    constexpr float kDividerInsetY = 12.0f;
    constexpr float kWidthQuantum = 2.0f;
}

enum class IslandKind {
    Idle,
    Media,
    Notification,
    LockKey,
    Output,     // the default output changed
    Status,     // Bluetooth, USB, and modes
    Battery,    // the PC battery and Windows energy saver
    ToolAlert,  // a reminder that is due, or a timer that finished: waits for a tap
    ToolLive,   // a running timer or stopwatch, beside the main pill
};

inline bool AtBottom(Position p) { return p == Position::BottomCenter || p == Position::BottomLeft || p == Position::BottomRight; }
inline bool AtLeft(Position p) { return p == Position::TopLeft || p == Position::BottomLeft; }
inline bool AtRight(Position p) { return p == Position::TopRight || p == Position::BottomRight; }

constexpr int kSpectrumBands = 24;  // in g_bands

constexpr int kTabCount = 7;

// Another time zone on the clock tab.
struct ZoneChoice {
    std::wstring id;     // Windows' name: "Tokyo Standard Time". Empty: none
    std::wstring city;   // the name to show
    bool operator==(const ZoneChoice&) const = default;
};
// The settings as the mod uses them. SettingValues is made from mod/settings.yaml; LoadSettings works out the ones
// here.
struct Settings : SettingValues {
    std::array<int, kTabCount> tabOrder{0, 1, 2, 3, 4, 6, 5};   // Tabs.Order, as Tab values
    std::vector<int> weatherPages{0, 1, 2, 3, 4, 5, 6};          // picked in the right-click menu, as in Weather::mode
    std::vector<int> systemPages{0, 1, 2, 3, 4, 5};             // the same for System's stats
    UINT hideShowVk = 'D';               // Behavior.HotkeyKey
    UINT openVk = 'I';                   // Behavior.OpenHotkeyKey
    std::vector<ZoneChoice> zones;       // Clock.OtherZones
    std::wstring showOn;                 // picked in the right-click menu, over targetMonitor: see PickedOver
    SettingValues own;                   // as they are in Windhawk. The menu can pick over some, and those above are what counts
    std::vector<std::wstring> hiddenApps;             // Behavior.HiddenApps: names and whole paths, lower case
    std::vector<std::wstring> mediaExpandBlocklist;   // Media.IgnoredApps, lower case
    std::vector<std::wstring> notificationApps;       // Alerts.NotificationApps, lower case. Empty: every app's show
};

namespace Weather {
// The first, when the one that was on isn't on the list: see PagesChanged.
int ShownMode(const Settings& settings) {
    const std::vector<int>& pages = settings.weatherPages;
    const int at = mode;
    return std::ranges::contains(pages, at) ? at : pages.front();
}
}

// Of the monitor the island is on. Island.Size is relative to it.
Watched<float> g_screenScale{1.0f};
float ScreenScale() { return g_screenScale.load(); }
float SizeScale(const Settings& settings) { return settings.baseSizeScale * ScreenScale(); }

struct Activity {
    IslandKind kind = IslandKind::Idle;
    float width = 120.0f;
    float height = 36.0f;
    D2D1_SIZE_F rest{};   // the size it is changing to, for the small pill
    D2D1_SIZE_F Rest() const { return rest.width > 0.0f ? rest : D2D1_SIZE_F{width, height}; }
};

inline std::wstring Widen(const char* utf8) { return SharedJson::FromUtf8(utf8 ? utf8 : ""); }

// Everything the workers have found out, one piece per feature. Only the reducer (reducer.cpp) changes it; everyone
// else reads an immutable copy from CurrentState(). The spectrum changes too often for that, so it is in g_bands.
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
