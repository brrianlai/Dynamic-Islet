// Control centre
//
// The pages, their buttons, and what each does. All of it runs on the window thread. The state is in state.cpp, what
// changes it in events.cpp, and the forms are in forms.cpp.
namespace Tools {

// Hit ids for HitKind::Tool.
namespace ToolHit {
    constexpr int kScreenshot = 0, kCalculator = 1, kReminders = 2, kTimer = 3, kStopwatch = 4;
    constexpr int kBack = 20;
    constexpr int kPresetFirst = 21, kPresetCount = 3;   // 21..23: the timer presets in kTimerPresetsMin order
    constexpr int kCustom = 27;
    constexpr int kTimerStart = 30, kTimerReset = 31, kDial = 32;
    constexpr int kSwStart = 40, kSwLap = 41;
    constexpr int kAlertSnooze = 50, kAlertDismiss = 51;
    // The forms' text fields, then their buttons.
    constexpr int kFieldHours = 60, kFieldMinutes = 61, kFieldSeconds = 62, kFieldMessage = 63;
    constexpr bool IsTextField(int id) { return id >= kFieldHours && id <= kFieldMessage; }
    constexpr int kSubmit = 70, kDelete = 71, kAmPm = 74;
    constexpr int kSoonFirst = 75, kSoonCount = 2;     // in 15 minutes, in an hour
    constexpr int kDayRow = 150, kDayCount = 5;        // today and the days after it
    constexpr int kDayLabel = 79;                      // another day: opens the date picker. The keys move the day from here
    constexpr int kReminderNew = 80;
    constexpr int kAddFirst = 85;                      // 85..87: more time for a running timer, in kAddMin order
    constexpr int kMonthBack = 90, kMonthNext = 91, kMonthToday = 92;
    constexpr int kDayFirst = 100;                     // 101..131: the days in the date picker
    constexpr int kLapList = 140, kReminderList = 141; // where the wheel scrolls; nothing to click
    constexpr int kUpcoming = 142, kUpcomingCount = 3; // the reminders beside the calendar
    constexpr int kReminderFirst = 1000;               // the reminder list: 1000 on opens one, 2000 on ticks it off
    constexpr int kReminderTick = 2000;
    constexpr bool IsPlainArea(int id) { return id == kLapList || id == kReminderList; }
}
constexpr int kTimerPresetsMin[ToolHit::kPresetCount] = {5, 15, 30};
constexpr int kAddMin[3] = {1, 5, 10};

// The control centre's pages.
namespace ToolPage {
    constexpr int kGrid = 0, kTimer = 1, kStopwatch = 2, kTimerForm = 3, kReminders = 4, kReminderForm = 5,
                  kDatePicker = 6;
    // How many steps in from the grid, so going deeper slides one way and coming back the other.
    constexpr bool IsSheet(int page) { return page != kGrid && page != kDatePicker; }   // comes up from below
    constexpr int Depth(int page) { return page == kGrid ? 0 : page == kDatePicker ? 3 : page == kTimerForm || page == kReminderForm ? 2 : 1; }
}

// Timer dial
//
// A ruler with a tick for every minute that is pulled along under a line in the middle, to the left for more time. It
// comes to rest on a whole minute, and runs on a little when it is let go of in a swing.
struct TimerDial {
    static constexpr float kSpan = 30.0f, kMost = 120.0f, kGives = 3.0f;   // in minutes; kSpan is how many show, kGives how far it goes past its ends
    struct Spot { double at = 0.0; float minutes = 0.0f; };
    bool held = false, dragged = false;
    float minutes = 0.0f;          // under the line while it is held
    float from = 0.0f, clicked = 0.0f, grabX = 0.0f, pxPerMinute = 1.0f;   // in client pixels
    Spot before{}, last{};         // where it was a moment ago, for its speed
    double movedAt = 0.0;

