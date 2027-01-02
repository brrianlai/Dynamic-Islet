// Timer, stopwatch, and reminders
//
// Their state, and the events that change it (events.cpp).
namespace Tools {

using ToolClock = std::chrono::steady_clock;
using ToolMs = std::chrono::milliseconds;

enum class LiveTool { None, Timer, Stopwatch };   // the one on the small pill (LiveToolNow)

struct TimerState {
	enum class Phase { Idle, Running, Paused };
	Phase phase = Phase::Idle;
	ToolMs duration = std::chrono::minutes(5);   // the length that was picked; Start uses it again
	ToolMs total = duration;                     // this run's length: a snooze, or with minutes added on the way
	ToolClock::time_point endsAt{};
	ToolMs left{0};                              // while paused
	ToolClock::time_point pausedAt{};
	std::wstring message;
	ToolMs Remaining(ToolClock::time_point now) const {
		if (phase == Phase::Running) return std::max(ToolMs(0), std::chrono::duration_cast<ToolMs>(endsAt - now));
		if (phase == Phase::Paused) return left;
		return duration;
	}
	bool operator==(const TimerState&) const = default;
};

constexpr size_t kMaxReminders = 50, kMaxMessage = 200, kMaxLaps = 2000;   // so that they fit where they are saved (events.cpp)
struct StopwatchState {
	bool running = false;
	ToolClock::time_point startedAt{};
	ToolMs banked{0};             // from earlier runs, before the last pause
	ToolClock::time_point stoppedAt{};
	std::vector<ToolMs> laps;     // the total at each Lap press
	ToolMs Elapsed(ToolClock::time_point now) const {
		return banked + (running ? std::chrono::duration_cast<ToolMs>(now - startedAt) : ToolMs(0));
	}
	bool Active() const { return running || banked.count() > 0; }
	bool CanLap() const { return running && laps.size() < kMaxLaps; }
	bool operator==(const StopwatchState&) const = default;
};

// What a restart leaves as it was: the timer and the stopwatch, if they run or are paused.
struct Clocks {
	std::optional<TimerState> timer;
	std::optional<StopwatchState> stopwatch;
	bool operator==(const Clocks&) const = default;
};

constexpr int kAllDayHour = 9;
struct Reminder {
	int64_t id = 0;
	int64_t dueUnix = 0;         // UTC seconds. 0: no date, so it never alerts
	std::wstring message;
	bool allDay = false;         // no time of its own: its alert comes at kAllDayHour
	bool firing = false;         // on the island now, or waiting its turn; not saved
	bool seen = false;           // its alert was opened: it stays in the list until it is ticked off, and is no longer coming up
	double tickedAt = 0.0;       // ticked off in the list just now: it goes in a moment, unless it is unticked
	bool removed = false;        // ... and it was cleared, not done
	int clearing = 0;            // with which others (State::clearings)
	bool Dated() const { return dueUnix > 0; }
	bool Waits() const { return Dated() && !firing && !seen && tickedAt <= 0.0; }   // for its time to come
};

// Waits for a tap on the island.
struct ToolAlertItem {
	bool timer = false;
	int64_t reminderId = 0;
	std::wstring title, message;
	int64_t id = 0;   // a new one for each alert
	ToolMs length{0};                   // of a timer: how long it ran, and since when it is up
	ToolClock::time_point endedAt{};
	int64_t missedUnix = 0;             // it ran out while the island was gone, a minute ago or more: when, in UTC seconds
};

std::wstring Hundredths(ToolMs ms) { return std::format(L"{:02}", (ms.count() / 10) % 100); }
std::wstring FormatDuration(ToolMs ms, bool hundredths = false) {
	const int64_t total = ms.count();
	const int64_t s = total / 1000, h = s / 3600, m = (s / 60) % 60, sec = s % 60;
	std::wstring out = h > 0 ? std::format(L"{}:{:02}:{:02}", h, m, sec) : std::format(L"{}:{:02}", m, sec);
	return hundredths ? out + L"." + Hundredths(ms) : out;
}

constexpr double kNotThisOneSec = 0.4;
constexpr double kTickSec = 7.0;   // how long reminders that were ticked off stay after the last tick, in case it was a slip

// The time, in the three ways the tools need it.
struct ToolTime {
	ToolClock::time_point clock;
	int64_t unix = 0;       // UTC seconds
	double seconds = 0.0;   // NowSeconds()
};

struct State {
	TimerState timer;
	StopwatchState stopwatch;
	std::deque<ToolAlertItem> alerts;   // the first is on screen, the rest are queued
	double alertShownAt = 0.0;
	int64_t lastAlert = 0;
	double answerableAt = 0.0;          // until then, a click on its buttons was meant for the one that was just there
	std::vector<Reminder> reminders;
	int64_t nextId = 1;
	int clearings = 0;                  // for undoing the last one
	Clocks Kept() const {
		return {timer.phase != TimerState::Phase::Idle ? std::optional(timer) : std::nullopt, stopwatch.Active() ? std::optional(stopwatch) : std::nullopt};
	}
	bool Full() const { return reminders.size() >= kMaxReminders; }   // with those ticked off, as they can come back
	const Reminder* Find(int64_t id) const {
		const auto at = std::ranges::find(reminders, id, &Reminder::id);
		return at == reminders.end() ? nullptr : &*at;
	}
	bool AnyRemoved() const { return std::ranges::any_of(reminders, &Reminder::removed); }
	// The last time one was ticked off. The ticked ones leave together, so no row moves while others are being ticked.
	double LastTick() const {
		double last = 0.0;
		for (const Reminder& r : reminders) last = std::max(last, r.tickedAt);
		return last;
	}
};

struct TimerStarted { ToolMs duration{0}; std::wstring message; };
struct TimerToggled {};                 // start, pause or resume
struct TimerPaused {};                  // these two do nothing in any other state, for a menu that was open meanwhile
struct TimerResumed {};
struct TimerExtended { ToolMs more{0}; };
struct TimerSet { ToolMs length{0}; std::wstring message; };   // what to start with. Nothing while one is going
struct TimerCanceled {};
struct StopwatchToggled {};
struct StopwatchPaused {};
struct StopwatchResumed {};             // or started
struct StopwatchLapped {};              // only while it runs
struct StopwatchCleared {};
struct ReminderSaved { int64_t id = 0, dueUnix = 0; std::wstring message; bool allDay = false; };   // id 0: a new one, if there is room
struct ReminderDeleted { int64_t id = 0; };
struct RemindersCleared {};
struct RemindersBroughtBack {};         // what was cleared last, while it is still there
struct ReminderTicked { int64_t id = 0; };   // off, or back on
// Again: a timer runs once more, and a reminder comes back after `snoozeMin`. Open: its page shows instead. A timer is
// over then, and a reminder waits there to be ticked off.
enum class Answer { Done, Again, Open };
struct AlertAnswered {
	Answer answer = Answer::Done;
	int snoozeMin = 0;
	int64_t alert = 0;
};
// @testing
struct AlertTried { bool timer = false; };   // from the test menu: only how it looks and sounds
// @end testing
struct TimePassed { bool reminders = true; };   // something is due; false: leave the reminders alone
struct RemindersLoaded { std::vector<Reminder> list; };
struct ClocksLoaded { Clocks clocks; };

using Action = std::variant<TimerStarted, TimerToggled, TimerPaused, TimerResumed, TimerExtended, TimerSet, TimerCanceled,
							   StopwatchToggled, StopwatchPaused, StopwatchResumed, StopwatchLapped, StopwatchCleared,
							   ReminderSaved, ReminderDeleted, RemindersCleared, RemindersBroughtBack, ReminderTicked, AlertAnswered, TimePassed,
// @testing
							   AlertTried,
// @end testing
							   RemindersLoaded, ClocksLoaded>;
// An action, with the moment it happened.
struct Happened { Action what; ToolTime at; };
using Event = std::variant<Happened>;

struct Ring { bool timer = false; };                    // of a timer, or of a reminder
struct Hush {};                                         // stops the sound
struct SaveReminders { std::vector<Reminder> list; };
struct SaveClocks { Clocks clocks; };

}
