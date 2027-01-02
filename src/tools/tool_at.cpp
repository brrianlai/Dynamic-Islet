// Which tool the pointer is on, by what is on the screen: for clicks, hovering, and the right-click menu alike.
namespace Tools {

struct ToolHere {
	enum class What { None, Alert, Timer, Stopwatch, Reminder, Reminders };   // Reminders: their page, or the card that leads there
	What what = What::None;
	int64_t item = 0;   // the ID of the alert or the reminder
};

// `hit`: what HitAt says there is. A page's own tool is anywhere on that page, and on the card that leads there.
ToolHere ToolAt(const HitRegion& hit, int x) {
	using enum ToolHere::What;
	const ShownPill pill = g_onIsland.PillAt(static_cast<float>(x));
	if (pill.kind == IslandKind::ToolAlert) {
		const State& tools = Latest();
		const bool still = !tools.alerts.empty() && tools.alertShownAt == pill.item;   // else the next one isn't on the screen yet
		return still ? ToolHere{Alert, tools.alerts.front().id} : ToolHere{};
	}
	if (pill.kind == IslandKind::ToolLive) {
		return {pill.live == LiveTool::Timer ? Timer : pill.live == LiveTool::Stopwatch ? Stopwatch : None};
	}
	const auto& page = g_store.hits.page;
	if (!page) return {};
	const int id = hit.kind == HitKind::Tool ? hit.index : 0;
	if (ToolHit::IsReminder(id)) return {Reminder, hit.item};   // the calendar has them too
	if (page->tab != Tab::Control) return {};
	switch (page->toolPage) {
		case ToolPage::kTimer: return {Timer};
		case ToolPage::kStopwatch: return {Stopwatch};
		case ToolPage::kReminders: return {Reminders};
		case ToolPage::kGrid: break;
		default: return {};
	}
	switch (id) {
		case ToolHit::kTimer: case ToolHit::kTimerStart: return {Timer};
		case ToolHit::kStopwatch: case ToolHit::kSwStart: return {Stopwatch};
		case ToolHit::kReminders: case ToolHit::kReminderNew: return {Reminders};
		default: return {};
	}
}

}
