// The keys on a page that is typed in, and the clipboard.
namespace Tools {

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
	if (g_form.ofDay) {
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
		// "3:30" alone stays in the half that shows.
		const bool pm = said.value_or(g_form.pm);
		const int hour = numbers[0];
		g_form.SetTimeOfDay((hour >= 1 && hour <= 12 && (said || g_form.use12) ? hour % 12 + (pm ? 12 : 0) : hour) * 60 + numbers[1]);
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
	const std::vector<int> order = !g_form.ofDay ? std::vector{kFieldHours, kFieldMinutes, kFieldSeconds}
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
// Everything that Tab stops at, as it is read.
std::vector<int> TabOrder() {
	using namespace ToolHit;
	std::vector<int> order = {kBack};
	if (g_ui.page == ToolPage::kWhen) {
		if (g_form.month.count > ThisMonth().count) order.push_back(kMonthBack);
		order.insert(order.end(), {kMonthNext, kSubmit, kDateSwitch, kTimeSwitch});
		if (g_form.timed) order.insert(order.end(), {kFieldHours, kFieldMinutes});
		if (g_form.timed && g_form.use12) order.push_back(kAmPm);
		order.push_back(kDayFirst);
	} else if (OnEditor()) {
		if (g_editor.Named()) order.push_back(kSubmit);
		else if (!Latest().reminders.empty()) order.push_back(kReminderNew);
		order.push_back(kFieldName);
		if (g_editor.id != 0) order.push_back(kDelete);
		order.insert(order.end(), {kChipDate, kChipTime});
	} else {
		order.push_back(kFieldMessage);
		if (g_form.Ready()) order.push_back(kTimerStart);
		order.insert(order.end(), {kFieldHours, kFieldMinutes, kFieldSeconds});
	}
	return order;
}
void FocusNextField(int by) {
	const std::vector<int> order = TabOrder();
	const int count = static_cast<int>(order.size()), at = static_cast<int>(std::ranges::find(order, g_form.focus) - order.begin()) % count;
	FocusField(order[static_cast<size_t>((at + by + count) % count)]);
	g_form.tabbed = true;
	g_store.pointer.hovered = Spot{};   // what the pointer rests on doesn't light up as the keys leave it
}
// The keys begin where there is the most to type.
void FindFocus() {
	if (std::ranges::contains(TabOrder(), g_form.focus)) return;
	FocusField(g_ui.page == ToolPage::kWhen ? ToolHit::kDayFirst : OnEditor() ? ToolHit::kFieldName : ToolHit::kFieldMinutes);
}

// The arrow at the top, and the mouse's back button.
void GoBack() {
	if (g_ui.page == ToolPage::kWhen) return CloseWhen(false);
	const bool form = OnToolForm();
	if (g_ui.page == ToolPage::kReminders) LeaveEditor();
	if (!ReturnFrom(g_ui.page)) g_ui.page = ToolPage::kGrid;
	if (form) LeaveFields();
}
// Esc first gives up the reminder that is being written.
void EscapeForm() {
	if (!OnEditor() || !CancelEditor()) GoBack();
}
void StartTyped() {
	g_form.Tidy();
	if (!g_form.Ready()) {
		g_form.refusedAt = NowSeconds();
		return;
	}
	StartTimer(g_form.Length(), g_form.message.text);   // the page stays
	g_form.focus = 0;
	if (g_store.keys.browsing) g_store.keys.on = Spot{HitKind::Tool, ToolHit::kTimerStart};   // which pauses it now
	else IslandKeys::Release();
}
void SubmitForm() {
	if (g_ui.page == ToolPage::kWhen) CloseWhen(true);
	else if (OnEditor()) SaveReminder();
	else StartTyped();
}

void FormKey(WPARAM key, bool ctrl, bool shift) {
	if (key == VK_ESCAPE) return EscapeForm();
	FindFocus();
	TextField* f = g_form.Text(g_form.focus);
	const bool number = g_form.Number(g_form.focus) != nullptr, half = g_form.focus == ToolHit::kAmPm, days = g_form.focus == ToolHit::kDayFirst;
	g_form.caretAt = NowSeconds();
	if (key != VK_BACK) g_form.carried = false;
	if (key == VK_TAB) return KeysMoveNow() ? FocusNextField(shift ? -1 : 1) : void();
	if (key == VK_RETURN && (f || number || half || days)) return SubmitForm();
	if (number && NumberKey(key, ctrl)) return;
	if (half && key == VK_BACK) return TakeBack();
	if (half && key == VK_LEFT) return void(StepNumber(-1));
	if (!f && !number && !days && (key == VK_RETURN || key == VK_SPACE)) return RunToolHit(g_form.focus, *CurrentSettings());
	if (f) return TextKeyDown(*f, key, ctrl, shift);
	switch (key) {
		case VK_LEFT: if (days) StepDay(-1); break;
		case VK_RIGHT: if (days) StepDay(1); break;
		case VK_UP:
		case VK_DOWN:
			if (days) StepDay(key == VK_UP ? -7 : 7);
			else if (half) SwapHalf();
			else g_form.Nudge(key == VK_UP ? 1 : -1);
			break;
		case VK_PRIOR: if (days) StepMonth(-1); break;
		case VK_NEXT: if (days) StepMonth(1); break;
		case VK_HOME: if (days) PickDay(Today()); break;
	}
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
	if (g_form.ofDay && g_form.use12 && c && wcschr(L"aApP", c)) {
		FocusField(ToolHit::kAmPm);
		g_form.pm = c == L'p' || c == L'P';
	}
}
void FormChar(wchar_t c) {
	TypeChar(c);
	KeepTimer();
}

}
