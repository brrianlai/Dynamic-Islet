namespace System {

// Whether there is a battery is known before the first numbers, so its place is there from the start.
std::optional<Readings> BeforeTheFirst(const AppState& state) {
	if (state.system->valid || state.system->battery >= 0 || state.alerts->battery.percent < 0) return {};
	Readings waiting = *state.system;
	waiting.battery = state.alerts->battery.percent;
	return waiting;
}

std::vector<int> StatsNow() {
	const auto state = CurrentState();
	const std::optional<Readings> waiting = BeforeTheFirst(*state);
	return StatsThere(waiting ? *waiting : *state->system);
}

void Click(int hit) {
	const std::vector<int> views = ViewsOf(PagesShown(CurrentSettings()->systemPages, StatsNow()));
	auto& choosing = g_store.tabs.choosing;
	if (hit == PageHit::kChoose) {
		choosing = !choosing;
	} else if (hit == PageHit::kPrevious || hit == PageHit::kNext) {
		std::vector<int> stats = views;   // the arrow back leads to all of them
		std::erase(stats, static_cast<int>(Page::Overview));
		shown = PageBeside(stats, ShownView(views), hit == PageHit::kNext ? 1 : -1);
	} else if (hit < PageHit::kChoose && !(std::exchange(choosing, false) && hit == kBack)) {   // from the grid, back only closes that
		shown = static_cast<int>(PageForHit(hit));
	}
}

const struct SystemTab : TabProvider {
	SystemTab() : TabProvider(Tab::System, L"system") {}
	bool Enabled(const Settings& settings) const override { return settings.systemTab; }
	MenuItems Menu(const Settings& settings) const override {
		return {ShowPagesItem(kSystemPages, settings, StatsNow())};
	}
	bool CanGoBack() const override {
		const std::vector<int> views = ViewsOf(PagesShown(CurrentSettings()->systemPages, StatsNow()));
		return ShownView(views) != 0 && views.size() > 1;
	}
	bool HasPageGrid() const override { return CanGoBack(); }
	void GoBack() const override { shown = 0; }
	void Draw(const PillContext& c, D2D1_RECT_F rect) const override {
		const std::optional<Readings> waiting = BeforeTheFirst(c.state);
		c.renderer.system_.Draw(waiting ? *waiting : *c.state.system, rect, c.settings, c.now);
	}
} g_systemTab;

}
