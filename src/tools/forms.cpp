// What is typed in: the length and the name of a new timer, the reminder being written, and its date and time. Window thread
// only. It all starts from a key, a click, or the wheel, and the window procedure asks for a new frame after each of those.
// The keys are in form_keys.cpp.
namespace Tools {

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

// When a reminder is due, as it is picked: to the minute.
struct When {
	std::optional<SYSTEMTIME> day;
	std::optional<int> minute;   // after midnight; never without a day
	bool operator==(const When& other) const {
		return minute == other.minute && day.has_value() == other.day.has_value() && (!day || SameDay(*day, *other.day));
	}
};

// The reminder that is being written in the list: a new one, or one from there. It stays as it is while another page shows.
struct ReminderEditor {
	bool open = false;
	int64_t id = 0;              // 0: a new one
	TextField name{.maxLength = kMaxMessage};
	std::optional<SYSTEMTIME> day;
	std::optional<int> minute;   // after midnight; never without a day
	bool moved = false;          // another day or time was picked. Until then, they are as they were saved

	bool Named() const { return !Trimmed(name.text).empty(); }
	bool Begun() const { return Named() || day; }
	When Picked() const { return {day, minute}; }
	int64_t Due() const { return day ? UnixAt(*day, minute.value_or(kAllDayHour * 60)) : 0; }
	void SetWhen(std::optional<SYSTEMTIME> on, std::optional<int> at) {
		day = on;
		minute = at;
		moved = true;
		Settle();
	}
	// A time needs a day, and one that is over goes on to the next day.
	void Settle() {
		if (!moved) return;
		if (minute && (!day || Due() <= UnixNowSeconds())) day = NextDayAt(*minute);
		else if (day && EarlierDay(*day, Today())) day = Today();
	}
};
ReminderEditor g_editor;

// Forms
//
// Hours and minutes serve both: how long the timer runs, or the time of day on the Date & time page.
struct ToolForm {
	NumberField hours, minutes, seconds;
	TextField message{.maxLength = kMaxMessage};
	bool forTimer = false;       // it has the timer's length and name (FollowTimer)
	int focus = 0;               // the field being typed in, or the button Tab has reached, as a ToolHit id; 0 = none
	bool tabbed = false;         // the keys brought it there, and no click
	double caretAt = 0.0;        // the caret blinks from there
	float clickFraction = -1.0f; // a click in a line of text, 0..1 across it, for the drawing code to place the caret
	bool carried = false;        // the keys came here by themselves, when the number before was complete
	double refusedAt = -10.0;    // Enter was pressed with nothing to start or save: the fields shake

	bool ofDay = false;          // it has a date and a time
	std::optional<SYSTEMTIME> day;
	bool timed = false;
	When opened;                 // what the page began with, which isn't always what the reminder has
	bool use12 = false, pm = false;
	MonthOfYear month;           // the one that shows

	NumberField* Number(int id) { return id == ToolHit::kFieldHours ? &hours : id == ToolHit::kFieldMinutes ? &minutes : id == ToolHit::kFieldSeconds ? &seconds : nullptr; }
	TextField* Text(int id) { return id == ToolHit::kFieldMessage ? &message : id == ToolHit::kFieldName ? &g_editor.name : nullptr; }
	// 0 and 13 to 23 say themselves which half of the day they are in.
	int HourOfDay() const {
		const int h = std::min(hours.Value(), 23);
		return use12 && h >= 1 && h <= 12 ? h % 12 + (pm ? 12 : 0) : h;
	}
	int MinuteOfDay() const { return HourOfDay() * 60 + std::min(minutes.Value(), 59); }
	When Picked() const { return {day, timed ? std::optional(MinuteOfDay()) : std::nullopt}; }
	ToolMs Length() const {
		return ToolMs((hours.Value() * 3600LL + minutes.Value() * 60LL + seconds.Value()) * 1000LL);
	}
	void SetTimeOfDay(int minute) {
		const int h = minute / 60;
		pm = h >= 12;
		hours.most = use12 ? 12 : 23;
		hours.Set(use12 ? std::to_wstring(h % 12 == 0 ? 12 : h % 12) : std::format(L"{:02}", h));
		minutes.Set(std::format(L"{:02}", minute % 60));
	}
	// The clock was changed to 12 or 24 hours: the same time, the other way.
	void UseClock(bool twelve) {
		if (twelve == use12) return;
		const int minute = MinuteOfDay();
		use12 = twelve;
		SetTimeOfDay(minute);
		if (!use12 && focus == ToolHit::kAmPm) focus = ToolHit::kFieldMinutes;
	}
	bool Ready() const { return Length().count() > 0; }   // Start can be pressed

	// After typing: 07 -> 7 (in a time of day 7 -> 07), and what was taken out is back.
	void Tidy() {
		if (ofDay) return SetTimeOfDay(MinuteOfDay());
		for (NumberField* f : {&hours, &minutes, &seconds}) f->Set(std::to_wstring(std::min(f->Value(), f->most)));
	}
	// A timer's hours end at the most there can be. All the others go round.
	int Within(const NumberField& f, int to) const {
		const int count = f.most + 1;
		return &f == &hours && !ofDay ? std::clamp(to, 0, f.most) : (to % count + count) % count;
	}
	// Up, Down, and the wheel.
	void Nudge(int by, int id) {
		NumberField* f = Number(id);
		if (!f) return;
		carried = false;
		if (f == &hours && ofDay) return SetTimeOfDay((MinuteOfDay() + by * 60 + kDayMin) % kDayMin);   // round the whole day
		const int to = Within(*f, std::min(f->Value(), f->most) + by);
		f->Set(ofDay ? std::format(L"{:02}", to) : std::to_wstring(to));
	}
	void Nudge(int by) { Nudge(by, focus); }
};
ToolForm g_form;

// On the timer's page while none is going: it has the numbers to set.
bool OnNewTimer() { return g_ui.page == ToolPage::kTimer && Latest().timer.phase == TimerState::Phase::Idle; }
// A reminder is being written, or can be: an empty list has the row for it from the start.
bool Writing() {
	if (Latest().reminders.empty()) return true;
	const Reminder* from = Latest().Find(g_editor.id);
	return g_editor.open && (g_editor.id == 0 || (from && from->tickedAt <= 0.0));
}
bool OnEditor() { return g_ui.page == ToolPage::kReminders && Writing(); }
// On a page that is typed in.
bool OnToolForm() { return g_ui.page == ToolPage::kWhen || OnNewTimer() || OnEditor(); }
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
// The keyboard goes back, unless it goes on through the page.
void LeaveFields() {
	g_form.focus = 0;
	if (!g_store.keys.browsing) IslandKeys::Release();
}

void ResetForm() {
	if (g_ui.pageBehind == ToolPage::kWhen) g_ui.pageBehind = ToolPage::kReminders;   // what was picked there is gone from the form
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

}
