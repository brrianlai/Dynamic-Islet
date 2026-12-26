// Keyboard
//
// The custom timer and the reminder editor. Everything here runs on the window thread, which owns the window. It all
// starts from a key, a click or the wheel, and the window procedure asks for a new frame after each of those.
namespace Tools {

// Days
SYSTEMTIME Today() { return LocalFromUnix(UnixNowSeconds()); }
std::wstring DescribeDay(const SYSTEMTIME& day) {
    const SYSTEMTIME today = Today();
    if (SameDay(day, today)) return L"Today";
    if (SameDay(day, AddDays(today, 1))) return L"Tomorrow";
    return FormatIslandDate(day, L"", day.wYear == today.wYear ? L"ddd, MMM d" : L"MMM d, yyyy");
}
// How long until a reminder is due, once that is within the hour: "In 12 min". Before that nothing.
std::wstring DescribeWait(int64_t unix) {
    const int64_t wait = unix - UnixNowSeconds();
    if (wait <= 0) return L"Now";
    if (wait >= 3600) return {};
    return wait > 59 * 60 ? std::wstring(L"In 1 hour") : std::format(L"In {} min", (wait + 59) / 60);
}
// When it is due: "Today, 5:44 PM", "Tomorrow, 1:11 PM".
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

// A number of one or two digits, with a place for each. While it is typed into, the next key either fills a place or shows
// that the number is complete.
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
    TextField message;
    int focus = 0;               // the field being typed in, or the button Tab has reached, as a ToolHit id; 0 = none
    double caretAt = 0.0;        // the last key or click: the caret blinks from there
    float clickFraction = -1.0f; // a click in a line of text, 0..1 across it, for the drawing code to place the caret
    int64_t reminderId = 0;      // the reminder being changed; 0 = a new one
    SYSTEMTIME day{};
    bool carried = false;        // the keys came here by themselves, when the number before was complete
    bool unsent = false;         // a new reminder that is neither saved nor given up
    int offered = -1;            // the time of day it came with, in minutes, or -1
    bool dayPicked = false;      // by hand. Until then, it is the next one on which the time is still to come
    bool use12 = false, pm = false;
    double refusedAt = -10.0;    // Enter was pressed with nothing to start or save: the fields shake
    SYSTEMTIME picking{};        // the day the date picker is on; its month is the one shown
    bool pickingByKeys = false;  // the keys are on the days, so the light shows which one Enter picks
    int pickerFocus = ToolHit::kDayFirst;   // which of its buttons Tab has reached there. kDayFirst: the days, which the arrows go through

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
    int MinuteOfDay() const { return HourOfDay() * 60 + std::min(minutes.Value(), 59); }
    bool AsOffered() const { return !dayPicked && MinuteOfDay() == offered; }
    bool Begun() const { return !message.text.empty() || !AsOffered(); }
    void SetDue(int64_t unix) {
        day = LocalFromUnix(unix);
        dayPicked = false;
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
        day = DayFor(HourOfDay(), std::min(minutes.Value(), 59), UnixNowSeconds());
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

    // Tidies the numbers after typing: 07 -> 7 (in a time of day 7 -> 07), and what was taken out is back.
    void Tidy() {
        if (ForReminder()) SetTimeOfDay(HourOfDay(), std::min(minutes.Value(), 59));
        else for (NumberField* f : {&hours, &minutes, &seconds}) f->Set(std::to_wstring(std::min(f->Value(), f->most)));
        Settle();
    }
    // Up, Down and the wheel. Going past the end comes round again.
    void Nudge(int by, int id) {
        NumberField* f = Number(id);
        if (!f) return;
        carried = false;
        typedAt = NowSeconds();
        if (f == &hours && ForReminder()) {
            SetTimeOfDay((HourOfDay() + by + 24) % 24, std::min(minutes.Value(), 59));
        } else {
            const int count = f->most + 1, to = (std::min(f->Value(), f->most) + by + count) % count;
            f->Set(ForReminder() ? std::format(L"{:02}", to) : std::to_wstring(to));
        }
        Settle();
    }
    void Nudge(int by) { Nudge(by, focus); }
};
ToolForm g_form;
std::optional<ToolForm> g_draft;   // a new reminder that something else came in front of

// On a page that is typed in, or the date picker one of them opened.
bool OnToolForm() { return ToolPage::Depth(g_ui.page) >= 2; }

void FocusField(int id) {
    if (g_form.focus != id) g_form.Tidy();
    g_form.focus = id;
    g_form.carried = false;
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
    const int at = static_cast<int>(std::find(order.begin(), order.end(), now) - order.begin()) % count;
    return order[(at + by + count) % count];
}
void FocusNextField(int by) {
    using namespace ToolHit;
    std::vector<int> order = {kBack, kFieldMessage};
    if (g_form.reminderId != 0) order.push_back(kDelete);
    if (g_form.Ready()) order.push_back(kSubmit);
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
}

void ResetForm(int page) {
    if (g_form.unsent && g_form.Begun()) g_draft = std::move(g_form);
    g_ui.pageBehind = -1;
    g_form = ToolForm{};
    g_form.minutes.most = g_form.seconds.most = 59;
    g_ui.page = page;
}
void OpenTimerForm() {
    ResetForm(ToolPage::kTimerForm);
    const int64_t s = Latest().timer.duration.count() / 1000;   // starts from the last length used
    g_form.hours.Set(std::to_wstring(std::min<int64_t>(s / 3600, 99)));
    g_form.minutes.Set(std::to_wstring(s / 60 % 60));
    g_form.seconds.Set(std::to_wstring(s % 60));
    g_form.message.Set(Latest().timer.message);
    FocusField(ToolHit::kFieldMinutes);
}
void OpenReminderForm(int64_t id, const Settings& settings) {
    ResetForm(ToolPage::kReminderForm);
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
        g_form.dayPicked = !SameDay(g_form.day, Today());   // its day was picked, once
    }
    FocusField(ToolHit::kFieldMessage);
}
void CloseForm() {
    g_ui.page = g_form.ForReminder() ? ToolPage::kReminders : ToolPage::kTimer;
    g_form.focus = 0;
    g_form.unsent = false;
    if (!g_store.keys.browsing) IslandKeys::Release();   // else the keys go on through the page
}
// One page back: Esc, and the arrow at the top.
void GoBack() {
    if (g_ui.page == ToolPage::kDatePicker) g_ui.page = ToolPage::kReminderForm;
    else if (OnToolForm()) CloseForm();
    else g_ui.page = ToolPage::kGrid;
}
void SubmitForm() {
    g_form.typedAt = -10.0;
    g_form.Tidy();
    if (!g_form.Ready()) {
        g_form.refusedAt = NowSeconds();
        return;
    }
    if (!g_form.ForReminder()) {
        SetTimer(g_form.Length(), g_form.message.text);
    } else {
        Do(ReminderSaved{g_form.reminderId, g_form.Due(), g_form.message.text});
    }
    CloseForm();
}
// Enter. A timer waits for Start after that, so the keys go on to it: once more starts it.
void SubmitWithKeys() {
    const bool stay = !g_form.ForReminder() && IslandKeys::active, browsing = g_store.keys.browsing;
    if (stay) g_store.keys.browsing = true;   // or closing the form gives the keyboard back
    SubmitForm();
    if (OnToolForm()) g_store.keys.browsing = browsing;
    else if (stay) g_store.keys.on = Spot{HitKind::Tool, ToolHit::kTimerStart};
}
void DeleteFormReminder() {
    Do(ReminderDeleted{g_form.reminderId});
    CloseForm();
}
// Day
//
// Moves the reminder to `day` at the time it has. If that has gone by today, the form says so.
void PickDay(const SYSTEMTIME& day) {
    if (EarlierDay(day, Today())) return;
    g_form.Tidy();
    g_form.day = day;
    g_form.dayPicked = true;
}
// The reminder form's shortcuts: in 15 minutes, in an hour.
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
// Moves the picker by days, never into the past.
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

