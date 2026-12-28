// What each action does to the timer, the stopwatch, and the reminders. A sound or saving goes out as an effect
// (tests/tools_state_test.cpp).
namespace Tools {

Outcome Apply(State& s, TimerStarted&& e, const ToolTime& now) {
    TimerState& t = s.timer;
    t.duration = t.total = e.duration;
    t.message = std::move(e.message);
    t.phase = TimerState::Phase::Running;
    t.endsAt = now.clock + e.duration;
    return {.changed = true};
}

Outcome Apply(State& s, TimerToggled&&, const ToolTime& now) {
    TimerState& t = s.timer;
    switch (t.phase) {
        case TimerState::Phase::Idle: return Apply(s, TimerStarted{t.duration, t.message}, now);
        case TimerState::Phase::Running:
            t.left = t.Remaining(now.clock);
            t.pausedAt = now.clock;
            t.phase = TimerState::Phase::Paused;
            break;
        case TimerState::Phase::Paused:
            t.endsAt = now.clock + t.left;
            t.phase = TimerState::Phase::Running;
            break;
    }
    return {.changed = true};
}

// For a timer that is going, or paused.
Outcome Apply(State& s, TimerExtended&& e, const ToolTime&) {
    TimerState& t = s.timer;
    if (t.phase == TimerState::Phase::Idle || t.total + e.more >= std::chrono::hours(100)) return {};
    t.total += e.more;
    t.endsAt += e.more;
    t.left += e.more;
    return {.changed = true};
}

Outcome Apply(State& s, TimerScrubbed&& e, const ToolTime& now) {
    TimerState& t = s.timer;
    if (t.phase == TimerState::Phase::Idle) {
        t.duration = t.total = e.length;
        if (e.message) t.message = std::move(*e.message);
        return {.changed = true};
    }
    t.endsAt = now.clock + e.length;
    t.left = e.length;
    t.total = e.length;   // the ring starts out full again
    return {.changed = true};
}

Outcome Apply(State& s, TimerCanceled&&, const ToolTime&) {
    s.timer.phase = TimerState::Phase::Idle;
    return {.changed = true};
}

Outcome Apply(State& s, StopwatchToggled&&, const ToolTime& now) {
    StopwatchState& w = s.stopwatch;
    if (w.running) {
        w.banked = w.Elapsed(now.clock);
        w.stoppedAt = now.clock;
    } else {
        w.startedAt = now.clock;
    }
    w.running = !w.running;
    return {.changed = true};
}

Outcome Apply(State& s, StopwatchLapped&&, const ToolTime& now) {
    StopwatchState& w = s.stopwatch;
    if (w.running) w.laps.push_back(w.Elapsed(now.clock));
    else w = {};
    return {.changed = true};
}

// The ones ticked off are saved as done right away, though they can still be unticked.
SaveReminders ToSave(const State& s) {
    std::vector<Reminder> list = s.reminders;
    std::erase_if(list, [](const Reminder& r) { return r.tickedAt > 0.0; });
    return {std::move(list)};
}

Outcome Apply(State& s, ReminderSaved&& e, const ToolTime&) {
    auto it = std::ranges::find(s.reminders, e.id, &Reminder::id);
    if (it == s.reminders.end()) {
        if (s.Full()) return {};
        it = s.reminders.insert(it, {.id = s.nextId++});
    }
    it->message = std::move(e.message);
    if (!it->firing) it->dueUnix = e.dueUnix;   // on the island right now: it stays there
    return {.changed = true, .effects = {ToSave(s)}};
}

// They are saved as gone at once, and stay in the list for a moment like the ones ticked off. One that is on the island now
// is answered there.
bool Remove(State& s, const ToolTime& now, const auto& which) {
    bool any = false;
    for (Reminder& r : s.reminders) {
        if (r.firing || r.removed || !which(r)) continue;
        if (!any) ++s.clearings;
        r.removed = any = true;
        r.clearing = s.clearings;
        r.tickedAt = now.seconds;
    }
    return any;
}
Outcome Apply(State& s, ReminderDeleted&& e, const ToolTime& now) {
    if (!Remove(s, now, [&](const Reminder& r) { return r.id == e.id; })) return {};
    return {.changed = true, .effects = {ToSave(s)}};
}

// All that are coming up.
Outcome Apply(State& s, RemindersCleared&&, const ToolTime& now) {
    if (!Remove(s, now, [](const Reminder&) { return true; })) return {};
    return {.changed = true, .effects = {ToSave(s)}};
}
Outcome Apply(State& s, RemindersBroughtBack&&, const ToolTime&) {
    int last = 0;
    for (const Reminder& r : s.reminders) if (r.removed) last = std::max(last, r.clearing);
    if (!last) return {};
    for (Reminder& r : s.reminders) {
        if (r.removed && r.clearing == last) r.removed = false, r.tickedAt = 0.0;
    }
    return {.changed = true, .effects = {ToSave(s)}};
}

// TimePassed takes it from there. One that is on the island now is answered there.
Outcome Apply(State& s, ReminderTicked&& e, const ToolTime& now) {
    for (Reminder& r : s.reminders) {
        if (r.id != e.id || r.firing) continue;
        r.tickedAt = r.tickedAt > 0.0 ? 0.0 : now.seconds;
        r.removed = false;
    }
    return {.changed = true, .effects = {ToSave(s)}};
}

// A timer that is up goes in front of the reminders, because it rings until it is stopped.
void QueueAlert(State& s, ToolAlertItem alert, const ToolTime& now) {
    alert.id = ++s.lastAlert;
    const auto firstReminder = std::ranges::find_if(s.alerts, [](const ToolAlertItem& a) { return !a.timer; });
    const auto at = alert.timer ? firstReminder : s.alerts.end();
    if (at != s.alerts.begin()) {
        s.alerts.insert(at, std::move(alert));
        return;
    }
    if (!s.alerts.empty()) s.answerableAt = now.seconds + kNotThisOneSec;
    s.alerts.push_front(std::move(alert));
    s.alertShownAt = now.seconds;
}

Outcome Apply(State& s, AlertAnswered&& e, const ToolTime& now) {
    // What a menu opened on may have been moved back in line by now, or be gone.
    const auto answered = e.alert ? std::ranges::find(s.alerts, e.alert, &ToolAlertItem::id) : s.alerts.begin();
    if (answered == s.alerts.end() || (!e.alert && now.seconds < s.answerableAt)) return {};
    const bool front = answered == s.alerts.begin();
    const ToolAlertItem a = std::move(*answered);
    s.alerts.erase(answered);
    if (front) {
        s.alertShownAt = now.seconds;
        if (!s.alerts.empty()) s.answerableAt = now.seconds + kNotThisOneSec;
    }
    const ToolMs again = std::chrono::minutes(e.snoozeMin);
    if (a.timer && e.snooze) {   // runs it again for the snooze length
        s.timer.phase = TimerState::Phase::Running;
        s.timer.total = again;
        s.timer.endsAt = now.clock + again;
    }
    const auto it = std::ranges::find_if(s.reminders, [&](const Reminder& r) { return !a.timer && r.id == a.reminderId; });
    if (it != s.reminders.end()) {
        if (e.snooze) {
            it->dueUnix = now.unix + e.snoozeMin * 60;
            it->firing = false;
        } else {
            s.reminders.erase(it);
        }
    }
    Outcome out{.changed = true};
    if (front) out.effects.push_back(Hush{});   // one behind it leaves the sound to what is up
    if (!a.timer) out.effects.push_back(ToSave(s));
    return out;
}

// @testing
Outcome Apply(State& s, AlertTried&& e, const ToolTime& now) {
    QueueAlert(s, {.timer = e.timer, .title = e.timer ? L"Timer" : L"Reminder", .message = e.timer ? L"5:00 is up" : L"Call the bank"}, now);
    return {.changed = true, .effects = {Ring{.timer = e.timer}}};
}

// @end testing
// Rings a finished timer and the reminders that are due, and removes the ones ticked off.
Outcome Apply(State& s, TimePassed&& e, const ToolTime& now) {
    Outcome out;
    TimerState& t = s.timer;
    if (t.phase == TimerState::Phase::Running && now.clock >= t.endsAt) {
        t.phase = TimerState::Phase::Idle;
        QueueAlert(s, {.timer = true, .title = L"Timer", .message = t.message.empty() ? FormatDuration(t.total) + L" is up" : t.message}, now);
        out.effects.push_back(Ring{.timer = true});
    }
    if (e.reminders) {
        const double ticked = s.LastTick();
        const bool done = ticked > 0.0 && now.seconds - ticked >= kTickSec;
        if (done) std::erase_if(s.reminders, [](const Reminder& r) { return r.tickedAt > 0.0; });
        bool due = false;
        for (Reminder& r : s.reminders) {
            if (r.firing || r.tickedAt > 0.0 || r.dueUnix > now.unix) continue;
            r.firing = true;
            QueueAlert(s, {.reminderId = r.id, .title = L"Reminder", .message = r.message.empty() ? L"Reminder" : r.message}, now);
            due = true;
        }
        if (done) out.effects.push_back(ToSave(s));
        const bool rings = std::ranges::any_of(out.effects, [](const Effect& effect) { return std::holds_alternative<Ring>(effect); });
        if (due && !rings) out.effects.push_back(Ring{.timer = false});   // two at once would cut each other off
    }
    out.changed = !out.effects.empty();
    return out;
}

Outcome Apply(State& s, RemindersLoaded&& e, const ToolTime&) {
    s.reminders = std::move(e.list);
    for (const Reminder& r : s.reminders) s.nextId = std::max(s.nextId, r.id + 1);
    return {.changed = true};
}

// Reminder storage
//
// A record per reminder: id, due time and message, with tabs in between. Portable Windhawk keeps them in an INI file, which
// can't hold line breaks, may trim the tabs and separators at the end, and reads no value longer than kMaxStored.
constexpr wchar_t kRecordEnd = L'\x1e';
constexpr size_t kMaxStored = 32766;
constexpr size_t kMaxRecord = 20 + 1 + 20 + 1 + 2 * kMaxMessage + 1;   // two numbers, and a message that is all backslashes
static_assert(kMaxReminders * kMaxRecord <= kMaxStored);
std::wstring Escape(const std::wstring& s) {
    std::wstring out;
    for (wchar_t c : s) {
        if (c == L'\\') out += L"\\\\";
        else if (c == L'\t') out += L"\\t";
        else if (c == L'\n') out += L"\\n";
        else if (c != L'\r') out += c;
    }
    return out;
}
std::wstring Unescape(const std::wstring& s) {
    std::wstring out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == L'\\' && i + 1 < s.size()) {
            const wchar_t n = s[++i];
            out += n == L't' ? L'\t' : n == L'n' ? L'\n' : n;
        } else {
            out += s[i];
        }
    }
    return out;
}
constexpr int64_t kYear3000 = 32503680000;
// Earlier versions ended each record with a line break.
std::vector<Reminder> RemindersFrom(const std::wstring& text) {
    std::vector<Reminder> list;
    const std::wstring ends{kRecordEnd, L'\n'};
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find_first_of(ends, start);
        if (end == std::wstring::npos) end = text.size();
        const std::wstring record = text.substr(start, end - start);
        start = end + 1;
        const size_t a = record.find(L'\t');
        if (a == std::wstring::npos) continue;
        const size_t b = std::min(record.find(L'\t', a + 1), record.size());   // trimmed off when the last one has no message
        Reminder r;
        r.id = _wtoi64(record.substr(0, a).c_str());
        r.dueUnix = _wtoi64(record.substr(a + 1, b - a - 1).c_str());
        if (b < record.size()) r.message = Unescape(record.substr(b + 1));
        if (r.id <= 0 || r.dueUnix <= 0 || r.dueUnix > kYear3000) continue;
        list.push_back(std::move(r));
    }
    return list;
}
std::wstring TextOf(const std::vector<Reminder>& reminders) {
    std::wstring text;
    for (const Reminder& r : reminders) {
        text += std::to_wstring(r.id) + L"\t" + std::to_wstring(r.dueUnix) + L"\t" + Escape(r.message);
        text += kRecordEnd;
    }
    return text;
}

}

namespace Reducer {

Outcome Apply(AppState& app, Tools::Happened&& e, double) {
    Tools::State& tools = app.tools.Edit();
    return std::visit([&](auto& what) { return Tools::Apply(tools, std::move(what), e.at); }, e.what);
}

}
