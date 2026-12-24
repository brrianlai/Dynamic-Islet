// What each action does to the timer, the stopwatch and the reminders. The time comes in with it, and a sound or saving
// goes out as an effect. tests/tools_state_test.cpp runs all of it.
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
        t.message.clear();
        return {.changed = true};
    }
    t.endsAt = now.clock + e.length;
    t.left = e.length;
    t.total = e.length;   // the ring starts out full again
    return {.changed = true};
}

Outcome Apply(State& s, TimerCancelled&&, const ToolTime&) {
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

// The first time after `after` in a series that began at `start`, at the same time of day. The 31st is the last day of a
// shorter month.
int64_t NextTime(int64_t start, Repeat repeat, int64_t after) {
    if (repeat == Repeat::Never) return start;
    const SYSTEMTIME first = LocalFromUnix(start);
    const auto at = [&](SYSTEMTIME day) {
        day.wHour = first.wHour;
        day.wMinute = first.wMinute;
        day.wSecond = first.wSecond;
        day.wMilliseconds = 0;
        return UnixFromLocal(day);
    };
    if (repeat == Repeat::Monthly) {
        const SYSTEMTIME from = LocalFromUnix(std::max(start, after));
        for (int month = from.wYear * 12 + from.wMonth - 1;; ++month) {
            SYSTEMTIME day = first;
            day.wYear = static_cast<WORD>(month / 12);
            day.wMonth = static_cast<WORD>(month % 12 + 1);
            day.wDay = static_cast<WORD>(std::min<int>(first.wDay, GetDaysInMonth(day.wYear, day.wMonth)));
            if (const int64_t t = at(day); t > after) return t;
        }
    }
    const int step = repeat == Repeat::Weekly ? 7 : 1;
    // Near `after` in one go, then day by day.
    int days = static_cast<int>(std::max<int64_t>(0, (after - start) / 86400 / step - 1)) * step;
    for (;; days += step) {
        const SYSTEMTIME day = AddDays(first, days);
        if (repeat == Repeat::Weekdays && IsWeekend(day.wDayOfWeek)) continue;
        if (const int64_t t = at(day); t > after) return t;
    }
}
int64_t TimeAfterThis(const Reminder& r, int64_t now) { return NextTime(r.startUnix, r.repeat, std::max(now, r.dueUnix)); }

// Done with it: a repeating one waits for its next time. False: it goes.
bool StaysWhenDone(Reminder& r, int64_t now) {
    if (r.removed || r.repeat == Repeat::Never) return false;
    r.dueUnix = TimeAfterThis(r, now);
    r.firing = false;
    r.tickedAt = 0.0;
    return true;
}
// The ones ticked off are saved as done right away, though they can still be unticked.
SaveReminders ToSave(const State& s, const ToolTime& now) {
    std::vector<Reminder> list = s.reminders;
    std::erase_if(list, [&](Reminder& r) { return r.tickedAt > 0.0 && !StaysWhenDone(r, now.unix); });
    return {std::move(list)};
}

Outcome Apply(State& s, ReminderSaved&& e, const ToolTime& now) {
    auto it = std::find_if(s.reminders.begin(), s.reminders.end(), [&](const Reminder& r) { return r.id == e.id; });
    if (it == s.reminders.end()) it = s.reminders.insert(it, {.id = s.nextId++});
    it->message = std::move(e.message);
    // The form counts in minutes. With the same time and repeat, the series carries on as it was.
    const bool moved = !it->firing && it->dueUnix / 60 != e.dueUnix / 60;   // on the island right now: it stays there
    if (moved || it->repeat != e.repeat) {
        it->repeat = e.repeat;
        if (moved) it->dueUnix = e.dueUnix;
        it->startUnix = it->dueUnix;
        if (!it->firing) it->dueUnix = NextTime(it->startUnix, it->repeat, it->startUnix - 1);
    }
    return {.changed = true, .effects = {ToSave(s, now)}};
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
    return {.changed = true, .effects = {ToSave(s, now)}};
}

// All that are coming up.
Outcome Apply(State& s, RemindersCleared&&, const ToolTime& now) {
    if (!Remove(s, now, [](const Reminder&) { return true; })) return {};
    return {.changed = true, .effects = {ToSave(s, now)}};
}
Outcome Apply(State& s, RemindersBroughtBack&&, const ToolTime& now) {
    int last = 0;
    for (const Reminder& r : s.reminders) if (r.removed) last = std::max(last, r.clearing);
    if (!last) return {};
    for (Reminder& r : s.reminders) {
        if (r.removed && r.clearing == last) r.removed = false, r.tickedAt = 0.0;
    }
    return {.changed = true, .effects = {ToSave(s, now)}};
}

// TimePassed takes it from there. One that is on the island now is answered there.
Outcome Apply(State& s, ReminderTicked&& e, const ToolTime& now) {
    for (Reminder& r : s.reminders) {
        if (r.id != e.id || r.firing) continue;
        r.tickedAt = r.tickedAt > 0.0 ? 0.0 : now.seconds;
        r.removed = false;
    }
    return {.changed = true, .effects = {ToSave(s, now)}};
}

// A timer that is up goes in front of the reminders, because it rings until it is stopped; the rest wait their turn.
void QueueAlert(State& s, ToolAlertItem alert, const ToolTime& now) {
    const auto firstReminder = std::find_if(s.alerts.begin(), s.alerts.end(), [](const ToolAlertItem& a) { return !a.timer; });
    const auto at = alert.timer ? firstReminder : s.alerts.end();
    if (at != s.alerts.begin()) {
        s.alerts.insert(at, std::move(alert));
        return;
    }
    if (!s.alerts.empty()) s.answerableAt = now.seconds + kNotThisOneSec;
    s.alerts.push_front(std::move(alert));
    s.alertShownAt = now.seconds;
}

// The next alert in line then shows.
Outcome Apply(State& s, AlertAnswered&& e, const ToolTime& now) {
    if (s.alerts.empty() || now.seconds < s.answerableAt) return {};
    const ToolAlertItem a = std::move(s.alerts.front());
    s.alerts.pop_front();
    s.alertShownAt = now.seconds;
    if (!s.alerts.empty()) s.answerableAt = now.seconds + kNotThisOneSec;
    const ToolMs again = std::chrono::minutes(e.snoozeMin);
    if (a.timer && e.snooze) {   // runs it again for the snooze length
        s.timer.phase = TimerState::Phase::Running;
        s.timer.total = again;
        s.timer.endsAt = now.clock + again;
    }
    const auto it = std::find_if(s.reminders.begin(), s.reminders.end(), [&](const Reminder& r) { return !a.timer && r.id == a.reminderId; });
    if (it != s.reminders.end()) {
        if (e.snooze) {
            it->dueUnix = now.unix + e.snoozeMin * 60;
            it->firing = false;
        } else if (!StaysWhenDone(*it, now.unix)) {
            s.reminders.erase(it);
        }
    }
    Outcome out{.changed = true, .effects = {Hush{}}};
    if (!a.timer) out.effects.push_back(ToSave(s, now));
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
        if (done) std::erase_if(s.reminders, [&](Reminder& r) { return r.tickedAt > 0.0 && !StaysWhenDone(r, now.unix); });
        bool due = false;
        for (Reminder& r : s.reminders) {
            if (r.firing || r.tickedAt > 0.0 || r.dueUnix > now.unix) continue;
            r.firing = true;
            QueueAlert(s, {.reminderId = r.id, .title = L"Reminder", .message = r.message.empty() ? L"Reminder" : r.message}, now);
            due = true;
        }
        if (done) out.effects.push_back(ToSave(s, now));
        const bool rings = std::any_of(out.effects.begin(), out.effects.end(), [](const Effect& effect) { return std::holds_alternative<Ring>(effect); });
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
// One line per reminder: id, due time and message, with tabs in between. A repeating one also has how often, and the time
// it counts from.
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
std::vector<Reminder> RemindersFrom(const std::wstring& text) {
    std::vector<Reminder> list;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find(L'\n', start);
        if (end == std::wstring::npos) end = text.size();
        const std::wstring line = text.substr(start, end - start);
        start = end + 1;
        const size_t a = line.find(L'\t'), b = a == std::wstring::npos ? a : line.find(L'\t', a + 1);
        if (b == std::wstring::npos) continue;
        Reminder r;
        r.id = _wtoi64(line.substr(0, a).c_str());
        r.dueUnix = _wtoi64(line.substr(a + 1, b - a - 1).c_str());
        const size_t c = line.find(L'\t', b + 1), d = c == std::wstring::npos ? c : line.find(L'\t', c + 1);
        r.message = Unescape(line.substr(b + 1, c == std::wstring::npos ? c : c - b - 1));
        if (d != std::wstring::npos) {
            const int repeat = _wtoi(line.substr(c + 1, d - c - 1).c_str());
            if (repeat > 0 && repeat <= static_cast<int>(Repeat::Monthly)) r.repeat = static_cast<Repeat>(repeat);
            r.startUnix = _wtoi64(line.substr(d + 1).c_str());
            if (r.startUnix <= 0 || r.startUnix > r.dueUnix) r.startUnix = r.dueUnix;
        }
        if (r.id <= 0 || r.dueUnix <= 0 || r.dueUnix > kYear3000) continue;
        list.push_back(std::move(r));
    }
    return list;
}
std::wstring TextOf(const std::vector<Reminder>& reminders) {
    std::wstring text;
    for (const Reminder& r : reminders) {
        text += std::to_wstring(r.id) + L"\t" + std::to_wstring(r.dueUnix) + L"\t" + Escape(r.message);
        if (r.repeat != Repeat::Never) text += std::format(L"\t{}\t{}", static_cast<int>(r.repeat), r.startUnix);
        text += L"\n";
    }
    return text;
}

}  // namespace Tools

namespace Reducer {

Outcome Apply(AppState& app, Tools::Happened&& e, double) {
    Tools::State& tools = app.tools.Edit();
    return std::visit([&](auto& what) { return Tools::Apply(tools, std::move(what), e.at); }, e.what);
}

}  // namespace Reducer
