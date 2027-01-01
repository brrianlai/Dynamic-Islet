// What passes over the island for a few seconds.
namespace Alerts {

// Its place in Windows' notification center. An app can replace one and keep its number, so the time counts as well.
struct WindowsId {
	uint32_t number = 0;
	int64_t cameAt = 0;   // in Windows' ticks
	bool operator==(const WindowsId&) const = default;
};

struct NotificationSnapshot {
	bool active = false;
	std::wstring app;
	std::wstring aumid;       // the sender's app id, to open it on click
	int count = 1;            // notifications from this app folded into this banner
	std::vector<WindowsId> windowsIds;   // theirs in Windows. None for a made-up one
	std::wstring title;
	std::wstring body;
	PixelsRef icon;
	double arrivedAt = 0.0;
	double shownAt = 0.0;
	double expiresAt = 0.0;
	double makesWayAt = 0.0;  // while others wait, more from the same app don't keep it up for longer than this
	double waited = 0.0;      // of that, what was added while another alert covered it
	uint64_t revision = 0;
};
// Counted from when it is shown. It may have waited for the island to close.
inline std::wstring NotificationAge(double seconds) {
	const int minutes = static_cast<int>(seconds / 60.0);
	return minutes < 1 ? L"now" : minutes < 60 ? std::format(L"{}m", minutes) : std::format(L"{}h", minutes / 60);
}

// With a list of apps, only theirs show. A part of the name or of the app's id is enough.
bool FromAChosenApp(const std::vector<std::wstring>& chosen, const std::wstring& app, const std::wstring& id) {
	if (chosen.empty()) return true;
	const std::wstring all = ToLowerCopy(app + L"\n" + id);
	return std::ranges::any_of(chosen, [&](const std::wstring& name) { return all.contains(name); });
}

struct OutputSnapshot {
	bool active = false;
	std::wstring name;
	winrt::guid device{};   // its container id
	double changedAt = 0.0;
	double expiresAt = 0.0;
	double waited = 0.0;      // of that, what was added while another alert covered it
	uint64_t revision = 0;
};

enum class StatusKind : uint8_t { Bluetooth, Usb, DoNotDisturb, Airplane };
constexpr bool IsMode(StatusKind kind) { return kind == StatusKind::DoNotDisturb || kind == StatusKind::Airplane; }
struct StatusSnapshot {
	bool active = false;
	StatusKind kind = StatusKind::Bluetooth;
	std::wstring title, detail;   // "Connected" / "WH-1000XM5"
	double changedAt = 0.0;
	double expiresAt = 0.0;
	double waited = 0.0;      // of that, what was added while another alert covered it
	bool on = false;              // for the modes
	winrt::guid device{};         // for Bluetooth: its container id
	uint64_t revision = 0;
};

enum class BatteryAlertKind : uint8_t { BatteryLow, LowPower, Charging, Charged };
// The warnings with the large layout.
constexpr bool IsLow(BatteryAlertKind kind) { return kind == BatteryAlertKind::BatteryLow || kind == BatteryAlertKind::LowPower; }
struct BatteryAlertSnapshot {
	bool active = false;
	BatteryAlertKind kind = BatteryAlertKind::Charging;
	std::wstring title, detail;   // "Charging" / "64%"
	int percent = 0;              // -1 without a battery
	double changedAt = 0.0;
	double expiresAt = 0.0;
	double waited = 0.0;      // of that, what was added while another alert covered it
	uint64_t revision = 0;
};

inline std::wstring BatteryTitle(int percent) { return std::format(L"{}% Battery", percent); }

enum class LockKey : uint8_t { Caps, Num };
struct LockKeySnapshot {
	bool active = false;
	bool on = false;
	double shownAt = 0.0;     // drives the pop-in, once
	double expiresAt = 0.0;
	LockKey key = LockKey::Caps;
	uint64_t revision = 0;
};

// The low battery alert's beat, `age` seconds after it came up. Only as many beats as fit before the alert goes.
struct Beat { float open = 0.0f, ring = 0.0f; };
constexpr float kFirstBeat = 0.7f, kBeatEvery = 1.2f;
inline float BeatsIn(double seconds) { return std::max(1.0f, std::floor((static_cast<float>(seconds) - kFirstBeat) / kBeatEvery)); }
inline Beat LowBatteryBeat(float age, float beats) {
	const float at = (age - kFirstBeat) / kBeatEvery;
	if (at <= 0.0f || at >= beats) return {};
	const float t = at - std::floor(at);
	const auto ease = [](float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
	const float left = 1.0f - t;
	return {1.0f - left * left * left, ease(t / 0.2f) * (1.0f - ease((t - 0.4f) / 0.6f))};
}

struct Battery {
	int percent = -1;   // -1: no battery
	bool plugged = false, saver = false;
	bool operator==(const Battery&) const = default;
};

// In seconds: for an alert that is seen at a glance, and for one that has to be read.
struct Times {
	double quick = 3.5, toRead = 6.0;   // until the settings are read
	bool operator==(const Times&) const = default;
};
// Each kind has one place, and notifications can wait behind the one on screen.
struct State {
	Times times;
	NotificationSnapshot notification;
	LockKeySnapshot lockKey;
	OutputSnapshot output;
	StatusSnapshot status;
	BatteryAlertSnapshot batteryAlert;
	std::deque<NotificationSnapshot> toasts;
	// The island is open: notifications and a low battery wait until it has closed.
	bool held = false;
	std::optional<BatteryAlertSnapshot> lowBattery;   // waiting
	bool dndUntold = false;   // Do Not Disturb came on without its alert being seen
	double pausedUntil = 0.0;   // in NowSeconds. 0: not paused
	bool yields = false;   // what waited is pointed at: the island is wanted back, so the rest waits again
	Battery battery;
	uint64_t lastRevision = 0;
};

struct NotificationsArrived { std::vector<NotificationSnapshot> items; };   // oldest first
struct NotificationIconFound { std::wstring aumid; PixelsRef icon; };   // never for an empty id
enum class AlertKind { Notification, LockKey, Output, Status, Battery };
struct AlertDismissed {
	AlertKind kind;
	uint64_t revision;
	bool operator==(const AlertDismissed&) const = default;
};
struct QuickPassed {};              // the island is open: what only confirms something isn't shown any more
struct AlertsHeld { bool held = false; };   // the island has opened, or closed again
struct AlertPointed { bool on = false, yields = false; };     // the pointer has come onto the alert, or left it
struct NotificationOpened { NotificationSnapshot what; };   // it was clicked
struct AppsChosen { std::vector<std::wstring> apps; };      // whose notifications show: see FromAChosenApp
struct NotificationsCleared {};     // with all that wait
struct AlertsDismissed {};          // the one that is up, and the notifications that wait

struct AlertsPaused { double until = 0.0; };   // in NowSeconds. 0: not paused

struct LockKeyPressed { bool on = false; LockKey key = LockKey::Caps; };
struct OutputChanged { std::wstring name; winrt::guid device{}; };
struct StatusRaised { StatusKind kind = StatusKind::Bluetooth; std::wstring title, detail; bool on = false; winrt::guid device{}; };
struct BatteryAlertRaised { BatteryAlertKind kind = BatteryAlertKind::Charging; std::wstring title, detail; int percent = 0; };
struct DoNotDisturbBlocked { uint64_t revision = 0; bool seen = false; };   // its alert's. A full-screen app or the Snipping Tool is in front. `seen`: only since then
struct AlertTimesSet { Times times; };
struct BatteryRead { Battery battery; };

// Effect: what was dismissed on the island leaves Windows' notification center as well.
struct RemoveFromWindows { std::vector<WindowsId> ids; };
// Effect: opens the app one came from. Only once that has surely worked does it leave Windows as well.
struct OpenSender { std::wstring aumid, app; std::vector<WindowsId> ids; };
using Event = std::variant<NotificationsArrived, NotificationIconFound, AlertDismissed, NotificationOpened, AppsChosen, QuickPassed, AlertsHeld, AlertPointed, NotificationsCleared, AlertsDismissed, AlertsPaused, LockKeyPressed, OutputChanged, StatusRaised, BatteryAlertRaised, DoNotDisturbBlocked, AlertTimesSet, BatteryRead>;

}