// Keys
std::wstring ReadClipboardText() {
    std::wstring text;
    if (!OpenClipboard(g_hwnd)) return text;
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
        if (const auto* chars = static_cast<const wchar_t*>(GlobalLock(data))) {
            text.assign(chars, wcsnlen(chars, GlobalSize(data) / sizeof(wchar_t)));
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    return text;
}
void WriteClipboardText(const std::wstring& text) {
    if (text.empty() || !OpenClipboard(g_hwnd)) return;
    EmptyClipboard();
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* to = GlobalLock(data)) {
            std::memcpy(to, text.c_str(), bytes);
            GlobalUnlock(data);
            if (!SetClipboardData(CF_UNICODETEXT, data)) GlobalFree(data);
        } else {
            GlobalFree(data);
        }
    }
    CloseClipboard();
}

void SwapHalf() {
    g_form.pm = !g_form.pm;
    g_form.typedAt = NowSeconds();
}

void RunToolHit(int id, const Settings& settings);

void FormChar(wchar_t c);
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
        int hour = numbers[0];
        if (hour <= 12 && says(L"pm", LOCALE_S2359)) hour = hour % 12 + 12;
        else if (hour <= 12 && says(L"am", LOCALE_S1159)) hour %= 12;
        g_form.SetTimeOfDay(hour, numbers[1]);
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
    const auto at = std::find(order.begin(), order.end(), g_form.focus);
    if (at == order.end() || (by < 0 && at == order.begin()) || (by > 0 && at + 1 == order.end())) return false;
    FocusField(*(at + by));
    return true;
}
// It is all there: on to the next one. The last one stays, and is typed anew from here.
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
// The keys that a number has. True when it was one of them.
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
            WriteClipboardText(std::to_wstring(number.Value()));
            if (key == 'X') number.TakeOut();
            return true;
        case 'V':
            if (ctrl) PasteTime(ReadClipboardText());
            return ctrl;
    }
    return false;
}

