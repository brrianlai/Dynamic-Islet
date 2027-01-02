// Control center
//
// The pages, their buttons, and what each does. Window thread only. The state is in state.cpp, what changes it in
// events.cpp, and what is typed in is in forms.cpp.
namespace Tools {

// Hit ids for HitKind::Tool.
namespace ToolHit {
	constexpr int kScreenshot = 0, kCalculator = 1, kReminders = 2, kTimer = 3, kStopwatch = 4;
	constexpr int kBack = 20;
	constexpr int kTimerStart = 30, kTimerReset = 31;
	constexpr int kMoreFirst = 33, kLessFirst = 36;    // below and above the hours, minutes, and seconds of a new timer
	constexpr int kSwStart = 40, kSwLap = 41;
	constexpr int kAlertSnooze = 50, kAlertDismiss = 51;
	// The forms' text fields, then their buttons.
	constexpr int kFieldHours = 60, kFieldMinutes = 61, kFieldSeconds = 62, kFieldMessage = 63, kFieldName = 64;   // the last two: of a timer, and of a reminder
	constexpr bool IsTextField(int id) { return id >= kFieldHours && id <= kFieldName; }
	// The number that `id` is or changes, as its field. 0: none.
	constexpr int NumberOf(int id) {
		for (const int first : {kFieldHours, kMoreFirst, kLessFirst}) if (id >= first && id < first + 3) return kFieldHours + id - first;
		return 0;
	}
	constexpr int kSubmit = 70, kDelete = 71, kAmPm = 74;
	constexpr int kChipDate = 75, kChipTime = 76;      // of the reminder being written: the pull-downs
	constexpr int kDateSwitch = 77, kTimeSwitch = 78;  // on the Date & time page
	constexpr int kReminderNew = 80;
	constexpr int kAddFirst = 85;                      // 85..87: more time for a running timer, in kAddMin order
	constexpr int kMonthBack = 90, kMonthNext = 91;
	constexpr int kDayFirst = 100;                     // 101..131: the days of the month. The keys are on all of them
	constexpr int kLapList = 140, kReminderList = 141; // where the wheel scrolls. A click there only ends writing
	constexpr int kUpcoming = 142, kUpcomingCount = 3; // the reminders beside the calendar
	constexpr int kReminderFirst = 1000;               // the reminder list: 1000 on opens one, 2000 on ticks it off
	constexpr int kReminderTick = 2000;
	constexpr bool IsReminder(int id) { return id >= kReminderFirst || (id >= kUpcoming && id < kUpcoming + kUpcomingCount); }
	// The same for every row: a reminder can change rows between a press and its release.
	constexpr int WithoutRow(int id) { return id >= kReminderTick ? kReminderTick : id >= kReminderFirst ? kReminderFirst : IsReminder(id) ? kUpcoming : id; }
	constexpr bool IsPlainArea(int id) { return id == kLapList || id == kReminderList; }
	constexpr bool OnReminderList(int id) { return id == kReminderList || id >= kReminderFirst || id == kFieldName || id == kDelete || id == kChipDate || id == kChipTime; }
}
constexpr int kTimerPresetsMin[] = {5, 15, 30};   // in the menu
constexpr int kAddMin[3] = {1, 5, 10};

namespace ToolPage {
	constexpr int kGrid = 0, kTimer = 1, kStopwatch = 2, kReminders = 3, kWhen = 4;   // kWhen: the date and time of a reminder
	// Steps in from the grid, so going deeper slides one way and coming back the other.
	constexpr bool IsSheet(int page) { return page != kGrid; }   // comes up from below
	constexpr int Depth(int page) { return page == kGrid ? 0 : page == kWhen ? 2 : 1; }
}

// A number of a new timer in hand. The larger ones are below: pulled up, one of them comes to the middle. Let go of in a
// swing, it runs on a little.
struct LengthWheel {
	static constexpr float kStep = 29.0f, kGives = 0.6f;   // from one number to the next, and how many numbers it goes past its ends
	struct Spot { double at = 0.0; float moved = 0.0f; };
	int id = 0;                    // the number's field, or 0
	bool dragged = false;
	float moved = 0.0f;            // in numbers, on from where it was
	int from = 0;
	std::optional<int> most;       // without one, it goes round
	float grabY = 0.0f, stepPx = 1.0f;   // in client pixels
	Spot before{}, last{};         // where it was a moment ago, for its speed
	double movedAt = 0.0;

