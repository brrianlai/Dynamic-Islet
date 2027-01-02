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

Outcome Apply(State& s, TimerPaused&&, const ToolTime& now) {
	TimerState& t = s.timer;
	if (t.phase != TimerState::Phase::Running) return {};
	t.left = t.Remaining(now.clock);
	t.pausedAt = now.clock;
	t.phase = TimerState::Phase::Paused;
	return {.changed = true};
}

Outcome Apply(State& s, TimerResumed&&, const ToolTime& now) {
	TimerState& t = s.timer;
	if (t.phase != TimerState::Phase::Paused) return {};
	t.endsAt = now.clock + t.left;
	t.phase = TimerState::Phase::Running;
	return {.changed = true};
}

Outcome Apply(State& s, TimerToggled&&, const ToolTime& now) {
	switch (s.timer.phase) {
		case TimerState::Phase::Idle: return s.timer.duration.count() > 0 ? Apply(s, TimerStarted{s.timer.duration, s.timer.message}, now) : Outcome{};
		case TimerState::Phase::Running: return Apply(s, TimerPaused{}, now);
		case TimerState::Phase::Paused: return Apply(s, TimerResumed{}, now);
	}
	return {};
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

Outcome Apply(State& s, TimerSet&& e, const ToolTime&) {
	TimerState& t = s.timer;
	if (t.phase != TimerState::Phase::Idle) return {};
	t.duration = t.total = e.length;
	t.message = std::move(e.message);
	return {.changed = true};
}

Outcome Apply(State& s, TimerCanceled&&, const ToolTime&) {
	s.timer.phase = TimerState::Phase::Idle;
	return {.changed = true};
}

Outcome Apply(State& s, StopwatchPaused&&, const ToolTime& now) {
	StopwatchState& w = s.stopwatch;
	if (!w.running) return {};
	w.banked = w.Elapsed(now.clock);
	w.stoppedAt = now.clock;
	w.running = false;
	return {.changed = true};
}

Outcome Apply(State& s, StopwatchResumed&&, const ToolTime& now) {
	StopwatchState& w = s.stopwatch;
	if (w.running) return {};
	w.startedAt = now.clock;
	w.running = true;
	return {.changed = true};
}

Outcome Apply(State& s, StopwatchToggled&&, const ToolTime& now) {
	return s.stopwatch.running ? Apply(s, StopwatchPaused{}, now) : Apply(s, StopwatchResumed{}, now);
}

Outcome Apply(State& s, StopwatchLapped&&, const ToolTime& now) {
	StopwatchState& w = s.stopwatch;
	if (!w.CanLap()) return {};
	w.laps.push_back(w.Elapsed(now.clock));
	return {.changed = true};
}

Outcome Apply(State& s, StopwatchCleared&&, const ToolTime&) {
	s.stopwatch = {};
	return {.changed = true};
}

// The ones ticked off are saved as done right away, though they can still be unticked.
SaveReminders ToSave(const State& s) {
	std::vector<Reminder> list = s.reminders;
	std::erase_if(list, [](const Reminder& r) { return r.tickedAt > 0.0; });
	return {std::move(list)};
}

Outcome Apply(State& s, ReminderSaved&& e, const ToolTime& now) {
	auto it = std::ranges::find(s.reminders, e.id, &Reminder::id);
	if (it == s.reminders.end()) {
		if (s.Full()) return {};
		it = s.reminders.insert(it, {.id = s.nextId++});
	}
	it->message = std::move(e.message);
	// On the island right now, it stays there. One that is only renamed stays as it was.
	if (!it->firing && (it->dueUnix != e.dueUnix || it->allDay != e.allDay)) {
		it->dueUnix = e.dueUnix;
		it->allDay = e.allDay;
		it->seen = e.allDay && e.dueUnix <= now.unix;   // for today, and the hour of its alert is over
	}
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
	// It may have been moved back in line by now, or be gone.
	const auto answered = std::ranges::find(s.alerts, e.alert, &ToolAlertItem::id);
	if (answered == s.alerts.end()) return {};
	const bool front = answered == s.alerts.begin();
	const ToolAlertItem a = std::move(*answered);
	s.alerts.erase(answered);
	if (front) {
		s.alertShownAt = now.seconds;
		if (!s.alerts.empty()) s.answerableAt = now.seconds + kNotThisOneSec;
	}
	if (a.timer && e.answer == Answer::Again) {
		s.timer.phase = TimerState::Phase::Running;
		s.timer.total = a.length;
		s.timer.endsAt = now.clock + a.length;
	}
	const auto it = std::ranges::find_if(s.reminders, [&](const Reminder& r) { return !a.timer && r.id == a.reminderId; });
	if (it != s.reminders.end()) {
		switch (e.answer) {
			case Answer::Done: s.reminders.erase(it); break;
			case Answer::Again: it->dueUnix = now.unix + e.snoozeMin * 60, it->firing = it->allDay = false; break;
			case Answer::Open: it->firing = false, it->seen = true; break;
		}
	}
	Outcome out{.changed = true};
	if (front) out.effects.push_back(Hush{});   // one behind it leaves the sound to what is up
	if (!a.timer) out.effects.push_back(ToSave(s));
	return out;
}

// @testing
Outcome Apply(State& s, AlertTried&& e, const ToolTime& now) {
	QueueAlert(s, {.timer = e.timer, .title = e.timer ? L"Timer" : L"Reminder", .message = e.timer ? L"5:00 is up" : L"Call the bank",
				   .length = std::chrono::minutes(5), .endedAt = now.clock}, now);
	return {.changed = true, .effects = {Ring{.timer = e.timer}}};
}

// @end testing
void TimeIsUp(State& s, const ToolTime& now) {
	TimerState& t = s.timer;
	t.phase = TimerState::Phase::Idle;
	QueueAlert(s, {.timer = true, .title = t.message.empty() ? L"Timer" : t.message, .message = FormatDuration(t.total) + L" is up", .length = t.total, .endedAt = t.endsAt}, now);
}
// Rings a finished timer and the reminders that are due, and removes the ones ticked off.
Outcome Apply(State& s, TimePassed&& e, const ToolTime& now) {
	Outcome out;
	TimerState& t = s.timer;
	if (t.phase == TimerState::Phase::Running && now.clock >= t.endsAt) {
		TimeIsUp(s, now);
		out.effects.push_back(Ring{.timer = true});
	}
	if (e.reminders) {
		const double ticked = s.LastTick();
		const bool done = ticked > 0.0 && now.seconds - ticked >= kTickSec;
		if (done) std::erase_if(s.reminders, [](const Reminder& r) { return r.tickedAt > 0.0; });
		bool due = false;
		for (Reminder& r : s.reminders) {
			if (!r.Waits() || r.dueUnix > now.unix) continue;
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

// After a restart. A timer that ran out meanwhile shows its alert without a sound.
Outcome Apply(State& s, ClocksLoaded&& e, const ToolTime& now) {
	if (e.clocks.stopwatch) s.stopwatch = std::move(*e.clocks.stopwatch);
	if (e.clocks.timer) s.timer = std::move(*e.clocks.timer);
	if (const TimerState& t = s.timer; t.phase == TimerState::Phase::Running && t.endsAt <= now.clock) {
		const auto late = std::chrono::duration_cast<std::chrono::seconds>(now.clock - t.endsAt);
		TimeIsUp(s, now);
		if (late >= std::chrono::minutes(1)) s.alerts.front().missedUnix = now.unix - late.count();
	}
	return {.changed = true};
}

// Reminder storage
//
// A record per reminder: id, due time and message, with tabs in between. The time of one whose alert was opened, or that
// is only for a day, has marks behind it, which earlier versions read past. Those drop one without a date, whose time is 0.
// Portable Windhawk keeps them in an INI file, which can't hold line breaks, may trim the tabs and separators at the end,
// and reads no value longer than kMaxStored.
constexpr wchar_t kRecordEnd = L'\x1e', kSeenMark = L's', kAllDayMark = L'd';
constexpr size_t kMaxStored = 32766;
constexpr size_t kMaxRecord = 20 + 1 + 20 + 2 + 1 + 2 * kMaxMessage + 1;   // two numbers, the marks, and a message that is all backslashes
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
		const std::wstring due = record.substr(a + 1, b - a - 1);
		r.dueUnix = _wtoi64(due.c_str());
		r.seen = due.contains(kSeenMark);
		r.allDay = due.contains(kAllDayMark);
		if (b < record.size()) r.message = Unescape(record.substr(b + 1));
		if (r.id <= 0 || r.dueUnix < 0 || r.dueUnix > kYear3000) continue;
		list.push_back(std::move(r));
	}
	return list;
}
std::wstring TextOf(const std::vector<Reminder>& reminders) {
	std::wstring text;
	for (const Reminder& r : reminders) {
		text += std::to_wstring(r.id) + L"\t" + std::to_wstring(r.dueUnix);
		if (r.seen) text += kSeenMark;
		if (r.allDay) text += kAllDayMark;
		text += L"\t" + Escape(r.message);
		text += kRecordEnd;
	}
	return text;
}

// Storage of the timer and the stopwatch
//
// A record for each, with tabs in between. Their own clock begins anew with Windows, so their times are kept in Unix
// milliseconds.
struct BothClocks {
	ToolClock::time_point clock;
	int64_t unixMs = 0;
	static BothClocks Now() { return {ToolClock::now(), UnixNowTicks() / kTicksPerMs}; }
	int64_t UnixOf(ToolClock::time_point at) const { return unixMs + std::chrono::duration_cast<ToolMs>(at - clock).count(); }
	ToolClock::time_point ClockOf(int64_t unix) const { return clock + ToolMs(unix - unixMs); }
};
constexpr const wchar_t *kTimerRecord = L"timer", *kStopwatchRecord = L"stopwatch";
static_assert(kMaxLaps * 11 + 2 * kMaxMessage + 200 <= kMaxStored);   // a lap is up to ten digits and a tab
std::wstring TextOf(const Clocks& clocks, const BothClocks& now) {
	std::wstring text;
	if (const auto& t = clocks.timer) {
		const bool runs = t->phase == TimerState::Phase::Running;
		text += std::format(L"{}\t{}\t{}\t{}\t{}\t{}\t{}", kTimerRecord, runs ? 1 : 0, runs ? now.UnixOf(t->endsAt) : t->left.count(), runs ? 0 : now.UnixOf(t->pausedAt),
							t->total.count(), t->duration.count(), Escape(t->message)) + kRecordEnd;
	}
	if (const auto& w = clocks.stopwatch) {
		text += std::format(L"{}\t{}\t{}\t{}", kStopwatchRecord, w->running ? 1 : 0, now.UnixOf(w->running ? w->startedAt : w->stoppedAt), w->banked.count());
		for (const ToolMs lap : w->laps) text += L"\t" + std::to_wstring(lap.count());
		text += kRecordEnd;
	}
	return text;
}
// Of digits only, and no more than a time in milliseconds has.
std::optional<int64_t> StoredNumber(const std::wstring& text) {
	constexpr size_t kMostDigits = 15;
	if (text.empty() || text.size() > kMostDigits || text.find_first_not_of(L"0123456789") != text.npos) return {};
	return _wtoi64(text.c_str());
}
// A record with anything else for a number is left out. The PC's clock may have been set back since: nothing began later than now, and no timer has more left than all of it.
Clocks ClocksFrom(const std::wstring& text, const BothClocks& now) {
	Clocks clocks;
	for (const auto record : std::views::split(text, kRecordEnd)) {
		std::vector<std::wstring> fields;
		for (const auto field : std::views::split(record, L'\t')) fields.emplace_back(std::wstring_view(field));
		const bool isTimer = fields.size() >= 6 && fields[0] == kTimerRecord, isStopwatch = fields.size() >= 4 && fields[0] == kStopwatchRecord;
		if (!isTimer && !isStopwatch) continue;
		std::vector<int64_t> number(1);   // by field, of which the first is the name
		for (size_t i = 1; i < (isTimer ? 6 : fields.size()); ++i) {
			if (const auto read = StoredNumber(fields[i])) number.push_back(*read);
			else break;
		}
		if (number.size() < (isTimer ? 6 : fields.size())) continue;
		const auto past = [&](size_t i) { return now.ClockOf(std::min(number[i], now.unixMs)); };
		const bool runs = number[1] == 1;
		if (isTimer) {
			TimerState t{.phase = runs ? TimerState::Phase::Running : TimerState::Phase::Paused, .duration = ToolMs(number[5]), .total = ToolMs(number[4])};
			const ToolMs longest = std::chrono::hours(100);
			if (t.total <= ToolMs(0) || t.total > longest || t.duration <= ToolMs(0) || t.duration > longest) continue;
			if (runs) t.endsAt = now.ClockOf(std::min(number[2], now.unixMs + t.total.count()));
			else t.left = std::min(ToolMs(number[2]), t.total), t.pausedAt = past(3);
			if (fields.size() > 6) t.message = Unescape(fields[6]);
			clocks.timer = std::move(t);
		} else {
			StopwatchState w{.running = runs, .banked = ToolMs(number[3])};
			(runs ? w.startedAt : w.stoppedAt) = past(2);
			for (size_t i = 4; i < std::min(number.size(), 4 + kMaxLaps); ++i) w.laps.push_back(ToolMs(number[i]));
			if (!w.laps.empty()) w.banked += std::max(w.laps.back() - w.Elapsed(now.clock), ToolMs(0));   // nor is it before its last lap
			if (w.Active()) clocks.stopwatch = std::move(w);
		}
	}
	return clocks;
}

}

namespace Reducer {

Outcome Apply(AppState& app, Tools::Happened&& e, double) {
	Tools::State& tools = app.tools.Edit();
	const Tools::Clocks before = tools.Kept();
	Outcome out = std::visit([&](auto& what) { return Tools::Apply(tools, std::move(what), e.at); }, e.what);
	// Also as they are loaded: one that ran out meanwhile is over.
	if (Tools::Clocks now = tools.Kept(); now != before || std::holds_alternative<Tools::ClocksLoaded>(e.what)) out.effects.push_back(Tools::SaveClocks{std::move(now)});
	return out;
}

}
