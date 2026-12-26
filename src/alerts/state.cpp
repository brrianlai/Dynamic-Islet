// What passes over the island for a few seconds: notifications, Caps Lock, the audio output, the battery and Bluetooth.
namespace Alerts {

struct NotificationSnapshot {
    bool active = false;
    std::wstring app;
    std::wstring aumid;       // the sender's app id, to open it on click
    int count = 1;            // notifications from this app folded into this banner
    std::wstring title;
    std::wstring body;
    PixelsRef icon;
    double arrivedAt = 0.0;
    double shownAt = 0.0;
    double expiresAt = 0.0;
};
// How long ago it came, once it is shown. It may have waited for the island to close.
inline std::wstring NotificationAge(double seconds) {
    const int minutes = static_cast<int>(seconds / 60.0);
    return minutes < 1 ? L"now" : minutes < 60 ? std::format(L"{}m", minutes) : std::format(L"{}h", minutes / 60);
}

struct OutputSnapshot {
    bool active = false;
    std::wstring name;        // the device, e.g. "Corsair HS80 RGB Wireless Gaming Headset"
    double changedAt = 0.0;
    double expiresAt = 0.0;
};

// Battery, Bluetooth, USB, Do Not Disturb and airplane mode alerts.
enum class StatusKind : uint8_t { BatteryLow, LowPower, Charging, Charged, Bluetooth, Usb, DoNotDisturb, Airplane };
constexpr bool IsDevice(StatusKind kind) { return kind == StatusKind::Bluetooth || kind == StatusKind::Usb; }
constexpr bool IsMode(StatusKind kind) { return kind == StatusKind::DoNotDisturb || kind == StatusKind::Airplane; }   // what Windows turns on or off
constexpr bool IsBattery(StatusKind kind) { return !IsDevice(kind) && !IsMode(kind); }
// The large ones: what is left in the battery and what to do about it.
constexpr bool IsLow(StatusKind kind) { return kind == StatusKind::BatteryLow || kind == StatusKind::LowPower; }
struct StatusSnapshot {
    bool active = false;
    StatusKind kind = StatusKind::Charging;
    std::wstring title, detail;   // "Charging" / "64%", "Connected" / "WH-1000XM5"
    int percent = 0;              // the battery's charge, -1 without one
    double changedAt = 0.0;
    double expiresAt = 0.0;
    bool on = false;              // a mode: turned on, or off
};

inline std::wstring BatteryTitle(int percent) { return std::format(L"{}% Battery", percent); }   // of the large ones

struct CapsLockSnapshot {
    bool active = false;
    bool capsOn = false;
    double shownAt = 0.0;     // when the pill appeared: drives the pop-in, once
    double changedAt = 0.0;   // the latest press
    double expiresAt = 0.0;
};

// The low battery alert's beat, `age` seconds after it came up: a ring opens around what is left in the battery and
// fades. As often as there is time for before the alert goes, all of them whole.
struct Beat { float open = 0.0f, ring = 0.0f; };
constexpr float kFirstBeat = 0.7f, kBeatEvery = 1.2f;
// How many fit into an alert that stays for `seconds`.
inline float BeatsIn(double seconds) { return std::max(1.0f, std::floor((static_cast<float>(seconds) - kFirstBeat) / kBeatEvery)); }
inline Beat LowBatteryBeat(float age, float beats) {
    const float at = (age - kFirstBeat) / kBeatEvery;
    if (at <= 0.0f || at >= beats) return {};
    const float t = at - std::floor(at);
    const auto ease = [](float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
    const float left = 1.0f - t;
    return {1.0f - left * left * left, ease(t / 0.2f) * (1.0f - ease((t - 0.4f) / 0.6f))};
}

// As it is now, for the closed island.
struct Battery {
    int percent = -1;   // -1: there is none
    bool plugged = false, saver = false;
    bool operator==(const Battery&) const = default;
};

// How long an alert stays, in seconds: one that is seen at a glance, and one that has to be read.
struct Times {
    double quick = 3.5, toRead = 6.0;   // as in the settings, until those are read
    bool operator==(const Times&) const = default;
};
// Each kind has one place, and notifications can wait behind the one on screen.
struct State {
    Times times;
    NotificationSnapshot notification;
    CapsLockSnapshot capsLock;
    OutputSnapshot output;
    StatusSnapshot status;
    std::deque<NotificationSnapshot> toasts;
    // The island is open: notifications and a low battery wait until it has closed.
    bool held = false;
    std::optional<StatusSnapshot> lowBattery;   // waiting
    bool dndUntold = false;   // Do Not Disturb came on without its alert being seen
    double pausedUntil = 0.0;   // nothing comes up before that
    bool yields = false;   // what waited is pointed at: the island is wanted back, so the rest waits again
    Battery battery;
};

struct NotificationsArrived { std::vector<NotificationSnapshot> items; };   // oldest first
struct NotificationIconFound { std::wstring app; PixelsRef icon; };
struct NotificationDismissed {};    // the one on screen; the next in line follows
struct QuickDismissed { bool capsLock = false, output = false, status = false; };   // which of these was put away
struct QuickPassed {};              // the island is open: what only confirms something isn't shown any more
struct AlertsHeld { bool held = false; };   // the island has opened, or closed again
struct AlertPointed { bool on = false, yields = false; };     // the pointer has come onto the alert, or left it
struct NotificationsCleared {};     // and all that wait
struct AlertsDismissed {};          // whatever is up, and the notifications that wait

struct AlertsPaused { double until = 0.0; };   // in NowSeconds. 0: they are back

struct CapsLockPressed { bool on = false; };
struct OutputChanged { std::wstring name; };
struct StatusRaised { StatusKind kind = StatusKind::Charging; std::wstring title, detail; int percent = 0; bool on = false; };
struct DoNotDisturbBlocked { bool seen = false; };   // it came on, but a full-screen app is in front. `seen`: only since then
struct AlertTimesSet { Times times; };   // for the alerts from now on
struct BatteryRead { Battery battery; };
using Event = std::variant<NotificationsArrived, NotificationIconFound, NotificationDismissed, QuickDismissed, QuickPassed, AlertsHeld, AlertPointed, NotificationsCleared, AlertsDismissed, AlertsPaused, CapsLockPressed, OutputChanged, StatusRaised, DoNotDisturbBlocked, AlertTimesSet, BatteryRead>;

}  // namespace Alerts
