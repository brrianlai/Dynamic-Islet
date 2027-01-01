// What puts alerts up and takes them down. A notification with more waiting behind it goes sooner, but still gets long
// enough to read.
constexpr double kQueuedNotificationSeconds = 2.5;
constexpr double kMostWhileOthersWait = 6.0;   // for an app that goes on sending, from when another one waits
constexpr size_t kMaxQueuedToasts = 5;
constexpr size_t kMaxQueuedUnknown = 2;   // of those places, for senders without an app id
constexpr size_t kMaxToastIds = 64;   // older notifications stay in Windows
constexpr double kReturnSeconds = 2.0;   // at least, for an alert that comes back after another covered it

namespace Reducer {

// Paused from the right-click menu: what comes meanwhile is not told later either. Timers and reminders still show.
bool Paused(const AppState& app, double now) { return now < app.alerts->pausedUntil; }

double NotificationTime(const Alerts::State& alerts) { return alerts.toasts.empty() ? alerts.times.toRead : std::min(alerts.times.toRead, kQueuedNotificationSeconds); }

// Shows the next waiting notification, or none.
void AdvanceToast(Alerts::State& alerts, double now) {
	if (alerts.toasts.empty()) {
		alerts.notification = {};
		return;
	}
	alerts.notification = std::move(alerts.toasts.front());
	alerts.toasts.pop_front();
	alerts.notification.shownAt = now;
	alerts.notification.expiresAt = now + NotificationTime(alerts);
	alerts.notification.makesWayAt = now + kMostWhileOthersWait;
	alerts.notification.waited = 0.0;
	alerts.notification.revision = ++alerts.lastRevision;
}

// Two apps can have the same name, so only the app id says that two are from one. Without it, none is.
bool SameSender(const Alerts::NotificationSnapshot& a, const Alerts::NotificationSnapshot& b) { return !a.aumid.empty() && a.aumid == b.aumid; }

// Unknown senders don't fold, so a noisy one could fill the queue. The oldest makes way.
void PushToast(std::deque<Alerts::NotificationSnapshot>& toasts, Alerts::NotificationSnapshot next) {
	const auto unknown = [](const Alerts::NotificationSnapshot& toast) { return toast.aumid.empty(); };
	if (unknown(next) && static_cast<size_t>(std::ranges::count_if(toasts, unknown)) >= kMaxQueuedUnknown) {
		toasts.erase(std::ranges::find_if(toasts, unknown));
	} else if (toasts.size() >= kMaxQueuedToasts) {
		toasts.pop_front();
	}
	toasts.push_back(std::move(next));
}

// Shortens the current banner only when another is waiting.
void QueueToast(Alerts::State& alerts, Alerts::NotificationSnapshot next, double now) {
	Alerts::NotificationSnapshot& current = alerts.notification;
	next.arrivedAt = now;
	next.revision = ++alerts.lastRevision;
	if (next.windowsIds.size() > kMaxToastIds) next.windowsIds.erase(next.windowsIds.begin(), next.windowsIds.end() - kMaxToastIds);
	// Several from one app fold into one banner: the newest message shows, with a count badge.
	// One that replaces an earlier one takes its place, and counts no more than that did.
	const auto known = [&next](const Alerts::WindowsId& id) { return std::ranges::contains(next.windowsIds, id.number, &Alerts::WindowsId::number); };
	const auto replaced = [&](const Alerts::NotificationSnapshot& old) { return old.aumid == next.aumid && std::ranges::any_of(old.windowsIds, known); };
	auto fold = [&](Alerts::NotificationSnapshot& into) {
		next.count = into.count + (std::erase_if(into.windowsIds, known) ? 0 : 1);
		const size_t total = into.windowsIds.size() + next.windowsIds.size();
		if (total > kMaxToastIds) into.windowsIds.erase(into.windowsIds.begin(), into.windowsIds.begin() + (total - kMaxToastIds));
		into.windowsIds.insert(into.windowsIds.end(), next.windowsIds.begin(), next.windowsIds.end());
		next.windowsIds = std::move(into.windowsIds);
		if (!next.icon) next.icon = into.icon;
		next.shownAt = into.shownAt;
		next.expiresAt = into.expiresAt;
		next.makesWayAt = into.makesWayAt;
		into = std::move(next);
	};
	if (const auto old = std::ranges::find_if(alerts.toasts, replaced); old != alerts.toasts.end()) return fold(*old);
	if (alerts.held) {   // many can come meanwhile: only the latest of each app is kept
		const auto same = std::ranges::find_if(alerts.toasts, [&](const auto& waiting) { return SameSender(waiting, next); });
		if (same != alerts.toasts.end()) {
			fold(*same);
			std::rotate(same, same + 1, alerts.toasts.end());
			return;
		}
		PushToast(alerts.toasts, std::move(next));
		return;
	}
	if (current.active && current.expiresAt > now && (SameSender(current, next) || replaced(current))) {
		fold(current);
		const double until = now + NotificationTime(alerts);
		current.expiresAt = alerts.toasts.empty() ? until : std::max(current.expiresAt, std::min(until, current.makesWayAt));
		return;
	}
	if (!alerts.toasts.empty() && SameSender(alerts.toasts.back(), next)) {
		fold(alerts.toasts.back());
		return;
	}
	if (!current.active || (current.expiresAt <= now && alerts.toasts.empty())) {
		next.shownAt = now;
		next.expiresAt = now + alerts.times.toRead;
		current = std::move(next);
		return;
	}
	if (alerts.toasts.empty()) current.makesWayAt = now + kMostWhileOthersWait;
	if (const double soon = now + kQueuedNotificationSeconds; soon < current.expiresAt) current.expiresAt = soon, current.waited = 0.0;
	PushToast(alerts.toasts, std::move(next));
}

// What a new alert takes the place of. Whatever it leaves up waits underneath, such as a low battery warning.
void TakePlace(Alerts::State& alerts, Alerts::AlertKind by) {
	using enum Alerts::AlertKind;
	const bool mode = by == Status && IsMode(alerts.status.kind);
	if (by == Output || mode) alerts.lockKey.active = false;   // these only confirm what was just done: the latest wins
	if (by == LockKey || mode) alerts.output.active = false;
	if (by == Battery) alerts.status.active = false;
	if (by == Status && !IsLow(alerts.batteryAlert.kind)) alerts.batteryAlert.active = false;
}

void StayUntil(auto& alert, double until) {
	alert.waited += std::max(0.0, until - alert.expiresAt);
	alert.expiresAt = std::max(alert.expiresAt, until);
}

// One passing alert shows at a time, in this order (see ChooseActivities). The ones underneath wait.
void LetCoveredWait(Alerts::State& alerts, double now) {
	double until = alerts.lockKey.active && now < alerts.lockKey.expiresAt ? alerts.lockKey.expiresAt : 0.0;
	auto next = [&](auto& alert) {
		if (!alert.active || now >= alert.expiresAt) return;
		if (until > 0.0) StayUntil(alert, until + kReturnSeconds);
		until = alert.expiresAt;
	};
	next(alerts.output);
	next(alerts.status);
	next(alerts.batteryAlert);
	next(alerts.notification);
}

Outcome Apply(AppState& app, Alerts::NotificationsArrived&& e, double now) {
	// A music player tells of every song it starts, and the island shows that already.
	std::erase_if(e.items, [&](const Alerts::NotificationSnapshot& item) {
		return !item.aumid.empty() && item.aumid == app.media->sourceAppUserModelId && app.media->FromMusicPlayer();
	});
	if (e.items.empty() || Paused(app, now)) return {};
	Alerts::State& alerts = app.alerts.Edit();
	for (Alerts::NotificationSnapshot& item : e.items) QueueToast(alerts, std::move(item), now);
	LetCoveredWait(alerts, now);
	return {.changed = true, .wake = alerts.held ? Wake::None : Wake::Pop};
}

Outcome Apply(AppState& app, Alerts::BatteryAlertRaised&& e, double now);

// The notification and a low battery warning, until the island has closed.
void SetAside(Alerts::State& alerts, double now) {
	if (alerts.notification.active) alerts.toasts.push_front(std::exchange(alerts.notification, {}));
	if (alerts.batteryAlert.active && now < alerts.batteryAlert.expiresAt && IsLow(alerts.batteryAlert.kind)) {
		alerts.lowBattery = std::exchange(alerts.batteryAlert, {});
	}
}

Outcome Apply(AppState& app, Alerts::AlertsHeld&& e, double now) {
	if (app.alerts->held == e.held) return {};
	Alerts::State& alerts = app.alerts.Edit();
	alerts.held = e.held;
	if (e.held) {
		SetAside(alerts, now);
		return {.changed = true};
	}
	Outcome out{.changed = true};
	if (!alerts.toasts.empty()) {
		AdvanceToast(alerts, now);
		out.wake = Wake::Pop;
	}
	if (const auto low = std::exchange(alerts.lowBattery, {})) {
		const double stays = alerts.notification.expiresAt - now;
		out = Apply(app, Alerts::BatteryAlertRaised{low->kind, low->title, low->detail, low->percent}, now);
		Alerts::State& up = app.alerts.Edit();   // it goes first, and the notification then gets its full time
		if (up.notification.active) StayUntil(up.notification, up.batteryAlert.expiresAt + stays);
	} else {
		LetCoveredWait(alerts, now);
	}
	return out;
}

Outcome Apply(AppState& app, Alerts::AlertPointed&& e, double now) {
	Alerts::State& alerts = app.alerts.Edit();
	alerts.yields = e.on && e.yields;
	const auto stay = [&](auto& alert) { if (e.on && alert.active && now < alert.expiresAt) alert.expiresAt = std::max(alert.expiresAt, now + kReturnSeconds); };
	stay(alerts.notification);
	if (IsLow(alerts.batteryAlert.kind)) stay(alerts.batteryAlert);
	LetCoveredWait(alerts, now);
	return {.changed = true};
}

Outcome Apply(AppState& app, Alerts::NotificationIconFound&& e, double) {
	Alerts::State& alerts = app.alerts.Edit();
	for (Alerts::NotificationSnapshot& waiting : alerts.toasts) {
		if (waiting.aumid == e.aumid) waiting.icon = e.icon;
	}
	if (alerts.notification.aumid != e.aumid) return {};
	alerts.notification.icon = std::move(e.icon);
	return {.changed = true};
}

Outcome TakeNotificationDown(Alerts::State& alerts, double now) {
	AdvanceToast(alerts, now);
	return {.changed = true, .wake = alerts.notification.active ? Wake::Pop : Wake::None};
}
Outcome DismissNotification(Alerts::State& alerts, double now) {
	std::vector<Alerts::WindowsId> ids = std::move(alerts.notification.windowsIds);
	Outcome out = TakeNotificationDown(alerts, now);
	if (!ids.empty()) out.effects.push_back(Alerts::RemoveFromWindows{std::move(ids)});
	return out;
}

Outcome Apply(AppState& app, Alerts::NotificationOpened&& e, double now) {
	const Alerts::NotificationSnapshot& up = app.alerts->notification;
	const bool still = up.active && now < up.expiresAt && up.revision == e.what.revision;
	Outcome out = still ? TakeNotificationDown(app.alerts.Edit(), now) : Outcome{};
	out.effects.push_back(Alerts::OpenSender{std::move(e.what.aumid), std::move(e.what.app), std::move(e.what.windowsIds)});
	return out;
}

// One that shows or waits may be from an app that no longer does. They all stay in Windows.
Outcome Apply(AppState& app, Alerts::AppsChosen&& e, double now) {
	const auto left = [&](const Alerts::NotificationSnapshot& toast) { return !Alerts::FromAChosenApp(e.apps, toast.app, toast.aumid); };
	const bool shown = app.alerts->notification.active && left(app.alerts->notification);
	if (!shown && std::ranges::none_of(app.alerts->toasts, left)) return {};
	Alerts::State& alerts = app.alerts.Edit();
	std::erase_if(alerts.toasts, left);
	if (!shown) return {.changed = true};
	const Outcome out = TakeNotificationDown(alerts, now);
	LetCoveredWait(alerts, now);
	return out;
}

// Those under it come up sooner, by what is left of the time they were to wait for it. True when there are any.
bool PutAway(Alerts::State& alerts, Alerts::AlertKind kind, double now) {
	double left = 0.0;
	if (kind == Alerts::AlertKind::LockKey && std::exchange(alerts.lockKey.active, false)) left = alerts.lockKey.expiresAt - now;
	bool more = false;
	const auto next = [&](Alerts::AlertKind its, auto& alert) {
		if (!alert.active || now >= alert.expiresAt) return;
		if (its == kind) {
			alert.active = false;
			left = alert.expiresAt - now;
		} else if (left > 0.0) {
			const double sooner = std::min({left, alert.waited, std::max(0.0, alert.expiresAt - now - kReturnSeconds)});
			alert.expiresAt -= sooner;
			alert.waited -= sooner;
			more = true;
		}
	};
	next(Alerts::AlertKind::Output, alerts.output);
	next(Alerts::AlertKind::Status, alerts.status);
	next(Alerts::AlertKind::Battery, alerts.batteryAlert);
	next(Alerts::AlertKind::Notification, alerts.notification);
	LetCoveredWait(alerts, now);
	return more;
}

Outcome Apply(AppState& app, Alerts::AlertDismissed&& e, double now) {
	const Alerts::State& alerts = *app.alerts;
	const auto matches = [&](const auto& alert) { return alert.active && now < alert.expiresAt && e.revision == alert.revision; };
	switch (e.kind) {
		case Alerts::AlertKind::Notification: return matches(alerts.notification) ? DismissNotification(app.alerts.Edit(), now) : Outcome{};
		case Alerts::AlertKind::LockKey: if (!matches(alerts.lockKey)) return {}; break;
		case Alerts::AlertKind::Output: if (!matches(alerts.output)) return {}; break;
		case Alerts::AlertKind::Status: if (!matches(alerts.status)) return {}; break;
		case Alerts::AlertKind::Battery: if (!matches(alerts.batteryAlert)) return {}; break;
	}
	return {.changed = true, .wake = PutAway(app.alerts.Edit(), e.kind, now) ? Wake::Pop : Wake::None};
}

bool QuickIsUp(const Alerts::State& alerts) { return alerts.lockKey.active || alerts.output.active || alerts.status.active || (alerts.batteryAlert.active && !IsLow(alerts.batteryAlert.kind)); }
Outcome Apply(AppState& app, Alerts::QuickPassed&&, double) {
	if (!QuickIsUp(*app.alerts)) return {};
	Alerts::State& alerts = app.alerts.Edit();
	alerts.lockKey.active = alerts.output.active = alerts.status.active = false;
	if (!IsLow(alerts.batteryAlert.kind)) alerts.batteryAlert.active = false;
	return {.changed = true};
}

Outcome Apply(AppState& app, Alerts::NotificationsCleared&&, double) {
	Alerts::State& alerts = app.alerts.Edit();
	alerts.toasts.clear();
	alerts.notification = {};
	return {.changed = true};
}

Outcome Apply(AppState& app, Alerts::AlertsDismissed&&, double) {
	Alerts::State& alerts = app.alerts.Edit();
	alerts.toasts.clear();
	alerts.notification = {};
	alerts.lowBattery.reset();
	alerts.lockKey.active = alerts.output.active = alerts.status.active = alerts.batteryAlert.active = false;
	return {.changed = true, .wake = Wake::Pop};
}

Outcome Apply(AppState& app, Alerts::AlertsPaused&& e, double now) {
	if (now < e.until) Apply(app, Alerts::AlertsDismissed{}, now);
	app.alerts.Edit().pausedUntil = e.until;
	return {.changed = true};
}

Outcome Apply(AppState& app, Alerts::LockKeyPressed&& e, double now) {
	if (Paused(app, now)) return {};
	Alerts::State& alerts = app.alerts.Edit();
	Alerts::LockKeySnapshot& lock = alerts.lockKey;
	// Already showing (rapid presses of the same key): only its state changes.
	// The other key takes the place as a new alert, but the island has nothing to push for: it is there already.
	const bool up = lock.active && now < lock.expiresAt;
	const bool fresh = !up || lock.key != e.key;
	lock.active = true;
	lock.on = e.on;
	lock.key = e.key;
	if (fresh) lock.shownAt = now;
	lock.expiresAt = now + alerts.times.quick;
	lock.revision = ++alerts.lastRevision;
	TakePlace(alerts, Alerts::AlertKind::LockKey);
	LetCoveredWait(alerts, now);
	return {.changed = true, .wake = up ? Wake::None : e.on ? Wake::Pop : Wake::Quiet};
}

// Headphones that connect are usually picked as the output as well. The connection's alert says it for both.
bool IsConnectionOf(const Alerts::StatusSnapshot& status, const winrt::guid& device) {
	return status.kind == Alerts::StatusKind::Bluetooth && device != winrt::guid{} && status.device == device;
}

Outcome Apply(AppState& app, Alerts::OutputChanged&& e, double now) {
	if (Paused(app, now)) return {};
	Alerts::State& alerts = app.alerts.Edit();
	Alerts::OutputSnapshot& output = alerts.output;
	if (output.active && output.name == e.name) return {};
	if (now < alerts.status.expiresAt && IsConnectionOf(alerts.status, e.device)) {
		if (!std::exchange(output.active, false)) return {};   // one for an earlier output is out of date
		LetCoveredWait(alerts, now);
		return {.changed = true};
	}
	output = {.active = true, .name = std::move(e.name), .device = e.device, .changedAt = now, .expiresAt = now + alerts.times.quick, .revision = ++alerts.lastRevision};
	TakePlace(alerts, Alerts::AlertKind::Output);
	LetCoveredWait(alerts, now);
	return {.changed = true, .wake = Wake::Pop};
}

Outcome Apply(AppState& app, Alerts::StatusRaised&& e, double now) {
	if (Paused(app, now)) {
		if (e.kind == Alerts::StatusKind::DoNotDisturb) app.alerts.Edit().dndUntold = e.on;
		return {};
	}
	if (e.kind == Alerts::StatusKind::DoNotDisturb && app.alerts->dndUntold) {
		app.alerts.Edit().dndUntold = false;
		if (!e.on) return {};   // nobody was told that it was on
	}
	Alerts::State& alerts = app.alerts.Edit();
	const bool same = alerts.status.active && now < alerts.status.expiresAt && IsMode(e.kind) && alerts.status.kind == e.kind;
	alerts.status = {.active = true, .kind = e.kind, .title = std::move(e.title), .detail = std::move(e.detail),
					 .changedAt = same ? alerts.status.changedAt : now, .expiresAt = now + alerts.times.quick,
					 .on = e.on, .device = e.device, .revision = ++alerts.lastRevision};
	// The output's alert came first: the connection takes its place, without another push.
	const bool takesOver = alerts.output.active && now < alerts.output.expiresAt && IsConnectionOf(alerts.status, alerts.output.device);
	if (takesOver) alerts.output.active = false;
	TakePlace(alerts, Alerts::AlertKind::Status);
	LetCoveredWait(alerts, now);
	return {.changed = true, .wake = same || takesOver ? Wake::None : IsMode(e.kind) && !e.on ? Wake::Quiet : Wake::Pop};
}

Outcome Apply(AppState& app, Alerts::BatteryAlertRaised&& e, double now) {
	if (Paused(app, now)) return {};
	Alerts::State& alerts = app.alerts.Edit();
	const bool low = IsLow(e.kind);
	alerts.lowBattery.reset();   // there is something newer to say about it
	if (alerts.held && low) {
		alerts.lowBattery = {.kind = e.kind, .title = std::move(e.title), .detail = std::move(e.detail), .percent = e.percent};
		return {.changed = true};
	}
	// Low power mode that comes on with a low battery changes the warning that is already up.
	const bool same = alerts.batteryAlert.active && now < alerts.batteryAlert.expiresAt && IsLow(alerts.batteryAlert.kind) && low;
	alerts.batteryAlert = {.active = true, .kind = e.kind, .title = std::move(e.title), .detail = std::move(e.detail),
						   .percent = e.percent, .changedAt = same ? alerts.batteryAlert.changedAt : now,
						   .expiresAt = now + (low ? alerts.times.toRead : alerts.times.quick), .revision = ++alerts.lastRevision};
	TakePlace(alerts, Alerts::AlertKind::Battery);
	LetCoveredWait(alerts, now);
	return {.changed = true, .wake = same ? Wake::None : Wake::Pop};
}

// Not shown late, once the app is gone.
Outcome Apply(AppState& app, Alerts::DoNotDisturbBlocked&& e, double) {
	const Alerts::StatusSnapshot& status = app.alerts->status;
	const bool still = status.revision == e.revision;
	if (!still && status.kind == Alerts::StatusKind::DoNotDisturb) return {};   // it changed again meanwhile
	Alerts::State& alerts = app.alerts.Edit();
	if (still) alerts.status.active = false;
	alerts.dndUntold = !e.seen;
	return {.changed = true};
}

Outcome Apply(AppState& app, Alerts::AlertTimesSet&& e, double) {
	if (app.alerts->times != e.times) app.alerts.Edit().times = e.times;
	return {};
}

Outcome Apply(AppState& app, Alerts::BatteryRead&& e, double now) {
	if (app.alerts->battery == e.battery) return {};
	Alerts::State& alerts = app.alerts.Edit();
	const Alerts::Battery before = std::exchange(alerts.battery, e.battery);
	// A warning, shown or waiting, says how things are now. It goes once plugged in, or with the energy saver off again.
	const auto over = [&](const Alerts::BatteryAlertSnapshot& low) {
		return (e.battery.plugged && !before.plugged) || (low.kind == Alerts::BatteryAlertKind::LowPower && !e.battery.saver);
	};
	const auto update = [&](Alerts::BatteryAlertSnapshot& low) {
		if (low.percent >= 0 && e.battery.percent >= 0) low.percent = e.battery.percent, low.title = Alerts::BatteryTitle(e.battery.percent);
	};
	if (auto& low = alerts.lowBattery) {
		if (over(*low)) low.reset();
		else update(*low);
	}
	if (Alerts::BatteryAlertSnapshot& up = alerts.batteryAlert; up.active) {
		const bool low = Alerts::IsLow(up.kind), unplugged = before.plugged && !e.battery.plugged;
		if (low ? over(up) : unplugged) PutAway(alerts, Alerts::AlertKind::Battery, now);
		else if (low) update(up);
	}
	return {.changed = true};
}

// Takes down the alerts whose time is up. True when one was.
bool ExpireAlerts(AppState& app, double now) {
	const auto over = [now](const auto& alert) { return alert.active && now >= alert.expiresAt; };
	const Alerts::State& up = *app.alerts;
	if (!over(up.notification) && !over(up.lockKey) && !over(up.output) && !over(up.status) && !over(up.batteryAlert)) return false;
	Alerts::State& alerts = app.alerts.Edit();
	if (alerts.yields && (over(alerts.notification) || over(alerts.status) || over(alerts.batteryAlert))) {
		if (over(alerts.notification)) alerts.notification = {};
		SetAside(alerts, now);
		alerts.held = !alerts.toasts.empty() || alerts.lowBattery;
		alerts.yields = false;
	}
	if (over(alerts.notification)) AdvanceToast(alerts, now);
	if (over(alerts.lockKey)) alerts.lockKey.active = false;
	if (over(alerts.output)) alerts.output.active = false;
	if (over(alerts.status)) alerts.status.active = false;
	if (over(alerts.batteryAlert)) alerts.batteryAlert.active = false;
	return true;
}

double NextAlertExpiry(const AppState& app) {
	const Alerts::State& up = *app.alerts;
	double next = kForever;
	const auto look = [&next](const auto& alert) { if (alert.active) next = std::min(next, alert.expiresAt); };
	look(up.notification), look(up.lockKey), look(up.output), look(up.status), look(up.batteryAlert);
	return next;
}

}
