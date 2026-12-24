// Tests for src/tools/events.cpp: the timer, stopwatch, reminders and their alerts, with a clock of their own.
int g_failures = 0;
#define CHECK(cond) \
    do { if (!(cond)) { ++g_failures; std::printf("  FAILED %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)

using std::chrono::minutes;
using std::chrono::seconds;

struct Bench {
    AppState app;
    Tools::ToolTime now{Tools::ToolClock::time_point(std::chrono::hours(1)), 1'000'000, 500.0};
    const Tools::State& S() const { return *app.tools; }
    Outcome Send(Tools::Action e) { return Reducer::Apply(app, Tools::Happened{std::move(e), now}, now.seconds); }
    Outcome Wait(int sec, bool reminders = true) {
        now.clock += seconds(sec);
        now.unix += sec;
        now.seconds += sec;
        return Send(Tools::TimePassed{reminders});
    }
    Tools::ToolMs Left() const { return S().timer.Remaining(now.clock); }
};
template <typename T>
const T* Asked(const Outcome& out) {
    for (const Effect& e : out.effects) {
        if (const T* is = std::get_if<T>(&e)) return is;
    }
    return nullptr;
}
bool Rang(const Outcome& out, bool timer) {
    const Tools::Ring* ring = Asked<Tools::Ring>(out);
    return ring && ring->timer == timer;
}
bool Saved(const Outcome& out) { return Asked<Tools::SaveReminders>(out) != nullptr; }

void ATimerRunsPausesAndRings() {
    Bench b;
    CHECK(b.Send(Tools::TimerStarted{minutes(2), L"tea"}).changed);
    CHECK(!b.Wait(30).changed && b.Left() == seconds(90));   // nothing to draw or do in between
    b.Send(Tools::TimerToggled{});
    CHECK(!b.Wait(600).changed && b.Left() == seconds(90));
    b.Send(Tools::TimerToggled{});
    b.Send(Tools::TimerExtended{minutes(1)});
    CHECK(b.Left() == seconds(150));
    CHECK(!Rang(b.Wait(149), true));
    const Outcome rang = b.Wait(1);
    CHECK(Rang(rang, true) && rang.changed && !Saved(rang));
    CHECK(b.S().alerts.size() == 1 && b.S().alerts[0].message == L"tea" && b.S().alertShownAt == b.now.seconds);
    CHECK(!Rang(b.Wait(5), true));   // once
    CHECK(b.Left() == minutes(2));
}
void TheDialSetsTheTimeLeft() {
    Bench b;
    b.Send(Tools::TimerScrubbed{minutes(10)});
    CHECK(b.S().timer.phase == Tools::TimerState::Phase::Idle && b.S().timer.duration == minutes(10));
    b.Send(Tools::TimerToggled{});
    b.Send(Tools::TimerScrubbed{minutes(4)});
    CHECK(b.Left() == minutes(4) && b.S().timer.total == minutes(4));
    b.Send(Tools::TimerToggled{});
    b.Send(Tools::TimerScrubbed{minutes(12)});
    CHECK(b.Left() == minutes(12) && b.S().timer.total == minutes(12));   // still paused
    b.Send(Tools::TimerToggled{});
    b.Wait(60);
    CHECK(b.Left() == minutes(11) && b.S().timer.duration == minutes(10));   // the next one starts from the length picked
}
void ATimerWithoutAMessageSaysHowLong() {
    Bench b;
    b.Send(Tools::TimerStarted{minutes(5), L""});
    b.Wait(300);
    CHECK(b.S().alerts.size() == 1 && b.S().alerts[0].message == L"5:00 is up");
}
void SnoozeRunsItAgain() {
    Bench b;
    b.Send(Tools::TimerStarted{minutes(1), L""});
    b.Wait(60);
    const Outcome out = b.Send(Tools::AlertAnswered{true, 10});
    CHECK(Asked<Tools::Hush>(out) && out.changed && !Saved(out) && b.S().alerts.empty());
    CHECK(b.Left() == minutes(10) && b.S().timer.duration == minutes(1));
    CHECK(!b.Send(Tools::AlertAnswered{true, 10}).changed);   // nothing left to answer
}
void TheStopwatchKeepsItsTime() {
    Bench b;
    b.Send(Tools::StopwatchToggled{});
    b.Wait(10);
    b.Send(Tools::StopwatchLapped{});
    b.Send(Tools::StopwatchToggled{});
    b.Wait(100);
    b.Send(Tools::StopwatchToggled{});
    b.Wait(5);
    CHECK(b.S().stopwatch.Elapsed(b.now.clock) == seconds(15));
    CHECK(b.S().stopwatch.laps.size() == 1 && b.S().stopwatch.laps[0] == seconds(10));
    b.Send(Tools::StopwatchToggled{});
    b.Send(Tools::StopwatchLapped{});
    CHECK(!b.S().stopwatch.Active() && b.S().stopwatch.laps.empty());
}
void RemindersQueueUp() {
    Bench b;
    CHECK(Saved(b.Send(Tools::ReminderSaved{0, b.now.unix + 60, L"a"})));
    b.Send(Tools::ReminderSaved{0, b.now.unix + 60, L""});
    CHECK(b.S().reminders[0].id != b.S().reminders[1].id);
    CHECK(!b.Wait(60, false).changed && b.S().alerts.empty());   // the control centre is off
    CHECK(Rang(b.Wait(0), false) && b.S().alerts.size() == 2 && b.S().alerts[1].message == L"Reminder");
    const int64_t first = b.S().alerts[0].reminderId, second = b.S().alerts[1].reminderId;
    b.Send(Tools::ReminderDeleted{first});
    b.Send(Tools::ReminderTicked{first});
    b.Send(Tools::ReminderSaved{first, b.now.unix + 999, L"new"});    // on the island: only the words change
    CHECK(b.S().reminders.size() == 2 && b.S().reminders[0].tickedAt == 0.0 && b.S().reminders[0].dueUnix <= b.now.unix);
    CHECK(Saved(b.Send(Tools::AlertAnswered{true, 5})));
    CHECK(b.S().reminders[0].dueUnix == b.now.unix + 300 && !b.S().reminders[0].firing);
    CHECK(!b.Send(Tools::AlertAnswered{false, 5}).changed);   // too soon: meant for the first one
    b.Wait(1);
    b.Send(Tools::AlertAnswered{false, 5});
    CHECK(b.S().reminders.size() == 1 && b.S().reminders[0].id == first && first != second);
    CHECK(Rang(b.Wait(300), false));
}
// It rings until it is stopped, so its button can't wait behind a reminder's.
void ATimerGoesBeforeReminders() {
    Bench b;
    b.Send(Tools::ReminderSaved{0, b.now.unix + 60, L"a"});
    b.Send(Tools::ReminderSaved{0, b.now.unix + 70, L"b"});
    b.Send(Tools::TimerStarted{seconds(65), L"tea"});
    b.Wait(60);
    b.Wait(5);
    CHECK(b.S().alerts.size() == 2 && b.S().alerts[0].timer && b.S().alertShownAt == b.now.seconds);
    CHECK(!b.Send(Tools::AlertAnswered{false, 5}).changed);   // this click was on its way to the reminder
    const double shown = b.S().alertShownAt;
    b.Wait(5);
    CHECK(b.S().alerts.size() == 3 && b.S().alerts[2].message == L"b" && b.S().alertShownAt == shown);   // what is up stays as it is
    b.Send(Tools::AlertAnswered{false, 5});
    CHECK(b.S().alerts.size() == 2 && b.S().alerts[0].message == L"a");
}
// Two sounds at once would cut each other off.
void ATimerAndAReminderTogetherRingOnce() {
    Bench b;
    b.Send(Tools::ReminderSaved{0, b.now.unix + 60, L"a"});
    b.Send(Tools::TimerStarted{seconds(60), L"tea"});
    const Outcome out = b.Wait(60);
    CHECK(b.S().alerts.size() == 2 && b.S().alerts[0].timer && Rang(out, true));
    CHECK(std::count_if(out.effects.begin(), out.effects.end(), [](const Effect& e) { return std::holds_alternative<Tools::Ring>(e); }) == 1);
}
void ATickCanBeTakenBack() {
    Bench b;
    b.Send(Tools::ReminderSaved{0, b.now.unix + 1000, L"a"});
    b.Send(Tools::ReminderTicked{1});
    b.Wait(1);
    b.Send(Tools::ReminderTicked{1});
    CHECK(!Saved(b.Wait(10)) && b.S().reminders.size() == 1);
    b.Send(Tools::ReminderTicked{1});
    CHECK(Saved(b.Wait(static_cast<int>(Tools::kTickSec) + 1)) && b.S().reminders.empty());
}

// The way every version so far has saved them.
void OldRemindersStillLoad() {
    const std::wstring saved = L"3\t1767225600\tCall the bank\n7\t1767312000\ttab\\tline\\nslash\\\\\nbroken\n0\t5\tno id\n9\t1767400000\t\n";
    const std::vector<Tools::Reminder> list = Tools::RemindersFrom(saved);
    CHECK(list.size() == 3);
    if (list.size() != 3) return;
    CHECK(list[0].id == 3 && list[0].dueUnix == 1767225600 && list[0].message == L"Call the bank");
    CHECK(list[1].message == L"tab\tline\nslash\\" && list[2].message.empty());
    CHECK(Tools::TextOf(list) == L"3\t1767225600\tCall the bank\n7\t1767312000\ttab\\tline\\nslash\\\\\n9\t1767400000\t\n");
    Bench b;
    b.Send(Tools::RemindersLoaded{list});
    const Outcome out = b.Send(Tools::ReminderSaved{0, 1767500000, L"new"});
    CHECK(b.S().reminders.size() == 4 && b.S().reminders[3].id == 10);   // no number twice
    CHECK(Asked<Tools::SaveReminders>(out) && Asked<Tools::SaveReminders>(out)->list.size() == 4);
}

// Local, at a time of day, so the days can be counted whatever the time zone is.
int64_t At(int year, int month, int day, int hour, int minute = 0) {
    SYSTEMTIME t{};
    t.wYear = static_cast<WORD>(year), t.wMonth = static_cast<WORD>(month), t.wDay = static_cast<WORD>(day);
    t.wHour = static_cast<WORD>(hour), t.wMinute = static_cast<WORD>(minute);
    return UnixFromLocal(t);
}
void RemindersAreSaved() {
    const std::vector<Tools::Reminder> back = Tools::RemindersFrom(Tools::TextOf({{.id = 1, .dueUnix = 1767225600, .message = L"a\tb"}, {.id = 2, .dueUnix = 1767225600, .message = L"once"}}));
    CHECK(back.size() == 2 && back[0].message == L"a\tb" && back[1].message == L"once" && back[1].dueUnix == 1767225600);
    CHECK(Tools::RemindersFrom(L"3\t99999999999999\tbroken\n").empty());   // no such date
    // One that used to repeat is there once, when it was due next, and is saved like the others.
    const std::vector<Tools::Reminder> old = Tools::RemindersFrom(L"3\t1767225600\tbins\t3\t1767000000\n");
    CHECK(old.size() == 1 && old[0].message == L"bins" && old[0].dueUnix == 1767225600 && Tools::TextOf(old) == L"3\t1767225600\tbins\n");
}
// Several ticked off in a row leave together, so no row moves under the pointer. They are saved as done at once.
void TickedOnesLeaveTogether() {
    Bench b;
    for (const wchar_t* text : {L"a", L"b", L"c"}) b.Send(Tools::ReminderSaved{0, b.now.unix + 9000, text});
    const Outcome out = b.Send(Tools::ReminderTicked{1});
    CHECK(Saved(out) && Asked<Tools::SaveReminders>(out)->list.size() == 2 && b.S().reminders.size() == 3);
    b.Wait(static_cast<int>(Tools::kTickSec) - 1);
    b.Send(Tools::ReminderTicked{2});
    b.Wait(2);
    CHECK(b.S().reminders.size() == 3);
    const Outcome undo = b.Send(Tools::ReminderTicked{2});
    CHECK(Saved(undo) && Asked<Tools::SaveReminders>(undo)->list.size() == 2);
    b.Wait(static_cast<int>(Tools::kTickSec));
    CHECK(b.S().reminders.size() == 2 && b.S().reminders[0].id == 2);
}
// One that is taken out can come back for as long as one that was ticked off, though it is saved as gone at once. Undo is about
// the last thing that was done: the one that was cleared, or all of them. Once more goes back another step.
void ClearedOnesCanComeBack() {
    Bench b;
    for (const wchar_t* text : {L"a", L"b", L"c"}) b.Send(Tools::ReminderSaved{0, b.now.unix + 9000, text});
    const Outcome one = b.Send(Tools::ReminderDeleted{2});
    CHECK(Saved(one) && Asked<Tools::SaveReminders>(one)->list.size() == 2 && b.S().reminders.size() == 3 && b.S().reminders[1].removed);
    const Outcome all = b.Send(Tools::RemindersCleared{});
    CHECK(Asked<Tools::SaveReminders>(all)->list.empty() && b.S().reminders.size() == 3);
    b.Wait(static_cast<int>(Tools::kTickSec) - 1);
    const Outcome back = b.Send(Tools::RemindersBroughtBack{});
    CHECK(Saved(back) && Asked<Tools::SaveReminders>(back)->list.size() == 2 && b.S().reminders[1].removed);   // not the one from before
    CHECK(Asked<Tools::SaveReminders>(b.Send(Tools::RemindersBroughtBack{}))->list.size() == 3 && !b.S().AnyRemoved());
    b.Wait(static_cast<int>(Tools::kTickSec) + 1);
    CHECK(b.S().reminders.size() == 3 && !b.S().reminders[0].removed && b.S().reminders[0].tickedAt == 0.0);
    b.Send(Tools::ReminderDeleted{2});
    b.Send(Tools::ReminderTicked{2});   // its circle brings one back
    CHECK(!b.S().reminders[1].removed && b.S().reminders[1].tickedAt == 0.0);
    b.Send(Tools::ReminderTicked{1});   // done isn't gone: that one stays as it is
    b.Send(Tools::ReminderDeleted{3});
    b.Send(Tools::RemindersBroughtBack{});
    CHECK(b.S().reminders[0].tickedAt > 0.0 && b.S().reminders[2].tickedAt == 0.0);
    b.Send(Tools::RemindersCleared{});
    b.Wait(static_cast<int>(Tools::kTickSec) + 1);
    CHECK(b.S().reminders.empty());
}

int main() {
    RemindersAreSaved();
    TickedOnesLeaveTogether();
    ClearedOnesCanComeBack();
    OldRemindersStillLoad();
    ATimerRunsPausesAndRings();
    TheDialSetsTheTimeLeft();
    ATimerWithoutAMessageSaysHowLong();
    SnoozeRunsItAgain();
    TheStopwatchKeepsItsTime();
    RemindersQueueUp();
    ATimerGoesBeforeReminders();
    ATimerAndAReminderTogetherRingOnce();
    ATickCanBeTakenBack();
    std::printf(g_failures ? "%d check(s) failed\n" : "all tool state tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
