// @testing
// Test menu
//
// Only in the test build (build/build.py --testing): sets off each alert, to see it without waiting for the real thing.
// One that is turned off in the settings can't be picked.

// Small, and it stays that way until the pointer has left.
void CloseIsland() {
	g_store.view.clickExpanded = false;
	Tools::g_ui.holdClosed = true;
}
// A pretend battery goes into it too, or its next reading would take the alert down again.
void TryLowPower(double now) {
	PretendBattery::Wish wish = g_pretendBattery.Now(now);
	const int percent = wish.on ? wish.percent : 20;
	if (wish.on) {
		wish.saver = true;
		g_pretendBattery.Set(wish, now);
		Alerts::BatteryWatch::known.saver = 1;   // told of here
	}
	Alerts::ShowLowPower(percent);
}
MenuItems TestAlertItems(const Settings& settings) {
	using Alerts::BatteryAlertKind;
	using Alerts::StatusKind;
	MenuItems items;
	const auto add = [&](const wchar_t* label, bool on, std::function<void()> raise) {
		items.push_back({.label = label, .run = [raise = std::move(raise)] {
			CloseIsland();
			raise();
		}, .enabled = on});
	};
	add(L"Caps Lock on", settings.capsLock, [] { PostEvent(Alerts::LockKeyPressed{true}); });
	add(L"Caps Lock off", settings.capsLock, [] { PostEvent(Alerts::LockKeyPressed{false}); });
	add(L"Num Lock on", settings.numLock, [] { PostEvent(Alerts::LockKeyPressed{true, Alerts::LockKey::Num}); });
	add(L"Num Lock off", settings.numLock, [] { PostEvent(Alerts::LockKeyPressed{false, Alerts::LockKey::Num}); });
	add(L"Do Not Disturb on", settings.dndAlerts, [] { Alerts::ShowMode(StatusKind::DoNotDisturb, true); });
	add(L"Do Not Disturb off", settings.dndAlerts, [] { Alerts::ShowMode(StatusKind::DoNotDisturb, false); });
	add(L"Airplane mode on", settings.airplaneAlerts, [] { Alerts::ShowMode(StatusKind::Airplane, true); });
	add(L"Airplane mode off", settings.airplaneAlerts, [] { Alerts::ShowMode(StatusKind::Airplane, false); });
	items.push_back(MenuLine());
	add(L"Low battery", settings.batteryAlerts, [] { Alerts::ShowLowBattery(20); });
	add(L"Very low battery", settings.batteryAlerts, [] { Alerts::ShowLowBattery(10); });
	add(L"Low power mode on", settings.batteryAlerts, [] { TryLowPower(NowSeconds()); });
	add(L"Charging", settings.batteryAlerts, [] { Alerts::ShowBatteryAlert(BatteryAlertKind::Charging, L"Charging", L"64%", 64); });
	add(L"Charged", settings.batteryAlerts, [] { Alerts::ShowBatteryAlert(BatteryAlertKind::Charged, L"Charged", L"100%", 100); });
	items.push_back(MenuLine());
	add(L"Bluetooth connected", settings.bluetoothAlerts, [] { Alerts::ShowStatusPill(StatusKind::Bluetooth, L"Connected", L"Headphones"); });
	add(L"USB connected", settings.usbAlerts, [] { Alerts::ShowStatusPill(StatusKind::Usb, L"Connected", L"Card Reader"); });
	add(L"Audio output changed", settings.outputPill, [] { PostEvent(Alerts::OutputChanged{L"Speakers"}); });
	add(L"Notification", settings.notificationBanners, [] {
		PostEvent(Alerts::NotificationsArrived{{{.active = true, .app = L"Messages", .aumid = L"DynamicIslet.Test", .title = L"Alex", .body = L"See you at six?"}}});
	});
	items.push_back(MenuLine());
	add(L"Timer finished", settings.controlCenter, [] { Tools::Do(Tools::AlertTried{true}); });
	add(L"Reminder due", settings.controlCenter, [] { Tools::Do(Tools::AlertTried{false}); });
	return items;
}

// Plugging it in or running out raises the same alerts as on a laptop, so a battery that comes up starts unplugged.
void PretendTo(const PretendBattery::Wish& wish, double now) {
	using Alerts::BatteryWatch::known;
	const bool was = g_pretendBattery.Now(now).on;
	g_pretendBattery.Set(wish, now);
	if (was == wish.on) return;
	known = {.energySaver = known.energySaver, .said = known.said};
	if (wish.on) known.percent = g_pretendBattery.Now(now).percent, known.ac = known.saver = 0;
}
MenuItems PretendBatteryItems() {
	using Wish = PretendBattery::Wish;
	const Wish now = g_pretendBattery.Now(NowSeconds());
	MenuItems items;
	const auto add = [&](std::wstring label, bool checked, bool enabled, std::function<void(Wish&)> change) {
		items.push_back({.label = std::move(label), .run = [change = std::move(change)] {
			Wish wish = g_pretendBattery.Now(NowSeconds());
			wish.percent = 0;
			change(wish);
			CloseIsland();
			PretendTo(wish, NowSeconds());
			LookAgain(kPower);
		}, .checked = checked, .enabled = enabled});
	};
	add(L"None", !now.on, true, [](Wish& w) { w = {}; });
	add(L"On battery", now.on && !now.charging, true, [](Wish& w) { w.on = true, w.charging = false; });
	add(L"Charging", now.on && now.charging, true, [](Wish& w) { w.on = w.charging = true; });
	items.push_back(MenuLine());
	add(L"Low power mode", now.on && now.saver, now.on, [](Wish& w) { w.saver = !w.saver; });
	items.push_back(MenuLine());
	for (const int percent : {98, 64, 22, 12}) add(std::format(L"Set to {}%", percent), false, now.on, [percent](Wish& w) {
		w.percent = percent;
		Alerts::BatteryWatch::known.lowShown = Alerts::BatteryWatch::known.criticalShown = false;   // it warns each time it is picked
	});
	return items;
}

// On top of the setting, to look at an animation closely. It lasts until the mod is loaded again.
MenuItems AnimationSpeedItems() {
	const float now = g_testSpeed.load();
	MenuItems items;
	for (const auto& [label, speed] : {std::pair{L"Double", 2.0f}, {L"Normal", 1.0f}, {L"Half", 0.5f}, {L"A quarter", 0.25f}, {L"A tenth", 0.1f}}) {
		items.push_back(MenuChoice(label, now == speed, [speed] { g_testSpeed = speed; }));
	}
	return items;
}

// Goes on to whichever comes first of dimming and hiding, and the time runs on from there to the other one.
MenuItem EnterIdleItem(const Settings& settings) {
	const int dim = settings.idleDimSec, hide = settings.idleHideSec, first = dim > 0 && hide > 0 ? std::min(dim, hide) : std::max(dim, hide);
	return {.label = L"Enter idle", .run = [first] {
		CloseIsland();
		g_pretendIdle.Begin(first, NowSeconds());
	}, .enabled = first > 0};
}
// @end testing
