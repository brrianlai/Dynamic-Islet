// The Clock and Calendar tabs. They have no state: they show the time as it is.
namespace Clock {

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

}  // namespace Clock