void FormKeyDown(WPARAM key, bool ctrl, bool shift) {
    TextField* f = g_form.Text(g_form.focus);
    const bool number = g_form.Number(g_form.focus) != nullptr, half = g_form.focus == ToolHit::kAmPm;
    g_form.caretAt = NowSeconds();
    if (key != VK_BACK) g_form.carried = false;
    if (key == VK_ESCAPE) return GoBack();
    if (g_ui.page == ToolPage::kDatePicker) {
        if (key == VK_TAB) return KeysMoveNow() ? FocusNextInPicker(shift ? -1 : 1) : void();
        if (g_form.pickerFocus != ToolHit::kDayFirst && (key == VK_RETURN || key == VK_SPACE)) {
            RunToolHit(g_form.pickerFocus, *CurrentSettings());
            if (g_form.pickerFocus == ToolHit::kMonthBack && PickerAtFirstMonth()) g_form.pickerFocus = ToolHit::kMonthNext;   // it goes no further back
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
        return;
    }
    if (key == VK_TAB) return KeysMoveNow() ? FocusNextField(shift ? -1 : 1) : void();
    if (key == VK_RETURN && (f || number || half)) return SubmitWithKeys();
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
    if (!f) return;
    switch (key) {
        case VK_BACK: f->Backspace(ctrl); break;
        case VK_DELETE: f->Delete(ctrl); break;
        case VK_LEFT: f->MoveLeft(ctrl, shift); break;
        case VK_RIGHT: f->MoveRight(ctrl, shift); break;
        case VK_HOME: f->MoveTo(0, shift); break;
        case VK_END: f->MoveTo(f->text.size(), shift); break;
        case 'A': if (ctrl) f->SelectAll(); break;
        case 'C': if (ctrl) WriteClipboardText(f->Selected()); break;
        case 'X':
            if (ctrl && f->HasSelection()) {
                WriteClipboardText(f->Selected());
                f->EraseSelection();
            }
            break;
        case 'V': if (ctrl) f->Insert(ReadClipboardText()); break;
    }
}
void FormChar(wchar_t c) {
    g_form.caretAt = NowSeconds();
    if (TextField* text = g_form.Text(g_form.focus)) {
        if (c >= 32 && c != 127) text->Insert(std::wstring_view(&c, 1));
        return;
    }
    const NumberField* number = g_form.Number(g_form.focus);
    if (!number && g_form.focus != ToolHit::kAmPm) return;
    if (c >= L'0' && c <= L'9') return TypeDigit(c);
    if (number && number->Waiting() && wcschr(L":.,", c)) return NumberDone();
    // A or P picks the half of the day.
    if (g_form.ForReminder() && g_form.use12 && c && wcschr(L"aApP", c)) {
        FocusField(ToolHit::kAmPm);
        g_form.pm = c == L'p' || c == L'P';
        g_form.typedAt = NowSeconds();
    }
}

// Reminder list
std::vector<Reminder> UpcomingReminders(const State& tools) {   // soonest first
    std::vector<Reminder> list = tools.reminders;
    std::stable_sort(list.begin(), list.end(), [](const Reminder& a, const Reminder& b) { return a.dueUnix < b.dueUnix; });
    return list;
}
// Pointing at the timer or stopwatch beside the island: open on its page, this once. The timer goes first, as it
// does in the pill.
void ShowLiveTool(const Settings& settings) {
    if (!TabEnabled(settings, Tab::Control)) return;
    const LiveTool tool = LiveToolNow(Latest());
    if (tool == LiveTool::None) return;
    if (g_ui.pageBehind < 0 || g_ui.page != g_ui.visitPage) g_ui.pageBehind = g_ui.page;   // pointed at again it is still the first one
    g_ui.page = g_ui.visitPage = tool == LiveTool::Timer ? ToolPage::kTimer : ToolPage::kStopwatch;
    VisitTab(Tab::Control);
}
// The island has closed: the page from before is there again, unless the user went on to another one.
void SettleClosedPage() {
    if (const int page = std::exchange(g_ui.pageBehind, -1); page >= 0 && g_ui.page == g_ui.visitPage) g_ui.page = page;
}

// A closed pill is never this tall.
bool IslandLooksOpen(const Settings& settings) { return g_pillClientRect.bottom - g_pillClientRect.top > 100.0f * SizeScale(settings); }

// The running or paused timer or stopwatch under the pointer: its small pill, its button, or anywhere on its page.
LiveTool LiveToolAt(const HitRegion& hit, int x, const Settings& settings) {
    LiveTool tool = LiveTool::None;
    if (IslandLooksOpen(settings)) {
        if (CurrentTab(settings) != Tab::Control) return LiveTool::None;
        const bool grid = g_ui.page == ToolPage::kGrid && hit.kind == HitKind::Tool;
        if (g_ui.page == ToolPage::kTimer || (grid && (hit.index == ToolHit::kTimer || hit.index == ToolHit::kTimerStart))) tool = LiveTool::Timer;
        if (g_ui.page == ToolPage::kStopwatch || (grid && (hit.index == ToolHit::kStopwatch || hit.index == ToolHit::kSwStart))) tool = LiveTool::Stopwatch;
    } else if (const float at = static_cast<float>(x); g_onIsland.IsBeside(at) && g_onIsland.At(at).kind == IslandKind::ToolLive) {
        tool = LiveToolNow(Latest());
    }
    if (tool == LiveTool::Timer && Latest().timer.phase == TimerState::Phase::Idle) return LiveTool::None;
    if (tool == LiveTool::Stopwatch && !Latest().stopwatch.Active()) return LiveTool::None;
    return tool;
}
MenuItems LiveToolItems(LiveTool tool) {
    if (tool == LiveTool::Timer) {
        const bool running = Latest().timer.phase == TimerState::Phase::Running;
        return {{.label = running ? L"Pause timer" : L"Resume timer", .run = ToggleTimer}, {.label = L"Clear timer", .run = ResetTimer}};
    }
    const bool running = Latest().stopwatch.running;
    MenuItems items = {{.label = running ? L"Pause stopwatch" : L"Resume stopwatch", .run = ToggleStopwatch}};
    if (running) items.push_back({.label = L"Lap", .run = LapOrResetStopwatch});
    items.push_back({.label = L"Clear stopwatch", .run = ClearStopwatch});
    return items;
}
// From the clock, to the pages of the two.
MenuItems ToolPageItems(const Settings& settings) {
    if (!TabEnabled(settings, Tab::Control)) return {};
    const auto open = [](int page) { return [page] { OpenOnTab(Tab::Control); g_ui.page = page; }; };
    return {{.label = L"Timer", .run = open(ToolPage::kTimer)}, {.label = L"Stopwatch", .run = open(ToolPage::kStopwatch)}};
}

// On a reminder: changes or clears that one, or brings it back. On the card that leads to them, or elsewhere on their page: all of them.
MenuItems ReminderItemsAt(const HitRegion& hit, const Settings& settings) {
    if (!IslandLooksOpen(settings)) return {};
    const std::vector<Reminder> list = UpcomingReminders(Latest());
    const int id = hit.kind == HitKind::Tool ? hit.index : 0;
    const Tab tab = CurrentTab(settings);
    const bool page = tab == Tab::Control && g_ui.page == ToolPage::kReminders;
    int row = -1;
    if (page || tab == Tab::Calendar) {
        if (id >= ToolHit::kReminderFirst) row = (id - ToolHit::kReminderFirst) % (ToolHit::kReminderTick - ToolHit::kReminderFirst);
        else if (id >= ToolHit::kUpcoming && id < ToolHit::kUpcoming + ToolHit::kUpcomingCount) row = id - ToolHit::kUpcoming;
    }
    if (row >= 0 && row < static_cast<int>(list.size()) && !list[row].firing) {
        if (list[row].tickedAt > 0.0) return {{.label = L"Undo", .run = [which = list[row].id] { Do(ReminderTicked{which}); }}};
        MenuItems items = {{.label = L"Edit reminder", .run = [which = list[row].id] {
            OpenOnTab(Tab::Control);
            OpenReminderForm(which, *CurrentSettings());
        }}};
        items.push_back({.label = L"Clear reminder", .run = [which = list[row].id] { Do(ReminderDeleted{which}); }});
        return items;
    }
    const bool card = tab == Tab::Control && g_ui.page == ToolPage::kGrid && id == ToolHit::kReminders;
    if (!(page || card)) return {};
    MenuItems items;
    if (std::any_of(list.begin(), list.end(), [](const Reminder& r) { return !r.firing && !r.removed; })) items.push_back({.label = L"Clear all reminders", .run = [] { Do(RemindersCleared{}); }});
    if (Latest().AnyRemoved()) items.push_back({.label = L"Undo clear", .run = [] { Do(RemindersBroughtBack{}); }});
    return items;
}

// Clicks
//
// A tap on a control center button or an alert's button. Runs on the window thread (it owns the window).
void RunToolHit(int id, const Settings& settings) {
    using namespace ToolHit;
    auto in = [id](int first, int count) { return id >= first && id < first + count; };
    if (id == kScreenshot || id == kCalculator) LaunchToolApp(id);
    else if (id == kReminders) LoadReminders(), g_ui.page = ToolPage::kReminders;
    else if (id == kTimer) g_ui.page = ToolPage::kTimer;
    else if (id == kStopwatch) g_ui.page = ToolPage::kStopwatch;
    else if (id == kBack) GoBack();
    else if (in(kPresetFirst, kPresetCount)) SetTimer(std::chrono::minutes(kTimerPresetsMin[id - kPresetFirst]), L"");
    else if (in(kAddFirst, 3)) AddTimerTime(std::chrono::minutes(kAddMin[id - kAddFirst]));
    else if (id == kCustom) OpenTimerForm();
    else if (IsTextField(id)) FocusField(id);
    else if (id == kSubmit) SubmitForm();
    else if (id == kDelete) DeleteFormReminder();
    else if (in(kDayRow, kDayCount)) PickDay(AddDays(Today(), id - kDayRow));
    else if (id == kDayLabel) OpenDatePicker();
    else if (id == kMonthBack || id == kMonthNext) MovePickerMonth(id == kMonthNext ? 1 : -1);
    else if (id == kMonthToday) PickFromPicker(Today());
    else if (in(kDayFirst + 1, 31)) {
        SYSTEMTIME day = g_form.picking;
        day.wDay = static_cast<WORD>(id - kDayFirst);
        PickFromPicker(day);
    }
    else if (id == kAmPm) SwapHalf();
    else if (in(kSoonFirst, kSoonCount)) PickSoon(id - kSoonFirst);
    else if (id == kReminderNew) OpenReminderForm(0, settings);
    else if (in(kUpcoming, kUpcomingCount)) {
        g_ui.page = ToolPage::kReminders;
        GoToTab(Tab::Control);
    }
    else if (id >= kReminderFirst) {
        const std::vector<Reminder> list = UpcomingReminders(Latest());
        const size_t row = (id - kReminderFirst) % (kReminderTick - kReminderFirst);
        if (row >= list.size()) return;
        if (id >= kReminderTick) Do(ReminderTicked{list[row].id});
        else if (list[row].tickedAt <= 0.0) OpenReminderForm(list[row].id, settings);
    }
    else if (id == kTimerStart) ToggleTimer();
    else if (id == kTimerReset) ResetTimer();
    else if (id == kSwStart) ToggleStopwatch();
    else if (id == kSwLap) LapOrResetStopwatch();
    else if (id == kAlertSnooze || id == kAlertDismiss) AnswerToolAlert(id == kAlertSnooze, settings);
}

// Esc and Tab without the keyboard: hot keys that exist only while the pointer is on one of the tools' pages, or on an open
// island that was clicked. The app being used keeps its own the rest of the time.
namespace EscapeKey {
bool held = false;
void Want(bool want) {
    if (want == held || !g_hwnd) return;
    if (want) held = RegisterHotKey(g_hwnd, ID_ESCAPE_HOTKEY, MOD_NOREPEAT, VK_ESCAPE) != FALSE;
    else UnregisterHotKey(g_hwnd, ID_ESCAPE_HOTKEY), held = false;
}
}  // namespace EscapeKey
namespace TabKey {
bool held = false;
// @testing
bool pretend = false;   // the tests must not take the key from the app in front
// @end testing
void Want(bool want) {
    if (want == held || !g_hwnd) return;
    // @testing
    if (pretend) return void(held = want);
    // @end testing
    if (want) {
        held = RegisterHotKey(g_hwnd, ID_TAB_HOTKEY, 0, VK_TAB) != FALSE;
        if (held) RegisterHotKey(g_hwnd, ID_TAB_BACK_HOTKEY, MOD_SHIFT, VK_TAB);
        else g_store.keys.ready = false;   // another program has it: no use in asking each time
    } else {
        UnregisterHotKey(g_hwnd, ID_TAB_HOTKEY), UnregisterHotKey(g_hwnd, ID_TAB_BACK_HOTKEY), held = false;
    }
}
}  // namespace TabKey
// What works as soon as the island was clicked: Page Up and Page Down turn the tabs, and Space plays or pauses. That takes no
// more than those keys, so the app in front keeps the keyboard.
struct ShortcutKeys {
    std::vector<std::pair<int, UINT>> keys;   // the id of each, and the key
    bool held = false;
    void Want(bool want) {
        if (want == held || !g_hwnd) return;
        held = want;   // one that another program has just doesn't work here
        // @testing
        if (TabKey::pretend) return;
        // @end testing
        for (const auto& [id, key] : keys) {
            if (want) RegisterHotKey(g_hwnd, id, key == VK_SPACE ? MOD_NOREPEAT : 0, key);
            else UnregisterHotKey(g_hwnd, id);
        }
    }
};
ShortcutKeys g_pageKeys{{{ID_PAGE_UP_HOTKEY, VK_PRIOR}, {ID_PAGE_DOWN_HOTKEY, VK_NEXT}}}, g_spaceKey{{{ID_SPACE_HOTKEY, VK_SPACE}}};

}  // namespace Tools
