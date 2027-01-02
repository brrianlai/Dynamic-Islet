// The main pill, then what sits beside it. Never empty.
std::vector<IslandKind> ChooseActivities(const AppState& state, const Settings& settings, double now) {
	std::vector<IslandKind> chosen;
	bool passing = false;
	for (Place place : {Place::Main, Place::Fallback, Place::Beside}) {
		if (place == Place::Fallback && !chosen.empty()) continue;
		for (const ActivityProvider* a : ActivityProviders()) {
			if (a->place != place || (passing && a->Passing()) || !a->Active(state, settings, now)) continue;
			passing |= a->Passing();
			chosen.push_back(a->kind);
		}
	}
	// An alert only replaces the music. What was beside the music stays.
	if (!chosen.empty() && !ProviderFor(chosen.front()).HasTabs()) {
		std::ranges::stable_partition(chosen, [](IslandKind kind) { return !ProviderFor(kind).HasTabs(); });
	}
	return chosen;
}

// Closed, or open onto the tabs.
Activity ActivityForKind(IslandKind kind, const PillContext& c, bool beside = false, bool open = false) {
	const ActivityProvider& provider = ProviderFor(kind);
	const D2D1_SIZE_F size = open && provider.HasTabs()
								 ? D2D1::SizeF(MediaLayout::kExpandedWidth, MediaLayout::kExpandedHeight)
								 : provider.Size(c, beside);
	return {.kind = kind, .width = size.width * SizeScale(c.settings), .height = size.height * SizeScale(c.settings)};
}

std::optional<Alerts::AlertDismissed> AlertToDismiss(IslandKind kind, const AppState& state) {
	using Alerts::AlertDismissed;
	using Alerts::AlertKind;
	const Alerts::State& alerts = *state.alerts;
	switch (kind) {
		case IslandKind::Notification: return AlertDismissed{AlertKind::Notification, alerts.notification.revision};
		case IslandKind::LockKey: return AlertDismissed{AlertKind::LockKey, alerts.lockKey.revision};
		case IslandKind::Output: return AlertDismissed{AlertKind::Output, alerts.output.revision};
		case IslandKind::Battery: return AlertDismissed{AlertKind::Battery, alerts.batteryAlert.revision};
		case IslandKind::Status: return AlertDismissed{AlertKind::Status, alerts.status.revision};
		default: return {};
	}
}

// What the island shows, as of the last frame on the screen. Clicks, the cursor and the menus go by this, not by newer
// state. The renderer publishes it with the click areas. Window thread only.
struct ShownPill {
	IslandKind kind = IslandKind::Idle;
	double item = 0.0;   // which of its alerts it is (ActivityProvider::Item)
	std::optional<Alerts::AlertDismissed> alert;
	Tools::LiveTool live = Tools::LiveTool::None;   // on the timer's and stopwatch's pill
	bool operator==(const ShownPill&) const = default;
};
struct OnIsland {
	std::vector<IslandKind> kinds{IslandKind::Idle};   // the main pill, then what sits beside it. Never empty
	double item = 0.0;                                 // of the main one
	float split = 0.0f;                                // the client x between the two, 0 while there is only one
	std::optional<Alerts::AlertDismissed> alert;
	Tools::LiveTool live = Tools::LiveTool::None;      // of the one beside it
	bool IsBeside(float x) const { return kinds.size() > 1 && split > 0.0f && x > split; }
	ShownPill PillAt(float x) const { return IsBeside(x) ? ShownPill{.kind = kinds[1], .live = live} : ShownPill{.kind = kinds[0], .item = item, .alert = alert}; }
	const ActivityProvider& At(float x) const { return ProviderFor(PillAt(x).kind); }
	bool Covered() const { return !ProviderFor(kinds.front()).HasTabs(); }   // by an alert that hides the pages
} g_onIsland;
