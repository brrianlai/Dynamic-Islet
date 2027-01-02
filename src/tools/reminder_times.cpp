// When reminders are due, in words and in order.
namespace Tools {

SYSTEMTIME Today() { return LocalFromUnix(UnixNowSeconds()); }
std::wstring DescribeDay(const SYSTEMTIME& day) {
	const SYSTEMTIME today = Today();
	if (SameDay(day, today)) return L"Today";
	if (SameDay(day, AddDays(today, 1))) return L"Tomorrow";
	return FormatIslandDate(day, L"", day.wYear == today.wYear ? L"ddd, MMM d" : L"MMM d, yyyy");
}
std::wstring DescribeTime(const SYSTEMTIME& time, const Settings& settings) { return FormatIslandTime(time, settings.clockFollowSystem, settings.use24HourClock, false); }
// "In 12 min", once that is within the hour. Before that, nothing.
std::wstring DescribeWait(int64_t unix) {
	const int64_t wait = unix - UnixNowSeconds();
	if (wait <= 0) return L"Now";
	if (wait >= 3600) return {};
	return wait > 59 * 60 ? std::wstring(L"In 1 hour") : std::format(L"In {} min", (wait + 59) / 60);
}
// Nothing either for one without a time, or once its alert was opened: it is no longer "Now", and its list shows when it
// was due.
std::wstring DescribeWait(const Reminder& r) { return r.seen || r.allDay || !r.Dated() ? std::wstring() : DescribeWait(r.dueUnix); }
// "Today, 5:44 PM", "Tomorrow, 1:11 PM". Without a time, only the day, and without a date, nothing.
std::wstring DescribeDue(const Reminder& r, const Settings& settings) {
	if (!r.Dated()) return {};
	const SYSTEMTIME due = LocalFromUnix(r.dueUnix);
	return r.allDay ? DescribeDay(due) : DescribeDay(due) + L", " + DescribeTime(due, settings);
}
// Where there is less room: how long until then once it is soon, and another day than tomorrow goes without the time,
// and today without the day.
std::wstring DescribeDueShort(const Reminder& r, const Settings& settings) {
	if (std::wstring wait = DescribeWait(r); !wait.empty() || r.allDay || !r.Dated()) return wait.empty() ? DescribeDue(r, settings) : wait;
	const SYSTEMTIME due = LocalFromUnix(r.dueUnix);
	if (SameDay(due, Today())) return DescribeTime(due, settings);
	return EarlierDay(AddDays(Today(), 1), due) ? DescribeDay(due) : DescribeDue(r, settings);
}

// Soonest first, and those without a date after them, as they were written.
std::vector<Reminder> RemindersInOrder(const State& tools) {
	std::vector<Reminder> list = tools.reminders;
	std::ranges::stable_sort(list, {}, [](const Reminder& r) { return r.Dated() ? r.dueUnix : std::numeric_limits<int64_t>::max(); });
	return list;
}
// Those with a date. One whose alert was opened waits in the full list, and would be in front of the next ones here. Without
// a time, it is still for the whole day.
std::vector<Reminder> UpcomingReminders(const State& tools) {
	std::vector<Reminder> list = RemindersInOrder(tools);
	std::erase_if(list, [today = Today()](const Reminder& r) {
		return !r.Dated() || (r.seen && !(r.allDay && !EarlierDay(LocalFromUnix(r.dueUnix), today)));
	});
	return list;
}

// A day at so many minutes after midnight.
int64_t UnixAt(SYSTEMTIME day, int minute) {
	day.wHour = static_cast<WORD>(minute / 60);
	day.wMinute = static_cast<WORD>(minute % 60);
	day.wSecond = day.wMilliseconds = 0;
	return UnixFromLocal(day);
}
int MinuteOf(const SYSTEMTIME& time) { return time.wHour * 60 + time.wMinute; }
// The next day on which that time is still to come.
SYSTEMTIME NextDayAt(int minute) { return UnixAt(Today(), minute) > UnixNowSeconds() ? Today() : AddDays(Today(), 1); }
// A quarter hour, 15 to 30 minutes from now.
SYSTEMTIME SoonTime() { return LocalFromUnix((UnixNowSeconds() / 900 + 2) * 900); }

}
