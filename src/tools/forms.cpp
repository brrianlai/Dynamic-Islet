// The length and the name of a new timer, and the reminder editor. Window thread only. It all starts from a key, a click,
// or the wheel, and the window procedure asks for a new frame after each of those.
namespace Tools {

SYSTEMTIME Today() { return LocalFromUnix(UnixNowSeconds()); }
std::wstring DescribeDay(const SYSTEMTIME& day) {
	const SYSTEMTIME today = Today();
	if (SameDay(day, today)) return L"Today";
	if (SameDay(day, AddDays(today, 1))) return L"Tomorrow";
	return FormatIslandDate(day, L"", day.wYear == today.wYear ? L"ddd, MMM d" : L"MMM d, yyyy");
}
// "In 12 min", once that is within the hour. Before that, nothing.
std::wstring DescribeWait(int64_t unix) {
	const int64_t wait = unix - UnixNowSeconds();
	if (wait <= 0) return L"Now";
	if (wait >= 3600) return {};
	return wait > 59 * 60 ? std::wstring(L"In 1 hour") : std::format(L"In {} min", (wait + 59) / 60);
}
// "Today, 5:44 PM", "Tomorrow, 1:11 PM".
std::wstring DescribeDue(int64_t unix, const Settings& settings) {
	const SYSTEMTIME due = LocalFromUnix(unix);
	return DescribeDay(due) + L", " + FormatIslandTime(due, settings.clockFollowSystem, settings.use24HourClock, false);
}
// Where there is less room: how long until then once it is soon, and another day than tomorrow goes without the time,
// and today without the day.
std::wstring DescribeDueShort(int64_t unix, const Settings& settings) {
	if (std::wstring wait = DescribeWait(unix); !wait.empty()) return wait;
	if (SameDay(LocalFromUnix(unix), Today())) return FormatIslandTime(LocalFromUnix(unix), settings.clockFollowSystem, settings.use24HourClock, false);
	return EarlierDay(AddDays(Today(), 1), LocalFromUnix(unix)) ? DescribeDay(LocalFromUnix(unix)) : DescribeDue(unix, settings);
}

// A number of one or two digits. While it is typed into, the next key either fills a place or shows that the number is
// complete.
struct NumberField {
	std::wstring text;     // empty: taken out. The one before still shows, dimmed, and comes back if nothing is typed
	std::wstring before;
	int most = 99;
	bool fresh = true;     // the next digit starts a new number

	void Set(std::wstring value) {
		text = std::move(value);
		before = text;
		fresh = true;
	}
	int Value() const {
		const std::wstring& shown = text.empty() ? before : text;
		return shown.empty() ? 0 : _wtoi(shown.c_str());
	}
	bool Waiting() const { return !fresh && text.size() == 1; }   // for a second digit, or for the end
	// Complete: that was all of it. NotMine: it already was, and this digit is for the next number.
	enum class Took { More, Complete, NotMine };
	Took Type(wchar_t digit) {
		if (!Waiting()) {
			text = digit;
			fresh = false;
			return (digit - L'0') * 10 > most ? Took::Complete : Took::More;
		}
		if (_wtoi((text + digit).c_str()) > most) return Took::NotMine;
		text += digit;
		return Took::Complete;
	}
	void TakeOut() {
		text.clear();
		fresh = true;
	}
};

// Forms
//
// Hours and minutes serve both: how long the timer runs, or the time of day of the reminder.
struct ToolForm {
	NumberField hours, minutes, seconds;
	TextField message{.maxLength = kMaxMessage};
	bool forTimer = false;       // it has the timer's length and name (FollowTimer)
	int focus = 0;               // the field being typed in, or the button Tab has reached, as a ToolHit id; 0 = none
	bool tabbed = false;         // Tab brought the keys there, and no click
	double caretAt = 0.0;        // the caret blinks from there
	float clickFraction = -1.0f; // a click in a line of text, 0..1 across it, for the drawing code to place the caret
	int64_t reminderId = 0;      // 0 = a new one
	SYSTEMTIME day{};
	bool carried = false;        // the keys came here by themselves, when the number before was complete
	bool unsent = false;         // a new reminder that is neither saved nor given up
	int offered = -1;            // the time of day it came with, in minutes, or -1
	bool dayPicked = false;      // by hand. Until then, it is the next one on which the time is still to come
	bool use12 = false, pm = false;
	std::optional<bool> half;    // the half that was picked, loaded, or follows from a 24-hour time: true is PM
	bool timeTyped = false;      // without one, it is still to be found for what was typed
	double refusedAt = -10.0;    // Enter was pressed with nothing to start or save: the fields shake
	SYSTEMTIME picking{};        // the day the date picker is on; its month is the one shown
	bool pickingByKeys = false;  // the keys are on the days, so the light shows which one Enter picks
	int pickerFocus = ToolHit::kDayFirst;   // kDayFirst: the days, which the arrows go through