    // The minute at the ruler's left end while `at` is under the line.
    static float Start(float at) { return at - kSpan * 0.5f; }
    float Most() const { return std::max(kMost, from); }
    void Press(float x, float left, float right, float at, double now) {
        const float px = (right - left) / kSpan;
        *this = {.held = true, .minutes = at, .from = at, .clicked = Start(at) + (x - left) / px, .grabX = x, .pxPerMinute = px,
                 .before = {now, at}, .last = {now, at}, .movedAt = now};
    }
    void Move(float x, double now) {
        dragged |= std::fabs(x - grabX) > 3.0f;
        if (!held || !dragged) return;
        const float to = from - (x - grabX) / pxPerMinute;
        const float past = to < 1.0f ? to - 1.0f : to > Most() ? to - Most() : 0.0f;
        minutes = std::max(0.0f, to - past + std::copysign(kGives * (1.0f - std::exp(-std::fabs(past) / 10.0f)), past));   // it gives less and less past the ends
        if (now - last.at >= 0.03) before = std::exchange(last, {now, minutes});
        movedAt = now;
    }
    // Where it comes to rest. A click without a drag brings the minute that was clicked under the line; on the line itself
    // it changes nothing.
    std::optional<float> Release(double now) {
        held = false;
        float to = clicked;
        if (dragged) {
            constexpr float kSwing = 20.0f;   // minutes a second; any slower and it stays where it was put
            const float speed = now - movedAt < 0.06 && now > before.at ? (minutes - before.minutes) / static_cast<float>(now - before.at) : 0.0f;
            to = minutes + std::copysign(std::clamp((std::fabs(speed) - kSwing) * 0.25f, 0.0f, 40.0f), speed);
        } else if (std::fabs(clicked - from) < 0.5f) {
            return std::nullopt;
        }
        return std::clamp(std::round(to), 1.0f, Most());
    }
};

// How the tools are shown, which isn't part of the state.
struct Ui {
    TimerDial dial;
    Drawn<int> page{ToolPage::kGrid};
    ScrollList lapScroll, reminderScroll;
    bool holdClosed = false;   // an alert was answered: stay small until the pointer has left
    int visitPage = 0, pageBehind = -1;   // the page that pointing at the timer led to, and the one it took the place of, or -1
    bool loaded = false;       // the reminders have been read from storage
};
Ui g_ui;

// Window thread: the tools as they are now, with every click so far.
const State& Latest() { return *StateStore::app.tools; }

void Do(Action what) { Send(Happened{std::move(what), {ToolClock::now(), UnixNowSeconds(), NowSeconds()}}); }

void LoadReminders() {
    if (g_ui.loaded) return;
    g_ui.loaded = true;
    std::vector<wchar_t> buf(65536);
    const size_t n = Wh_GetStringValue(L"Reminders", buf.data(), buf.size());
    std::vector<Reminder> list = RemindersFrom(std::wstring(buf.data(), std::min(n, buf.size())));
    if (!list.empty()) Do(RemindersLoaded{std::move(list)});
}

// The seconds until the next timer or reminder is due, for loops that otherwise sleep.
double SecondsToNextTool(const Settings& settings) {
    double best = 1e9;
    if (Latest().timer.phase == TimerState::Phase::Running) {
        best = std::chrono::duration<double>(Latest().timer.endsAt - ToolClock::now()).count();
    }
    if (!settings.controlCentre) return std::max(0.0, best);   // PollTools leaves reminders alone then
    if (const double ticked = Latest().LastTick(); ticked > 0.0) best = std::min(best, kTickSec - (NowSeconds() - ticked));
    const int64_t nowUnix = UnixNowSeconds();
    for (const Reminder& r : Latest().reminders) {
        if (r.tickedAt <= 0.0 && !r.firing) best = std::min(best, static_cast<double>(r.dueUnix - nowUnix));
    }
    return std::max(0.0, best);
}

// Rings what is due. Returns true when something new needs showing.
bool PollTools(const Settings& settings) {
    if (settings.controlCentre) LoadReminders();
    if (SecondsToNextTool(settings) > 0.0) return false;
    const size_t waiting = Latest().alerts.size();
    Do(TimePassed{settings.controlCentre});
    return Latest().alerts.size() > waiting;
}

// Snooze (or dismiss) the alert on screen.
void AnswerToolAlert(bool snooze, const Settings& settings) {
    if (Latest().alerts.empty()) return;
    Do(AlertAnswered{snooze, settings.snoozeMin});
}
// @testing
void StartTimer(ToolMs duration, std::wstring message) { Do(TimerStarted{duration, std::move(message)}); }
// @end testing
void ToggleTimer() { Do(TimerToggled{}); }
void AddTimerTime(ToolMs more) { Do(TimerExtended{more}); }
float TimerMinutes() { return static_cast<float>(Latest().timer.Remaining(ToolClock::now()).count()) / 60000.0f; }
void SetTimerMinutes(float minutes) { Do(TimerScrubbed{ToolMs(std::llround(minutes * 60000.0f))}); }
void SetTimer(ToolMs length, std::wstring message) { Do(TimerScrubbed{length, std::move(message)}); }   // it waits for Start
void NudgeTimer(int by) {   // to the next whole minute
    const float at = TimerMinutes();
    SetTimerMinutes(std::clamp(by > 0 ? std::floor(at + 0.02f) + 1.0f : std::ceil(at - 0.02f) - 1.0f, 1.0f, std::max(TimerDial::kMost, at)));
}
void ResetTimer() { Do(TimerCancelled{}); }
void ToggleStopwatch() { Do(StopwatchToggled{}); }
void LapOrResetStopwatch() {
    if (!Latest().stopwatch.running) g_ui.lapScroll = ScrollList{};
    Do(StopwatchLapped{});
}
void ClearStopwatch() {
    if (Latest().stopwatch.running) ToggleStopwatch();
    if (Latest().stopwatch.Active()) LapOrResetStopwatch();
}

void LaunchToolApp(int id) {
    const wchar_t* target = id == ToolHit::kScreenshot ? L"ms-screenclip:" : L"calc.exe";
    g_slowWork.Post([target] { ShellExecuteW(nullptr, L"open", target, nullptr, nullptr, SW_SHOWNORMAL); });
}

// What the small pill beside the island shows: the timer before the stopwatch. One that is paused leaves the pill after
// a few minutes. It keeps its time, and comes back when it is resumed.
enum class LiveTool { None, Timer, Stopwatch };
LiveTool LiveToolNow(const State& tools) {
    const auto stays = [now = ToolClock::now()](ToolClock::time_point since) { return now - since < std::chrono::minutes(5); };
    const TimerState& t = tools.timer;
    if (t.phase == TimerState::Phase::Running || (t.phase == TimerState::Phase::Paused && stays(t.pausedAt))) return LiveTool::Timer;
    const StopwatchState& s = tools.stopwatch;
    if (s.running || (s.Active() && stays(s.stoppedAt))) return LiveTool::Stopwatch;
    return LiveTool::None;
}

// The list a hit belongs to, for the wheel; null when there is nothing more to scroll to.
ScrollList* ListUnder(int id) {
    if (CurrentTab(*CurrentSettings()) != Tab::Control) return nullptr;   // the calendar has reminders too, but no list
    ScrollList* list = id == ToolHit::kLapList ? &g_ui.lapScroll
                       : id == ToolHit::kReminderList || id >= ToolHit::kReminderFirst ? &g_ui.reminderScroll : nullptr;
    return list && list->Max() > 0.0f ? list : nullptr;
}
// The keys are on a reminder, or on its circle: the list scrolls to it.
constexpr float kReminderRowH = 38.0f;
void BringIntoSight(int id) {
    ScrollList* list = id >= ToolHit::kReminderFirst ? ListUnder(id) : nullptr;
    const int row = (id - ToolHit::kReminderFirst) % (ToolHit::kReminderTick - ToolHit::kReminderFirst);
    if (list) list->Show(static_cast<float>(row) * kReminderRowH, static_cast<float>(row + 1) * kReminderRowH);
}

}  // namespace Tools
