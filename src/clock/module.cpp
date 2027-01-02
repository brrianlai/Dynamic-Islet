// The Clock and Calendar tabs. They show the time as it is, and keep only the month that was gone to.
namespace Clock {

// An arrow of the calendar, or the month's name.
void Click(int hit) {
	constexpr int kMost = 12 * 100;
	g_monthsAway = hit == PageHit::kChoose ? 0 : std::clamp(g_monthsAway + (hit == PageHit::kNext ? 1 : -1), -kMost, kMost);
}

const struct ClockTab : TabProvider {
	ClockTab() : TabProvider(Tab::Clock, L"clock") {}
	void Draw(const PillContext& c, D2D1_RECT_F rect) const override {
		c.renderer.clock_.Draw(rect, c.settings, LocalTimeNow());
	}
	MenuItems Menu(const Settings& settings) const override { return ClockMenuItems(settings); }
} g_clockTab;

const struct CalendarTab : TabProvider {
	CalendarTab() : TabProvider(Tab::Calendar, L"calendar") {}
	void Draw(const PillContext& c, D2D1_RECT_F rect) const override {
		const float room = c.renderer.tools_.reminders_.DrawUpcoming(*c.state.tools, rect, c.settings, c.now);
		c.renderer.calendar_.Draw(rect, c.settings, LocalTimeNow(), room);
	}
} g_calendarTab;

}