	bool ForReminder() const { return g_ui.page == ToolPage::kReminderForm || g_ui.page == ToolPage::kDatePicker; }
	int KeysOn() const { return g_ui.page == ToolPage::kDatePicker ? pickerFocus : focus; }
	NumberField* Number(int id) { return id == ToolHit::kFieldHours ? &hours : id == ToolHit::kFieldMinutes ? &minutes : id == ToolHit::kFieldSeconds ? &seconds : nullptr; }
	TextField* Text(int id) { return id == ToolHit::kFieldMessage ? &message : nullptr; }
	double typedAt = -10.0;      // the last change to the time
	static constexpr double kTypingSec = 0.7;
	bool Typing() const { return ForReminder() && NowSeconds() - typedAt < kTypingSec; }
	// Halfway through a number, or through the time: 12:45 may be over until the P comes.
	bool Waiting() const { return hours.Waiting() || minutes.Waiting() || seconds.Waiting() || Typing(); }
	int HourOfDay() const {
		const int h = std::min(hours.Value(), 23);
		return use12 && h <= 12 ? h % 12 + (pm ? 12 : 0) : h;
	}
	ToolMs Length() const {
		return ToolMs((hours.Value() * 3600LL + minutes.Value() * 60LL + seconds.Value()) * 1000LL);
	}
	int64_t Due() const {
		SYSTEMTIME t = day;
		t.wHour = static_cast<WORD>(HourOfDay());
		t.wMinute = static_cast<WORD>(std::min(minutes.Value(), 59));
		t.wSecond = t.wMilliseconds = 0;
		return UnixFromLocal(t);
	}
	void SetTimeOfDay(int h, int m) {
		pm = h >= 12;
		hours.most = use12 ? 12 : 23;
		hours.Set(use12 ? std::to_wstring(h % 12 == 0 ? 12 : h % 12) : std::format(L"{:02}", h));
		minutes.Set(std::format(L"{:02}", m));
	}
	void SetSoon() {   // a quarter hour, 15 to 30 minutes from now
		SetDue((UnixNowSeconds() / 900 + 2) * 900);
		offered = MinuteOfDay();
	}
	// A time that was typed or pasted. What it says itself goes first (`said`: AM or PM), then a 24-hour time, then `half`.
	// With none of these, Settle finds the half that comes sooner.
	void TakeTime(int hour, int minute, std::optional<bool> said = {}) {
		if (said && hour <= 12) half = said;
		else if (!use12 || hour == 0 || hour > 12) half = hour >= 12;
		SetTimeOfDay(hour % 12 + (half.value_or(pm) ? 12 : 0), minute);
		timeTyped = true;
	}
	int MinuteOfDay() const { return HourOfDay() * 60 + std::min(minutes.Value(), 59); }
	bool AsOffered() const { return !dayPicked && MinuteOfDay() == offered; }
	bool Begun() const { return !message.text.empty() || !AsOffered(); }
	void SetDue(int64_t unix) {
		day = LocalFromUnix(unix);
		dayPicked = false;
		half.reset();
		timeTyped = false;
		SetTimeOfDay(day.wHour, day.wMinute);
	}
	// The next day on which that time is still to come.
	static SYSTEMTIME DayFor(int hour, int minute, int64_t now) {
		SYSTEMTIME at = LocalFromUnix(now);
		at.wHour = static_cast<WORD>(hour);
		at.wMinute = static_cast<WORD>(minute);
		at.wSecond = at.wMilliseconds = 0;
		return UnixFromLocal(at) > now ? at : AddDays(at, 1);
	}
	// Until a day is picked by hand, it goes along with the time. Halfway through a number that isn't known yet.
	void Settle() {
		if (!ForReminder() || dayPicked || Waiting()) return;
		if (std::exchange(timeTyped, false) && use12 && !half) pm = SoonerHalf();
		day = DayFor(HourOfDay(), std::min(minutes.Value(), 59), UnixNowSeconds());
	}
	// Whether the typed time comes round first after noon.
	bool SoonerHalf() const {
		const int hour = HourOfDay() % 12, minute = std::min(minutes.Value(), 59);
		const int64_t now = UnixNowSeconds();
		return UnixFromLocal(DayFor(hour + 12, minute, now)) < UnixFromLocal(DayFor(hour, minute, now));
	}
	// The clock was changed to 12 or 24 hours: the same time, the other way.
	void UseClock(bool twelve) {
		if (twelve == use12) return;
		Tidy();
		const int h = HourOfDay(), m = std::min(minutes.Value(), 59);
		use12 = twelve;
		SetTimeOfDay(h, m);
		if (!use12 && focus == ToolHit::kAmPm) focus = ToolHit::kFieldMinutes;
	}
	// Start or Save can be pressed: there is a length, or a time that is still to come.
	bool Ready() const { return ForReminder() ? Due() > UnixNowSeconds() : Length().count() > 0; }
	bool Passed() const { return ForReminder() && !Waiting() && !Ready(); }
	bool CanFinish() const { return Waiting() || Ready(); }   // as the check mark shows it: half a number is no mistake

