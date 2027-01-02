// Tests for src/tools/events.cpp: the timer, stopwatch, reminders and their alerts, with a clock of their own.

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
    int64_t Up() const { return S().alerts.empty() ? 0 : S().alerts.front().id; }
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
    CHECK(b.S().alerts.size() == 1 && b.S().alerts[0].title == L"tea" && b.S().alertShownAt == b.now.seconds);
    CHECK(!Rang(b.Wait(5), true));   // once
    CHECK(b.Left() == minutes(2));
}
void ALengthIsSetBeforeItStarts() {
    Bench b;
    b.Send(Tools::TimerSet{minutes(0), L"tea"});
    CHECK(!b.Send(Tools::TimerToggled{}).changed && b.S().timer.phase == Tools::TimerState::Phase::Idle);   // nothing to run
    b.Send(Tools::TimerSet{minutes(10), L"tea"});
    b.Send(Tools::TimerToggled{});
    CHECK(b.Left() == minutes(10) && b.S().timer.message == L"tea");
    CHECK(!b.Send(Tools::TimerSet{minutes(4), L""}).changed && b.Left() == minutes(10));   // it is going
}
void ATimerWithoutAMessageSaysHowLong() {
    Bench b;
    b.Send(Tools::TimerStarted{minutes(5), L""});
    b.Wait(300);
    CHECK(b.S().alerts.size() == 1 && b.S().alerts[0].message == L"5:00 is up");
}
void ATimerRunsAgain() {
    Bench b;
    b.Send(Tools::TimerStarted{minutes(1), L""});
    b.Send(Tools::TimerExtended{minutes(1)});
    b.Wait(130);
    CHECK(b.now.clock - b.S().alerts.front().endedAt == seconds(10));   // also when it was noticed late
    const Outcome out = b.Send(Tools::AlertAnswered{Tools::Answer::Again, 10, b.Up()});
    CHECK(Asked<Tools::Hush>(out) && out.changed && !Saved(out) && b.S().alerts.empty());
    CHECK(b.Left() == minutes(2) && b.S().timer.duration == minutes(1));   // as long as it ran, whatever reminders snooze for
    CHECK(!b.Send(Tools::AlertAnswered{Tools::Answer::Again, 10, 1}).changed);   // nothing left to answer
}
// Its alert was clicked: it is quiet, and stays until it is ticked off or gets another time.
void AnOpenedReminderWaitsInItsList() {
    Bench b;
    b.Send(Tools::ReminderSaved{0, b.now.unix + 60, L"a"});
    b.Wait(60);
    const int64_t id = b.S().reminders.front().id;
    CHECK(Asked<Tools::Hush>(b.Send(Tools::AlertAnswered{Tools::Answer::Open, 5, b.Up()})));
    CHECK(!b.Wait(600).changed && b.S().alerts.empty() && b.S().reminders.size() == 1);
    b.Send(Tools::ReminderSaved{id, b.now.unix + 60, L"a"});
    CHECK(Rang(b.Wait(60), false));
    b.Send(Tools::AlertAnswered{Tools::Answer::Open, 5, b.Up()});
    b.Send(Tools::ReminderTicked{id});
    b.Wait(10);
    CHECK(b.S().reminders.empty());
}
// The answer is for one alert, also once another has taken the front, and for nothing once that one is gone.
void AnAnswerIsForOneAlert() {
    Bench b;
    b.Send(Tools::ReminderSaved{0, b.now.unix + 60, L"a"});
    b.Wait(60);
    const int64_t reminder = b.S().alerts.front().id;
    b.Send(Tools::TimerStarted{minutes(1), L""});
    b.Wait(60);
    CHECK(b.S().alerts.size() == 2 && b.S().alerts.front().timer);
    const double shown = b.S().alertShownAt;
    const Outcome behind = b.Send(Tools::AlertAnswered{Tools::Answer::Again, 10, reminder});
    CHECK(behind.changed && Saved(behind) && !Asked<Tools::Hush>(behind) && b.S().alerts.size() == 1 && b.S().alertShownAt == shown);
    CHECK(b.S().reminders.front().dueUnix == b.now.unix + 600 && !b.S().reminders.front().firing);
    CHECK(!b.Send(Tools::AlertAnswered{Tools::Answer::Done, 10, reminder}).changed && b.S().alerts.size() == 1);
    const Outcome stopped = b.Send(Tools::AlertAnswered{Tools::Answer::Done, 10, b.Up()});
    CHECK(Asked<Tools::Hush>(stopped) && b.S().alerts.empty());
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
    CHECK(!b.Send(Tools::StopwatchLapped{}).changed && b.S().stopwatch.laps.size() == 1);
    b.Send(Tools::StopwatchCleared{});
    CHECK(!b.S().stopwatch.Active() && b.S().stopwatch.laps.empty());
}
// Picked from a menu that was open while it changed: "Pause" never starts anything, nor "Resume" what isn't paused.
void PauseAndResumeDoOnlyThat() {
    Bench b;
    b.Send(Tools::TimerStarted{minutes(1), L""});
    b.Wait(60);   // it ends with the menu open
    CHECK(!b.Send(Tools::TimerPaused{}).changed && !b.Send(Tools::TimerResumed{}).changed && b.S().timer.phase == Tools::TimerState::Phase::Idle);
    b.Send(Tools::TimerStarted{minutes(1), L""});
    CHECK(!b.Send(Tools::TimerResumed{}).changed && b.Send(Tools::TimerPaused{}).changed && !b.Send(Tools::TimerPaused{}).changed);
    CHECK(b.Send(Tools::TimerResumed{}).changed && b.S().timer.phase == Tools::TimerState::Phase::Running);
    CHECK(!b.Send(Tools::StopwatchPaused{}).changed && b.Send(Tools::StopwatchResumed{}).changed && !b.Send(Tools::StopwatchResumed{}).changed);
    CHECK(b.Send(Tools::StopwatchPaused{}).changed && !b.S().stopwatch.running);
}
void RemindersQueueUp() {
    Bench b;
    CHECK(Saved(b.Send(Tools::ReminderSaved{0, b.now.unix + 60, L"a"})));
    b.Send(Tools::ReminderSaved{0, b.now.unix + 60, L""});
    CHECK(b.S().reminders[0].id != b.S().reminders[1].id);
    CHECK(!b.Wait(60, false).changed && b.S().alerts.empty());   // the control center is off
    CHECK(Rang(b.Wait(0), false) && b.S().alerts.size() == 2 && b.S().alerts[1].message == L"Reminder");
    const int64_t first = b.S().alerts[0].reminderId, second = b.S().alerts[1].reminderId;
    b.Send(Tools::ReminderDeleted{first});
    b.Send(Tools::ReminderTicked{first});
    b.Send(Tools::ReminderSaved{first, b.now.unix + 999, L"new"});    // on the island: only the words change
    CHECK(b.S().reminders.size() == 2 && b.S().reminders[0].tickedAt == 0.0 && b.S().reminders[0].dueUnix <= b.now.unix);
    CHECK(Saved(b.Send(Tools::AlertAnswered{Tools::Answer::Again, 5, b.Up()})));
    CHECK(b.S().reminders[0].dueUnix == b.now.unix + 300 && !b.S().reminders[0].firing);
    CHECK(b.S().answerableAt > b.now.seconds);   // a double click was meant for the first one
    b.Send(Tools::AlertAnswered{Tools::Answer::Done, 5, b.Up()});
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
    CHECK(b.S().answerableAt > b.now.seconds);   // a click now was on its way to the reminder
    const double shown = b.S().alertShownAt;
    b.Wait(5);
    CHECK(b.S().alerts.size() == 3 && b.S().alerts[2].message == L"b" && b.S().alertShownAt == shown);   // what is up stays as it is
    b.Send(Tools::AlertAnswered{Tools::Answer::Done, 5, b.Up()});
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

// The way earlier versions saved them, with line breaks.
void OldRemindersStillLoad() {
    const std::wstring saved = L"3\t1767225600\tCall the bank\n7\t1767312000\ttab\\tline\\nslash\\\\\nbroken\n0\t5\tno id\n9\t1767400000\t\n";
    const std::vector<Tools::Reminder> list = Tools::RemindersFrom(saved);
    CHECK(list.size() == 3);
    if (list.size() != 3) return;
    CHECK(list[0].id == 3 && list[0].dueUnix == 1767225600 && list[0].message == L"Call the bank");
    CHECK(list[1].message == L"tab\tline\nslash\\" && list[2].message.empty());
    CHECK(Tools::TextOf(list) == L"3\t1767225600\tCall the bank\x1e" L"7\t1767312000\ttab\\tline\\nslash\\\\\x1e" L"9\t1767400000\t\x1e");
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
}
// Without a date, it waits for nothing. Only for a day, its alert comes in the morning, and a snooze gives it a time.
void ADateAndATimeCanBeLeftOut() {
    Bench b;
    b.Send(Tools::ReminderSaved{0, 0, L"some day"});
    const Outcome out = b.Send(Tools::ReminderSaved{0, b.now.unix + 60, L"that day", true});
    CHECK(Saved(out));
    if (!Saved(out)) return;
    const std::vector<Tools::Reminder> back = Tools::RemindersFrom(Tools::TextOf(Asked<Tools::SaveReminders>(out)->list));
    CHECK(back.size() == 2 && !back[0].Dated() && !back[0].allDay && back[1].allDay && !back[1].seen && back[1].dueUnix == b.now.unix + 60);
    b.Wait(60);
    CHECK(b.S().alerts.size() == 1 && b.S().reminders[1].firing && !b.S().reminders[0].firing);
    b.Send(Tools::AlertAnswered{Tools::Answer::Again, 5, b.Up()});
    CHECK(!b.S().reminders[1].allDay && b.S().reminders[1].dueUnix == b.now.unix + 300);
    // For today, with that hour over: it is there without an alert.
    b.Send(Tools::ReminderSaved{1, b.now.unix - 60, L"today", true});
    b.Wait(1);
    CHECK(b.S().alerts.empty() && b.S().reminders[0].seen);
    // A new time rings again, and only a new name changes nothing else.
    b.Send(Tools::ReminderSaved{1, b.now.unix - 60, L"today still", true});
    CHECK(b.S().reminders[0].seen && b.S().reminders[0].message == L"today still");
    b.Send(Tools::ReminderSaved{1, b.now.unix + 30, L"today"});
    CHECK(!b.S().reminders[0].seen && !b.S().reminders[0].allDay);
}
// After a restart too. One that was still ringing rings again.
void AnOpenedReminderStaysQuietAfterARestart() {
    Bench b;
    b.Send(Tools::ReminderSaved{0, b.now.unix + 60, L"opened"});
    b.Send(Tools::ReminderSaved{0, b.now.unix + 60, L""});
    b.Wait(60);
    const Outcome out = b.Send(Tools::AlertAnswered{Tools::Answer::Open, 5, b.Up()});
    CHECK(Saved(out));
    if (!Saved(out)) return;
    const std::wstring saved = Tools::TextOf(Asked<Tools::SaveReminders>(out)->list);
    Bench again;
    again.now = b.now;
    again.Send(Tools::RemindersLoaded{Tools::RemindersFrom(saved)});
    again.Wait(1);
    CHECK(again.S().reminders.size() == 2 && again.S().reminders[0].seen && again.S().reminders[0].message == L"opened");
    CHECK(again.S().reminders[0].dueUnix == b.S().reminders[0].dueUnix && !again.S().reminders[1].seen);
    CHECK(again.S().alerts.size() == 1 && again.S().alerts[0].reminderId == again.S().reminders[1].id);
}
// Portable Windhawk keeps them in an INI file, and trims what is at the end.
void RemindersSurviveAnIniFile() {
    wchar_t folder[MAX_PATH] = {}, file[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, folder);
    CHECK(GetTempFileNameW(folder, L"rem", 0, file) != 0);
    if (FILE* start = _wfopen(file, L"wb")) std::fwrite("\xFF\xFE", 1, 2, start), std::fclose(start);   // as Windhawk begins it, or only the PC's own letters are kept
    const auto kept = [&](const std::vector<Tools::Reminder>& list) {
        std::vector<wchar_t> read(65536);
        WritePrivateProfileStringW(L"Mod", L"Reminders", Tools::TextOf(list).c_str(), file);
        const DWORD n = GetPrivateProfileStringW(L"Mod", L"Reminders", L"", read.data(), static_cast<DWORD>(read.size()), file);
        return Tools::RemindersFrom(std::wstring(read.data(), n));
    };
    const std::vector<Tools::Reminder> few = kept({{.id = 1, .dueUnix = 1767225600, .message = L"a\nb \x8336\xD83C\xDF75"}, {.id = 2, .dueUnix = 1767225600}});
    CHECK(few.size() == 2 && few[0].message == L"a\nb \x8336\xD83C\xDF75" && few[1].id == 2 && few[1].message.empty());
    const std::wstring longest(Tools::kMaxMessage, L'\\');
    const std::vector<Tools::Reminder> all = kept(std::vector<Tools::Reminder>(Tools::kMaxReminders, {.id = INT64_MAX, .dueUnix = Tools::kYear3000, .message = longest, .allDay = true, .seen = true}));
    CHECK(all.size() == Tools::kMaxReminders && all.back().message == longest && all.back().seen);
    DeleteFileW(file);
}
void ThereIsRoomForSoMany() {
    Bench b;
    for (size_t i = 0; i < Tools::kMaxReminders; ++i) b.Send(Tools::ReminderSaved{0, b.now.unix + 9000, L"a"});
    CHECK(b.S().reminders.size() == Tools::kMaxReminders);
    const Outcome out = b.Send(Tools::ReminderSaved{0, b.now.unix + 9000, L"one more"});
    CHECK(!out.changed && !Saved(out) && b.S().reminders.size() == Tools::kMaxReminders);
    CHECK(Saved(b.Send(Tools::ReminderSaved{1, b.now.unix + 9000, L"changed"})) && b.S().reminders[0].message == L"changed");
    b.Send(Tools::ReminderTicked{1});   // it can still come back
    CHECK(!b.Send(Tools::ReminderSaved{0, b.now.unix + 9000, L"one more"}).changed);
    b.Wait(static_cast<int>(Tools::kTickSec) + 1);
    CHECK(b.Send(Tools::ReminderSaved{0, b.now.unix + 9000, L"one more"}).changed);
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

// Off, and on again after `sec` seconds, in which the PC's own clock has begun anew. Ends with what it did as it came back.
std::pair<Bench, Outcome> AfterARestart(const Bench& b, int64_t sec) {
    const std::wstring saved = Tools::TextOf(b.S().Kept(), {b.now.clock, b.now.unix * 1000});
    Bench again;
    again.now = {Tools::ToolClock::time_point(seconds(20)), b.now.unix + sec, 3.0};
    Outcome out = again.Send(Tools::ClocksLoaded{Tools::ClocksFrom(saved, {again.now.clock, again.now.unix * 1000})});
    return {std::move(again), std::move(out)};
}
const Tools::SaveClocks* KeptClocks(const Outcome& out) { return Asked<Tools::SaveClocks>(out); }
void ATimerGoesOnAfterARestart() {
    Bench b;
    CHECK(KeptClocks(b.Send(Tools::TimerStarted{minutes(10), L"tea\tpot"})) && KeptClocks(b.Send(Tools::TimerExtended{minutes(1)})));
    CHECK(!KeptClocks(b.Wait(60)));   // nothing to write while it runs
    auto [on, out] = AfterARestart(b, 300);
    CHECK(on.Left() == minutes(5) && on.S().timer.total == minutes(11) && on.S().timer.duration == minutes(10) && on.S().timer.message == L"tea\tpot");
    CHECK(Rang(on.Wait(300), true));
    b.Send(Tools::TimerPaused{});
    auto [paused, still] = AfterARestart(b, 86400);
    CHECK(paused.S().timer.phase == Tools::TimerState::Phase::Paused && paused.Left() == minutes(10) && paused.now.clock - paused.S().timer.pausedAt == seconds(86400));
    const Outcome gone = b.Send(Tools::TimerCanceled{});
    CHECK(KeptClocks(gone) && Tools::TextOf(KeptClocks(gone)->clocks, {}).empty());
    CHECK(!KeptClocks(b.Send(Tools::TimerSet{minutes(3), L"eggs"})));   // it doesn't run
}
// It says so without a sound, and only once.
void ATimerThatRanOutMeanwhileIsQuiet() {
    Bench b;
    b.Send(Tools::TimerStarted{minutes(10), L"tea"});
    for (const auto& [away, missed] : {std::pair{600 + 20, false}, {600 + 7200, true}}) {
        auto [on, out] = AfterARestart(b, away);
        CHECK(!Asked<Tools::Ring>(out) && on.S().alerts.size() == 1 && on.S().timer.phase == Tools::TimerState::Phase::Idle);
        if (on.S().alerts.empty()) continue;
        const Tools::ToolAlertItem& alert = on.S().alerts.front();
        CHECK(alert.title == L"tea" && alert.length == minutes(10) && on.now.clock - alert.endedAt == seconds(away - 600));
        CHECK(alert.missedUnix == (missed ? b.now.unix + 600 : 0));
        CHECK(KeptClocks(out) && KeptClocks(out)->clocks == Tools::Clocks{});
        CHECK(!Asked<Tools::Ring>(on.Wait(5)));
        on.Send(Tools::AlertAnswered{Tools::Answer::Again, 5, on.Up()});
        CHECK(on.Left() == minutes(10));
    }
}
void AStopwatchGoesOnAfterARestart() {
    Bench b;
    b.Send(Tools::StopwatchToggled{});
    b.Wait(30);
    CHECK(KeptClocks(b.Send(Tools::StopwatchLapped{})));
    b.Wait(10);
    auto [on, out] = AfterARestart(b, 60);
    CHECK(on.S().stopwatch.Elapsed(on.now.clock) == seconds(100) && on.S().stopwatch.laps == std::vector<Tools::ToolMs>{seconds(30)});
    b.Send(Tools::StopwatchToggled{});
    auto [paused, still] = AfterARestart(b, 60);
    CHECK(!paused.S().stopwatch.running && paused.S().stopwatch.Elapsed(paused.now.clock) == seconds(40));
}
void OnlySoundClocksAreLoaded() {
    const Tools::BothClocks now{Tools::ToolClock::time_point(seconds(20)), 1'000'000'000};
    for (const wchar_t* text : {L"", L"timer", L"timer\t1\t5\t0\t0\t0", L"timer\t1\tx\t0\t-5\t99999999999999", L"stopwatch\t0\t0\t0", L"\x1e\x1e\t"}) {
        CHECK(Tools::ClocksFrom(text, now) == Tools::Clocks{});
    }
    // Not a number, where there should be one.
    const std::wstring timer = L"timer\t1\t1000005000\t0\t60000\t60000", stopwatch = L"stopwatch\t1\t999990000\t0\t5000";
    const Tools::Clocks sound = Tools::ClocksFrom(timer + L"\x1e" + stopwatch + L"\x1e", now);
    CHECK(sound.timer && sound.timer->Remaining(now.clock) == seconds(5) && sound.stopwatch && sound.stopwatch->Elapsed(now.clock) == seconds(10));
    for (const std::wstring& record : {timer, stopwatch}) {
        for (size_t at = record.find(L'\t'); at != record.npos; at = record.find(L'\t', at + 1)) {
            const size_t end = std::min(record.find(L'\t', at + 1), record.size());
            for (const wchar_t* bad : {L"", L"x", L"12x", L"-5", L" 5", L"99999999999999999999"}) {
                CHECK(Tools::ClocksFrom(record.substr(0, at + 1) + bad + record.substr(end), now) == Tools::Clocks{});
            }
        }
    }
    CHECK(Tools::ClocksFrom(L"timer\t1\tx\t0\t60000\t60000\x1e" + stopwatch, now).stopwatch == sound.stopwatch);   // the other one is fine
    // The PC's clock was set back.
    const Tools::Clocks ahead = Tools::ClocksFrom(L"timer\t1\t5000000000\t0\t60000\t60000\x1estopwatch\t1\t5000000000\t0\x1e", now);
    CHECK(ahead.timer && ahead.timer->Remaining(now.clock) == minutes(1) && ahead.timer->message.empty());
    CHECK(ahead.stopwatch && ahead.stopwatch->Elapsed(now.clock) == seconds(0));
    // It isn't before its last lap then.
    const Tools::Clocks lapped = Tools::ClocksFrom(L"stopwatch\t1\t5000000000\t2000\t10000\t30000\x1e", now);
    CHECK(lapped.stopwatch && lapped.stopwatch->Elapsed(now.clock) == seconds(30) && lapped.stopwatch->laps.size() == 2);
}

int main() {
    ATimerGoesOnAfterARestart();
    ATimerThatRanOutMeanwhileIsQuiet();
    AStopwatchGoesOnAfterARestart();
    OnlySoundClocksAreLoaded();
    RemindersAreSaved();
    ADateAndATimeCanBeLeftOut();
    AnOpenedReminderStaysQuietAfterARestart();
    RemindersSurviveAnIniFile();
    ThereIsRoomForSoMany();
    TickedOnesLeaveTogether();
    ClearedOnesCanComeBack();
    OldRemindersStillLoad();
    ATimerRunsPausesAndRings();
    ALengthIsSetBeforeItStarts();
    AnOpenedReminderWaitsInItsList();
    ATimerWithoutAMessageSaysHowLong();
    ATimerRunsAgain();
    AnAnswerIsForOneAlert();
    TheStopwatchKeepsItsTime();
    PauseAndResumeDoOnlyThat();
    RemindersQueueUp();
    ATimerGoesBeforeReminders();
    ATimerAndAReminderTogetherRingOnce();
    ATickCanBeTakenBack();
    std::printf(g_failures ? "%d check(s) failed\n" : "all tool state tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