	void Move(float y, double now) {
		dragged |= std::fabs(y - grabY) > 3.0f;
		if (!dragged) return;
		moved = (grabY - y) / stepPx;
		if (most) {
			const float to = static_cast<float>(from) + moved, end = static_cast<float>(*most), past = to < 0.0f ? to : to > end ? to - end : 0.0f;
			moved += std::copysign(kGives * (1.0f - std::exp(-std::fabs(past) / 2.0f)), past) - past;   // it gives less and less
		}
		if (now - last.at >= 0.03) before = std::exchange(last, {now, moved});
		movedAt = now;
	}
	int Now() const { return from + static_cast<int>(std::lround(moved)); }
	// Where it comes to rest.
	int Rest(double now) const {
		const float speed = now - movedAt < 0.06 && now > before.at ? (moved - before.moved) / static_cast<float>(now - before.at) : 0.0f;
		return from + static_cast<int>(std::lround(moved + std::clamp(speed * 0.18f, -20.0f, 20.0f)));
	}
};

// How the tools are shown, which isn't part of the state.
struct Ui {
	LengthWheel wheel;
	Drawn<int> page{ToolPage::kGrid};
	ScrollList lapScroll, reminderScroll;
	struct Found { int64_t id = 0; double since = -1.0; };   // since: when its row was first drawn
	Found found;               // the reminder that was clicked beside the calendar, or just saved
	bool holdClosed = false;   // an alert was answered: stay small until the pointer has left
	int visitPage = 0, pageBehind = -1;   // the page that pointing at the timer led to, and the one it replaced, or -1
	int entryPage = 0;         // the page that another tab led to: see g_store.tabs.backTo
	bool left = false;         // Back has returned there, and this page is still sliding out
	bool loaded = false;       // the reminders, from storage
	bool clocksLoaded = false; // the timer and the stopwatch
};
Ui g_ui;

// Window thread: with every click so far.
const State& Latest() { return *StateStore::OnWindowThread().tools; }

void Do(Action what) { Send(Happened{std::move(what), {ToolClock::now(), UnixNowSeconds(), NowSeconds()}}); }

// Tries again for as long as Windhawk couldn't keep a value, so that nothing is gone after a restart. Only the newest counts.
class Storage {
   public:
	explicit Storage(const wchar_t* name) : name_(name) {}
	void Save(std::wstring text) {
		std::lock_guard lock(mutex_);
		const bool waiting = unsaved_.has_value();
		unsaved_ = std::move(text);
		if (TrySave() || waiting) return;
		Wh_Log(L"Couldn't save %s; trying again.", name_);
		if (!Tasks::Run(SaveLater())) unsaved_.reset();   // so that the next time starts one
	}