	// After typing: 07 -> 7 (in a time of day 7 -> 07), and what was taken out is back.
	void Tidy() {
		if (ForReminder() && timeTyped) TakeTime(std::min(hours.Value(), 23), std::min(minutes.Value(), 59));
		else if (ForReminder()) SetTimeOfDay(HourOfDay(), std::min(minutes.Value(), 59));
		else for (NumberField* f : {&hours, &minutes, &seconds}) f->Set(std::to_wstring(std::min(f->Value(), f->most)));
		Settle();
	}
	// A timer's hours end at the most there can be. All the others go round.
	int Within(const NumberField& f, int to) const {
		const int count = f.most + 1;
		return &f == &hours && !ForReminder() ? std::clamp(to, 0, f.most) : (to % count + count) % count;
	}
	// Up, Down, and the wheel.
	void Nudge(int by, int id) {
		NumberField* f = Number(id);
		if (!f) return;
		carried = false;
		typedAt = NowSeconds();
		if (f == &hours && ForReminder()) {
			SetTimeOfDay((HourOfDay() + by + 24) % 24, std::min(minutes.Value(), 59));
			half = pm;   // it goes round the whole day
		} else {
			const int to = Within(*f, std::min(f->Value(), f->most) + by);
			f->Set(ForReminder() ? std::format(L"{:02}", to) : std::to_wstring(to));
		}
		Settle();
	}
	void Nudge(int by) { Nudge(by, focus); }
};
ToolForm g_form;
std::optional<ToolForm> g_draft;   // a new reminder that something else came in front of

// On the timer's page while none is going: it has the numbers to set.
bool OnNewTimer() { return g_ui.page == ToolPage::kTimer && Latest().timer.phase == TimerState::Phase::Idle; }
// On a page that is typed in, or the date picker one of them opened.
bool OnToolForm() { return ToolPage::Depth(g_ui.page) >= 2 || OnNewTimer(); }
// And its tab is the one that shows.
bool FormInSight(const Settings& settings) { return OnToolForm() && CurrentTab(settings) == Tab::Control; }

void FocusField(int id) {
	if (g_form.focus != id) g_form.Tidy();
	g_form.focus = id;
	g_form.tabbed = g_form.carried = false;
	g_form.caretAt = NowSeconds();
	if (NumberField* number = g_form.Number(id)) {
		number->fresh = true;        // typing replaces it
		g_form.clickFraction = -1.0f;   // that is for the caret in the name
	}
	if (TextField* text = g_form.Text(id); text && g_form.clickFraction < 0.0f) text->MoveTo(text->text.size(), false);
	IslandKeys::Take();
}
// Tab and Shift+Tab: the fields and the buttons as they are read, from the cross at the top left on.
int NextInOrder(const std::vector<int>& order, int now, int by) {
	const int count = static_cast<int>(order.size());
	const int at = static_cast<int>(std::ranges::find(order, now) - order.begin()) % count;
	return order[(at + by + count) % count];
}
void FocusNextField(int by) {
	using namespace ToolHit;
	std::vector<int> order = {kBack, kFieldMessage};
	if (g_form.reminderId != 0) order.push_back(kDelete);
	if (g_form.Ready()) order.push_back(g_form.ForReminder() ? kSubmit : kTimerStart);
	order.insert(order.end(), {kFieldHours, kFieldMinutes});
	if (g_form.ForReminder()) {
		if (g_form.use12) order.push_back(kAmPm);
		for (int k = 0; k < kSoonCount; ++k) order.push_back(kSoonFirst + k);
		for (int k = 0; k < kDayCount; ++k) order.push_back(kDayRow + k);
		order.push_back(kDayLabel);
	} else {
		order.push_back(kFieldSeconds);
	}
	FocusField(NextInOrder(order, g_form.focus, by));
	g_form.tabbed = true;
	g_store.pointer.hovered = Spot{};   // what the pointer rests on doesn't light up as the keys leave it
}

void ResetForm() {
	if (g_form.unsent && g_form.Begun()) g_draft = std::move(g_form);
	if (ToolPage::Depth(g_ui.pageBehind) >= 2) g_ui.pageBehind = ToolPage::kReminders;   // what was typed there is gone from the form
	g_form = ToolForm{};
	g_form.minutes.most = g_form.seconds.most = 59;
}

// A new timer
//
// Its page shows the timer's own length and name. What is typed or turned goes to the timer at once (KeepTimer), and what
// else changes it, such as the menu, shows there (FollowTimer).
bool HasTimersOwn() {
	const TimerState& t = Latest().timer;
	return g_form.forTimer && g_form.Length() == t.duration && g_form.message.text == t.message;
}
void KeepTimer() {
	if (OnNewTimer() && g_form.forTimer && !HasTimersOwn()) SetTimer(g_form.Length(), g_form.message.text);
}
void FollowTimer() {
	if (HasTimersOwn()) return;
	const int focus = g_form.forTimer ? g_form.focus : 0;
	ResetForm();
	const TimerState& t = Latest().timer;
	const int64_t s = t.duration.count() / 1000;
	g_form.forTimer = true;
	g_form.focus = focus;
	g_form.hours.Set(std::to_wstring(std::min<int64_t>(s / 3600, 99)));
	g_form.minutes.Set(std::to_wstring(s / 60 % 60));
	g_form.seconds.Set(std::to_wstring(s % 60));
	g_form.message.Set(t.message);
}
// `typing`: a length is to be typed right away.
void OpenTimer(bool typing = false) {
	g_ui.page = ToolPage::kTimer;
	if (!OnNewTimer()) return;
	FollowTimer();
	if (typing || IslandKeys::active) FocusField(ToolHit::kFieldMinutes);
}
// By the wheel, or with a click below or above it.
void NudgeNumber(int id, int by) {
	g_form.Nudge(by, id);
	KeepTimer();
}
// In hand: `tall` is how high its tile is, in client pixels.
constexpr float kLengthTileH = 104.0f;
void HoldNumber(int id, float y, float tall, double now) {
	const NumberField& number = *g_form.Number(id);
	g_ui.wheel = {.id = id, .from = number.Value(), .most = id == ToolHit::kFieldHours ? std::optional(number.most) : std::nullopt,
				  .grabY = y, .stepPx = std::max(1.0f, tall * LengthWheel::kStep / kLengthTileH), .before = {now}, .last = {now}, .movedAt = now};
}
void TurnNumber(int to) {
	if (!OnNewTimer()) return;
	NumberField& number = *g_form.Number(g_ui.wheel.id);
	number.Set(std::to_wstring(g_form.Within(number, to)));
	KeepTimer();
}
void PullNumber(float y, double now) {
	g_ui.wheel.Move(y, now);
	if (g_ui.wheel.dragged) TurnNumber(g_ui.wheel.Now());
}
// False if it was only clicked.
bool LetNumberGo(double now) {
	if (g_ui.wheel.dragged) TurnNumber(g_ui.wheel.Rest(now));
	return std::exchange(g_ui.wheel, {}).dragged;
}
void OpenReminderForm(int64_t id, const Settings& settings) {
	ResetForm();
	g_ui.pageBehind = -1;
	g_ui.page = ToolPage::kReminderForm;
	if (id == 0 && g_draft) {   // on from where it was left
		g_form = *std::exchange(g_draft, std::nullopt);
		g_form.UseClock(Uses12Hours(settings));
		if (g_form.AsOffered()) g_form.SetSoon();
		return FocusField(ToolHit::kFieldMessage);
	}
	g_form.unsent = id == 0;
	g_form.use12 = Uses12Hours(settings);
	g_form.SetSoon();
	LoadReminders();
	for (const Reminder& r : Latest().reminders) {
		if (r.id != id) continue;
		g_form.reminderId = id;
		g_form.message.Set(r.message);
		g_form.SetDue(r.dueUnix);
		g_form.half = g_form.pm;
		g_form.dayPicked = !SameDay(g_form.day, Today());   // its day was picked, once
	}
	FocusField(ToolHit::kFieldMessage);
}
// Goes to what `open` shows on this tab. From another one, Back returns there. Already here, it goes on returning to the
// one that led here.
template <class Open>
void LeadTo(const Open& open) {
	const int from = g_store.tabs.current, backTo = g_store.tabs.backTo;
	open();
	if (from == static_cast<int>(Tab::Control)) {
		g_store.tabs.backTo = backTo;
		return;
	}
	g_store.tabs.backTo = from;
	g_ui.entryPage = g_ui.page;
}
// Leaving `page`: back to the tab that led to it, if one did.
bool ReturnFrom(int page) {
	const int to = g_store.tabs.backTo;
	if (to < 0 || page != g_ui.entryPage) return false;
	GoToTab(static_cast<Tab>(to));
	g_ui.left = true;
	return true;
}
// Once a frame with no tab on its way: a page that was returned from makes way for the grid.
void SettleLeftPage() {
	if (std::exchange(g_ui.left, false) && g_store.tabs.current != static_cast<int>(Tab::Control)) g_ui.page = ToolPage::kGrid;
}
void CloseForm() {
	const bool returned = ReturnFrom(g_ui.page);
	if (!returned) g_ui.page = g_form.ForReminder() ? ToolPage::kReminders : ToolPage::kGrid;
	g_form.focus = 0;
	g_form.unsent = false;
	if (!g_store.keys.browsing) IslandKeys::Release();   // else the keys go on through the page
}
// Esc, and the arrow at the top.
void GoBack() {
	if (g_ui.page == ToolPage::kDatePicker) g_ui.page = ToolPage::kReminderForm;
	else if (OnToolForm()) CloseForm();
	else if (!ReturnFrom(g_ui.page)) g_ui.page = ToolPage::kGrid;
}
void SubmitForm() {
	g_form.typedAt = -10.0;
	g_form.Tidy();
	if (!g_form.Ready()) {
		g_form.refusedAt = NowSeconds();
		return;
	}
	if (g_form.ForReminder()) {
		Do(ReminderSaved{g_form.reminderId, g_form.Due(), g_form.message.text});
		return CloseForm();
	}
	StartTimer(g_form.Length(), g_form.message.text);   // the page stays
	g_form.focus = 0;
	if (g_store.keys.browsing) g_store.keys.on = Spot{HitKind::Tool, ToolHit::kTimerStart};   // which pauses it now
	else IslandKeys::Release();
}
void DeleteFormReminder() {
	Do(ReminderDeleted{g_form.reminderId});
	CloseForm();
}
// Day
//
// At the time the reminder has. If that has gone by today, the form says so.
void PickDay(const SYSTEMTIME& day) {
	if (EarlierDay(day, Today())) return;
	g_form.Tidy();
	g_form.day = day;
	g_form.dayPicked = true;
}
// In 15 minutes, in an hour.
void PickSoon(int which) {
	g_form.SetDue(UnixNowSeconds() + (which == 0 ? 15 : 60) * 60);   // the minute that the clock will show then
}
// The arrow keys on the row of days: they pick the one beside it. Past the last one that is in the calendar's place.
bool OnDays(int id) { return id == ToolHit::kDayLabel || (id >= ToolHit::kDayRow && id < ToolHit::kDayRow + ToolHit::kDayCount); }
void StepDay(int by) {
	using namespace ToolHit;
	const SYSTEMTIME today = Today(), last = AddDays(today, kDayCount - 1);
	const bool further = g_form.focus == kDayLabel, there = EarlierDay(last, g_form.day);   // a day from the calendar
	SYSTEMTIME to = AddDays(today, g_form.focus - kDayRow + by);
	if (further) to = by > 0 ? AddDays(there ? g_form.day : last, 1) : there ? AddDays(g_form.day, -1) : last;
	if (EarlierDay(to, today)) return;
	PickDay(to);
	int k = 0;
	while (k < kDayCount && !SameDay(to, AddDays(today, k))) ++k;
	FocusField(k < kDayCount ? kDayRow + k : kDayLabel);
}
void OpenDatePicker() {
	g_form.Tidy();
	g_form.picking = EarlierDay(g_form.day, Today()) ? Today() : g_form.day;
	g_ui.page = ToolPage::kDatePicker;
	g_form.focus = ToolHit::kDayLabel;   // where the keys go again afterward
	g_form.pickerFocus = ToolHit::kDayFirst;
	g_form.pickingByKeys = false;
	IslandKeys::Take();
}
// Never into the past.
void MovePicker(int days) {
	const SYSTEMTIME to = AddDays(g_form.picking, days);
	g_form.picking = EarlierDay(to, Today()) ? Today() : to;
}
void MovePickerMonth(int by) {
	SYSTEMTIME to = g_form.picking;
	const int month = to.wYear * 12 + to.wMonth - 1 + by;
	to.wYear = static_cast<WORD>(month / 12);
	to.wMonth = static_cast<WORD>(month % 12 + 1);
	to.wDay = static_cast<WORD>(std::min<int>(to.wDay, GetDaysInMonth(to.wYear, to.wMonth)));
	g_form.picking = EarlierDay(to, Today()) ? Today() : to;
}
bool PickerAtFirstMonth() {
	const SYSTEMTIME today = Today();
	return g_form.picking.wYear == today.wYear && g_form.picking.wMonth == today.wMonth;
}
// The month stays, to see the day in it: the arrow or Esc goes back to the reminder.
void PickFromPicker(const SYSTEMTIME& day) {
	PickDay(day);
	g_form.picking = g_form.day;
}
// Its buttons, and then the days.
std::vector<int> PickerOrder() {
	using namespace ToolHit;
	std::vector<int> order = {kBack, kMonthBack, kMonthNext, kMonthToday, kDayFirst};
	if (PickerAtFirstMonth()) std::erase(order, kMonthBack);
	return order;
}
void FocusNextInPicker(int by) {
	g_form.pickerFocus = NextInOrder(PickerOrder(), g_form.pickerFocus, by);
	g_form.pickingByKeys |= g_form.pickerFocus == ToolHit::kDayFirst;
}
void StepPickerButton(int by) {   // not past the ends of the row
	std::vector<int> row = PickerOrder();
	row.pop_back();
	if (g_form.pickerFocus == (by > 0 ? ToolHit::kMonthNext : ToolHit::kMonthToday)) return;   // Today is not beside it
	const auto at = std::ranges::find(row, g_form.pickerFocus);
	if (at != row.end() && (by < 0 ? at != row.begin() : at + 1 != row.end())) g_form.pickerFocus = *(at + by);
}

std::wstring ReadClipboardText() {
	const auto clipboard = wil::open_clipboard(g_hwnd);
	const HANDLE data = clipboard ? GetClipboardData(CF_UNICODETEXT) : nullptr;
	if (!data) return {};
	const wil::unique_hglobal_locked locked(data);
	if (!locked) return {};
	const auto* chars = static_cast<const wchar_t*>(locked.get());
	return {chars, wcsnlen(chars, GlobalSize(data) / sizeof(wchar_t))};
}
// False if Windows didn't take it, as while another program has the clipboard open.
bool WriteClipboardText(const std::wstring& text) {
	if (text.empty()) return false;
	const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
	wil::unique_hglobal data(GlobalAlloc(GMEM_MOVEABLE, bytes));
	if (!data) return false;
	if (const wil::unique_hglobal_locked locked(data.get()); locked) std::memcpy(locked.get(), text.c_str(), bytes);
	else return false;
	const auto clipboard = wil::open_clipboard(g_hwnd);
	if (!clipboard || !EmptyClipboard() || !SetClipboardData(CF_UNICODETEXT, data.get())) return false;
	data.release();   // Windows owns it now
	return true;
}

void SwapHalf() {
	g_form.half = g_form.pm = !g_form.pm;
	g_form.typedAt = NowSeconds();
}

void RunToolHit(int id, const Settings& settings, int64_t item = 0);

// A whole time at once: "3:30 PM", "17:05". For the timer, "4:05" is minutes and seconds. Anything else changes nothing.
void PasteTime(const std::wstring& pasted) {
	std::vector<int> numbers;
	for (size_t i = 0; i < pasted.size();) {
		if (!iswdigit(pasted[i])) { ++i; continue; }
		size_t end = i;
		while (end < pasted.size() && iswdigit(pasted[end])) ++end;
		if (end - i > 2) return;
		numbers.push_back(_wtoi(pasted.substr(i, end - i).c_str()));
		i = end;
	}
	if (g_form.ForReminder()) {
		if (numbers.size() < 2 || numbers[0] > 23 || numbers[1] > 59) return;
		const auto plain = [](std::wstring s) {   // "p.m." is pm too
			std::erase_if(s, [](wchar_t c) { return c == L'.' || c == L' ' || c == 0xA0 || c == 0x202F; });
			return ToLowerCopy(s);
		};
		const std::wstring text = plain(pasted);
		const auto says = [&](const wchar_t* half, LCTYPE own) {
			wchar_t word[32] = {};
			GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, own, word, ARRAYSIZE(word));
			return text.contains(half) || (word[0] && text.contains(plain(word)));
		};
		std::optional<bool> said;
		if (says(L"pm", LOCALE_S2359)) said = true;
		else if (says(L"am", LOCALE_S1159)) said = false;
		g_form.TakeTime(numbers[0], numbers[1], said);
		g_form.Settle();
	} else {
		if (numbers.size() < 2 || numbers.size() > 3) return;
		if (numbers.size() == 2) numbers.insert(numbers.begin(), 0);
		if (numbers[1] > 59 || numbers[2] > 59) return;
		g_form.hours.Set(std::to_wstring(numbers[0]));
		g_form.minutes.Set(std::to_wstring(numbers[1]));
		g_form.seconds.Set(std::to_wstring(numbers[2]));
	}
}
// To the number before or after, or to AM and PM behind the last one of a time of day. False at the end.
bool StepNumber(int by) {
	using namespace ToolHit;
	const std::vector<int> order = !g_form.ForReminder() ? std::vector{kFieldHours, kFieldMinutes, kFieldSeconds}
								   : g_form.use12        ? std::vector{kFieldHours, kFieldMinutes, kAmPm}
														 : std::vector{kFieldHours, kFieldMinutes};
	const auto at = std::ranges::find(order, g_form.focus);
	if (at == order.end() || (by < 0 && at == order.begin()) || (by > 0 && at + 1 == order.end())) return false;
	FocusField(*(at + by));
	return true;
}
// On to the next one. The last one stays, and is typed anew from here.
void NumberDone() {
	if (StepNumber(1)) g_form.carried = true;
	else g_form.Tidy();
}
void TypeDigit(wchar_t digit) {
	if (g_form.focus == ToolHit::kAmPm) FocusField(ToolHit::kFieldHours);   // once more, from the start
	NumberField* number = g_form.Number(g_form.focus);
	if (!number) return;
	const NumberField::Took took = number->Type(digit);
	g_form.typedAt = NowSeconds();
	g_form.carried = false;
	g_form.timeTyped = true;
	if (took == NumberField::Took::More) return;
	NumberDone();
	if (took == NumberField::Took::NotMine) TypeDigit(digit);
}
// Takes out what was typed last: the number before, if the keys have only just come here from it.
void TakeBack() {
	const bool before = g_form.carried || g_form.focus == ToolHit::kAmPm || g_form.Number(g_form.focus)->text.empty();
	const bool take = g_form.carried || !before;
	if (before) StepNumber(-1);
	if (take) g_form.Number(g_form.focus)->TakeOut();
}
// True when it was one of a number's keys.
bool NumberKey(WPARAM key, bool ctrl) {
	NumberField& number = *g_form.Number(g_form.focus);
	switch (key) {
		case VK_LEFT: StepNumber(-1); return true;
		case VK_RIGHT: StepNumber(1); return true;
		case VK_BACK: TakeBack(); return true;
		case VK_DELETE: number.TakeOut(); return true;
		case 'C':
		case 'X':
			if (!ctrl) return false;
			if (WriteClipboardText(std::to_wstring(number.Value())) && key == 'X') number.TakeOut();
			return true;
		case 'V':
			if (ctrl) PasteTime(ReadClipboardText());
			return ctrl;
	}
	return false;
}

