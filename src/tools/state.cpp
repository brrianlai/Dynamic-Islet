// Timer, stopwatch and reminders
//
// Their state, and the events that change it. What follows from each event is in events.cpp.
namespace Tools {

using ToolClock = std::chrono::steady_clock;
using ToolMs = std::chrono::milliseconds;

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
};

struct StopwatchState {
    bool running = false;
    ToolClock::time_point startedAt{};
    ToolMs banked{0};             // time from earlier runs, before the last pause
    ToolClock::time_point stoppedAt{};
    std::vector<ToolMs> laps;     // the total at each Lap press
    ToolMs Elapsed(ToolClock::time_point now) const {
        return banked + (running ? std::chrono::duration_cast<ToolMs>(now - startedAt) : ToolMs(0));
    }
    bool Active() const { return running || banked.count() > 0; }
};

enum class Repeat { Never, Daily, Weekdays, Weekly, Monthly };   // saved as numbers: new ones go at the end

struct Reminder {
    int64_t id = 0;
    int64_t dueUnix = 0;         // UTC seconds
    std::wstring message;
    bool firing = false;         // on the island now, or waiting its turn; not saved
    double tickedAt = 0.0;       // ticked off in the list just now: it goes in a moment, unless it is unticked
    Repeat repeat = Repeat::Never;
    int64_t startUnix = 0;       // what the repeats count from. A snooze moves dueUnix and leaves this alone
    bool removed = false;        // ... and it was cleared, not done: a repeating one goes too
    int clearing = 0;            // with which others (State::clearings)

    bool Leaves() const { return tickedAt > 0.0 && (removed || repeat == Repeat::Never); }
    bool ComesBack() const { return tickedAt > 0.0 && !removed && repeat != Repeat::Never; }   // at its next time
};

// What waits for a tap on the island: a reminder that is due, or a timer that ran out.
struct ToolAlertItem {
    bool timer = false;
    int64_t reminderId = 0;
    std::wstring title, message;
};

std::wstring Hundredths(ToolMs ms) { return std::format(L"{:02}", (ms.count() / 10) % 100); }
std::wstring FormatDuration(ToolMs ms, bool hundredths = false) {
    const int64_t total = ms.count();
    const int64_t s = total / 1000, h = s / 3600, m = (s / 60) % 60, sec = s % 60;
    std::wstring out = h > 0 ? std::format(L"{}:{:02}:{:02}", h, m, sec) : std::format(L"{}:{:02}", m, sec);
    return hundredths ? out + L"." + Hundredths(ms) : out;
}

constexpr double kNotThisOneSec = 0.4;
constexpr double kTickSec = 7.0;   // reminders that were ticked off stay this long after the last tick, in case it was a slip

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
    double answerableAt = 0.0;          // until then a click was meant for the one that was just there
    std::vector<Reminder> reminders;
    int64_t nextId = 1;
    int clearings = 0;                  // counts them, for undoing the last one
    bool AnyRemoved() const { return std::any_of(reminders.begin(), reminders.end(), [](const Reminder& r) { return r.removed; }); }
    // The last time one was ticked off. The ticked ones leave together, so no row moves while others are being ticked.
    double LastTick() const {
        double last = 0.0;
        for (const Reminder& r : reminders) last = std::max(last, r.tickedAt);
        return last;
    }
};

struct TimerStarted { ToolMs duration{0}; std::wstring message; };
struct TimerToggled {};                 // start, pause or resume
struct TimerExtended { ToolMs more{0}; };
struct TimerScrubbed { ToolMs length{0}; };   // the dial: what is left, or the length to start with
struct TimerCancelled {};
struct StopwatchToggled {};
struct StopwatchLapped {};              // a lap while it runs, a reset while it is stopped
struct ReminderSaved { int64_t id = 0, dueUnix = 0; std::wstring message; Repeat repeat = Repeat::Never; };   // id 0: a new one
struct ReminderDeleted { int64_t id = 0; };
struct RemindersCleared {};
struct RemindersBroughtBack {};         // what was cleared last, one or all of them, while it is still there
struct ReminderTicked { int64_t id = 0; };   // off, or back on
struct AlertAnswered { bool snooze = false; int snoozeMin = 0; };
// @testing
struct AlertTried { bool timer = false; };   // from the test menu: only how it looks and sounds
// @end testing
struct TimePassed { bool reminders = true; };   // something is due; false: leave the reminders alone
struct RemindersLoaded { std::vector<Reminder> list; };   // from the storage

using Action = std::variant<TimerStarted, TimerToggled, TimerExtended, TimerScrubbed, TimerCancelled, StopwatchToggled, StopwatchLapped,
                               ReminderSaved, ReminderDeleted, RemindersCleared, RemindersBroughtBack, ReminderTicked, AlertAnswered, TimePassed,
// @testing
                               AlertTried,
// @end testing
                               RemindersLoaded>;
// An action, with the moment it happened: the rules need more than one clock.
struct Happened { Action what; ToolTime at; };
using Event = std::variant<Happened>;

struct Ring { bool timer = false; };                    // the sound of a timer, or of a reminder
struct Hush {};                                         // stops it
struct SaveReminders { std::vector<Reminder> list; };

}  // namespace Tools