   private:
	static constexpr int kAgainMs = 2000, kMostMs = 60000;
	bool TrySave() {
		if (!Wh_SetStringValue(name_, unsaved_->c_str())) return false;
		unsaved_.reset();
		return true;
	}
	Task<> SaveLater() {
		for (int ms = kAgainMs;; ms = std::min(ms * 2, kMostMs)) {
			const bool last = co_await Pause(ms);   // also once more as the mod is unloaded
			std::lock_guard lock(mutex_);
			if (!unsaved_ || TrySave() || last) co_return;
		}
	}
	const wchar_t* name_;
	std::mutex mutex_;
	std::optional<std::wstring> unsaved_;
};
constexpr const wchar_t *kRemindersKey = L"Reminders", *kClocksKey = L"Clocks";
Storage g_reminderStorage{kRemindersKey}, g_clockStorage{kClocksKey};
std::wstring Stored(const wchar_t* name) {
	std::vector<wchar_t> buf(65536);
	return {buf.data(), std::min(Wh_GetStringValue(name, buf.data(), buf.size()), buf.size())};
}

void LoadReminders() {
	if (g_ui.loaded) return;
	g_ui.loaded = true;
	std::vector<Reminder> list = RemindersFrom(Stored(kRemindersKey));
	if (!list.empty()) Do(RemindersLoaded{std::move(list)});
}
void LoadClocks() {
	if (std::exchange(g_ui.clocksLoaded, true)) return;
	if (Clocks clocks = ClocksFrom(Stored(kClocksKey), BothClocks::Now()); clocks != Clocks{}) Do(ClocksLoaded{std::move(clocks)});
}

// Until the next timer or reminder is due, for loops that otherwise sleep.
double SecondsToNextTool(const Settings& settings) {
	double best = 1e9;
	if (Latest().timer.phase == TimerState::Phase::Running) {
		best = std::chrono::duration<double>(Latest().timer.endsAt - ToolClock::now()).count();
	}
	if (!settings.controlCenter) return std::max(0.0, best);   // PollTools leaves reminders alone then
	if (const double ticked = Latest().LastTick(); ticked > 0.0) best = std::min(best, kTickSec - (NowSeconds() - ticked));
	const int64_t nowUnix = UnixNowSeconds();
	for (const Reminder& r : Latest().reminders) {
		if (r.Waits()) best = std::min(best, static_cast<double>(r.dueUnix - nowUnix));
	}
	return std::max(0.0, best);
}

// True when something new needs showing.
bool PollTools(const Settings& settings) {
	const size_t waiting = Latest().alerts.size();
	LoadClocks();
	if (settings.controlCenter) LoadReminders();
	if (SecondsToNextTool(settings) <= 0.0) Do(TimePassed{settings.controlCenter});
	return Latest().alerts.size() > waiting;
}

// With an alert's own buttons.
void AnswerToolAlert(int64_t alert, Answer answer, const Settings& settings) {
	if (NowSeconds() >= Latest().answerableAt) Do(AlertAnswered{answer, settings.snoozeMin, alert});
}
void StartTimer(ToolMs duration, std::wstring message) { Do(TimerStarted{duration, std::move(message)}); }
void ToggleTimer() { Do(TimerToggled{}); }
void AddTimerTime(ToolMs more) { Do(TimerExtended{more}); }
void SetTimer(ToolMs length, std::wstring message) { Do(TimerSet{length, std::move(message)}); }   // it waits for Start
void ResetTimer() { Do(TimerCanceled{}); }
void ToggleStopwatch() { Do(StopwatchToggled{}); }
void ClearStopwatch() {
	g_ui.lapScroll = ScrollList{};
	Do(StopwatchCleared{});
}
void LapOrResetStopwatch() {
	if (Latest().stopwatch.running) Do(StopwatchLapped{});
	else ClearStopwatch();
}

void LaunchToolApp(int id) {
	const wchar_t* target = id == ToolHit::kScreenshot ? L"ms-screenclip:" : L"calc.exe";
	g_slowWork.Post([target] { ShellExecuteW(nullptr, L"open", target, nullptr, nullptr, SW_SHOWNORMAL); });
}

// One that runs before one that is paused, and then the timer before the stopwatch. One that is paused leaves the pill
// after a few minutes, but keeps its time, and comes back when it is resumed.
LiveTool LiveToolNow(const State& tools) {
	const auto stays = [now = ToolClock::now()](ToolClock::time_point since) { return now - since < std::chrono::minutes(5); };
	const TimerState& t = tools.timer;
	const StopwatchState& s = tools.stopwatch;
	if (t.phase == TimerState::Phase::Running) return LiveTool::Timer;
	if (s.running) return LiveTool::Stopwatch;
	if (t.phase == TimerState::Phase::Paused && stays(t.pausedAt)) return LiveTool::Timer;
	if (s.Active() && stays(s.stoppedAt)) return LiveTool::Stopwatch;
	return LiveTool::None;
}

// The list a hit belongs to, for the wheel; null when there is nothing more to scroll to.
ScrollList* ListUnder(int id) {
	if (CurrentTab(*CurrentSettings()) != Tab::Control) return nullptr;   // the calendar has reminders too, but no list
	ScrollList* list = id == ToolHit::kLapList ? &g_ui.lapScroll
					   : ToolHit::OnReminderList(id) ? &g_ui.reminderScroll : nullptr;
	return list && list->Max() > 0.0f ? list : nullptr;
}
// The keys are on a reminder, or on its circle: the list scrolls to it.
constexpr float kReminderRowH = 38.0f;
void BringIntoSight(int id) {
	ScrollList* list = id >= ToolHit::kReminderFirst ? ListUnder(id) : nullptr;
	const int row = (id - ToolHit::kReminderFirst) % (ToolHit::kReminderTick - ToolHit::kReminderFirst);
	if (list) list->Show(static_cast<float>(row) * kReminderRowH, static_cast<float>(row + 1) * kReminderRowH);
}

}