void PickerKeyDown(WPARAM key, bool shift) {
	if (key == VK_TAB) return KeysMoveNow() ? FocusNextInPicker(shift ? -1 : 1) : void();
	if (g_form.pickerFocus != ToolHit::kDayFirst && (key == VK_RETURN || key == VK_SPACE)) {
		RunToolHit(g_form.pickerFocus, *CurrentSettings());
		if (g_form.pickerFocus == ToolHit::kMonthBack && PickerAtFirstMonth()) g_form.pickerFocus = ToolHit::kMonthNext;
		return;
	}
	// On a button, left and right go to the one beside it, and down to the days, where they were left.
	if (g_form.pickerFocus != ToolHit::kDayFirst && key >= VK_LEFT && key <= VK_DOWN) {
		const bool today = g_form.pickerFocus == ToolHit::kMonthToday;   // that is under the others, beside the days
		if (key == VK_DOWN || (today && key == VK_RIGHT)) g_form.pickerFocus = ToolHit::kDayFirst, g_form.pickingByKeys = true;
		else if (today && key == VK_UP) g_form.pickerFocus = ToolHit::kBack;
		else if (key != VK_UP && KeysMoveNow()) StepPickerButton(key == VK_RIGHT ? 1 : -1);
		return;
	}
	if (key == VK_RETURN || key == VK_SPACE) return PickFromPicker(g_form.picking);
	if ((key < VK_PRIOR || key > VK_DOWN) || key == VK_END) return;
	g_form.pickingByKeys = true;
	switch (key) {
		case VK_LEFT: MovePicker(-1); break;
		case VK_RIGHT: MovePicker(1); break;
		case VK_UP: MovePicker(-7); break;
		case VK_DOWN: MovePicker(7); break;
		case VK_PRIOR: MovePickerMonth(-1); break;
		case VK_NEXT: MovePickerMonth(1); break;
		case VK_HOME: g_form.picking = Today(); break;
	}
}
void TextKeyDown(TextField& text, WPARAM key, bool ctrl, bool shift) {
	switch (key) {
		case VK_BACK: text.Backspace(ctrl); break;
		case VK_DELETE: text.Delete(ctrl); break;
		case VK_LEFT: text.MoveLeft(ctrl, shift); break;
		case VK_RIGHT: text.MoveRight(ctrl, shift); break;
		case VK_HOME: text.Leap(0, shift); break;
		case VK_END: text.Leap(text.text.size(), shift); break;
		case 'A': if (ctrl) text.SelectAll(); break;
		case 'C': if (ctrl) WriteClipboardText(text.Selected()); break;
		case 'X':
			if (ctrl && text.HasSelection() && WriteClipboardText(text.Selected())) text.EraseSelection();
			break;
		case 'V': if (ctrl) text.Insert(ReadClipboardText()); break;
	}
}
void FormKey(WPARAM key, bool ctrl, bool shift) {
	if (OnNewTimer() && g_form.focus == 0 && key != VK_ESCAPE) FocusField(ToolHit::kFieldMinutes);   // where the keys begin
	TextField* f = g_form.Text(g_form.focus);
	const bool number = g_form.Number(g_form.focus) != nullptr, half = g_form.focus == ToolHit::kAmPm;
	g_form.caretAt = NowSeconds();
	if (key != VK_BACK) g_form.carried = false;
	if (key == VK_ESCAPE) return GoBack();
	if (g_ui.page == ToolPage::kDatePicker) return PickerKeyDown(key, shift);
	if (key == VK_TAB) return KeysMoveNow() ? FocusNextField(shift ? -1 : 1) : void();
	if (key == VK_RETURN && (f || number || half)) return SubmitForm();
	if (number && NumberKey(key, ctrl)) return;
	if (half && key == VK_BACK) return TakeBack();
	if (half && key == VK_LEFT) return void(StepNumber(-1));
	if (!f && !number && (key == VK_RETURN || key == VK_SPACE)) return RunToolHit(g_form.focus, *CurrentSettings());
	if (key == VK_UP || key == VK_DOWN || (!f && !half && (key == VK_LEFT || key == VK_RIGHT))) {
		const int by = key == VK_UP || key == VK_RIGHT ? 1 : -1;
		if (OnDays(g_form.focus)) StepDay(by);
		else if (half) SwapHalf();
		else g_form.Nudge(by);
		return;
	}
	if (f) TextKeyDown(*f, key, ctrl, shift);
}
void FormKeyDown(WPARAM key, bool ctrl, bool shift) {
	FormKey(key, ctrl, shift);
	KeepTimer();
}
void TypeChar(wchar_t c) {
	g_form.caretAt = NowSeconds();
	if (TextField* text = g_form.Text(g_form.focus)) {
		if (c >= 32 && c != 127) text->Insert(std::wstring_view(&c, 1));
		return;
	}
	const NumberField* number = g_form.Number(g_form.focus);
	if (!number && g_form.focus != ToolHit::kAmPm) return;
	if (c >= L'0' && c <= L'9') return TypeDigit(c);
	if (number && number->Waiting() && wcschr(L":.,", c)) return NumberDone();
	if (g_form.ForReminder() && g_form.use12 && c && wcschr(L"aApP", c)) {
		FocusField(ToolHit::kAmPm);
		g_form.half = g_form.pm = c == L'p' || c == L'P';
		g_form.typedAt = NowSeconds();
	}
}
void FormChar(wchar_t c) {
	TypeChar(c);
	KeepTimer();
}

}
