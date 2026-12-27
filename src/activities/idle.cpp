// What the island is when nothing else wants it.
const struct IdleActivity : ActivityProvider {
    IdleActivity() : ActivityProvider(IslandKind::Idle, 0, Place::Fallback) {}
    bool Active(const AppState&, const Settings&, double) const override { return true; }
    D2D1_SIZE_F Size(const PillContext& c, bool) const override {
        return {c.renderer.idle_.Measure(c.state, c.settings, c.now).totalWidth, IdleStripLayout::kHeight};
    }
    void Draw(const PillContext& c, D2D1_RECT_F rect) const override {
        c.renderer.DrawIdleDashboard(c.state, rect, c.settings, c.now);
    }
    bool HasTabs() const override { return true; }
    bool Pops(const AppState&) const override { return false; }
    bool CrossFades() const override { return true; }
    MenuItems Menu(const Settings& settings) const override {
        MenuItems items = ClockMenuItems(settings);
        if (settings.weather && settings.weatherInPill) {
            items.insert(items.begin(), {.label = L"Refresh weather", .run = Weather::Refresh});
            items.push_back(UnitsItem());
        }
        return items;
    }
} g_idleActivity;
