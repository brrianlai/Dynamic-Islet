namespace Weather {

std::atomic<unsigned> revision{0};
Signal wake;   // the settings changed, or the PC woke up
Signal inSight;
std::atomic<bool> awake{true};   // just started, or back from sleep

Task<> Follow() {
	constexpr int kRefreshMs = 15 * 60 * 1000;
	if (co_await Pause(3000)) co_return;   // let startup finish first
	size_t failures = 0;
	bool soon = false;
	while (!Tasks::Stopping()) {
		wake.Clear();   // whatever it was for, this reads it
		if (awake.exchange(false)) soon = true, failures = 0;
		const unsigned asked = revision;   // before the settings: a change in between makes this answer an old one
		const auto settings = CurrentSettings();
		int wait = Signal::kForGood;   // turned off: until the settings change
		if (settings->weather) {
			PostEvent(Asked{asked});
			Answer fresh = co_await Fetch(*settings, CurrentState()->weather->utcOffsetMin);
			const bool ok = fresh.has_value();
			if (ok) PostEvent(Fetched{asked, std::move(*fresh)});
			else PostEvent(Failed{asked, fresh.error() == NoWeather::UnknownPlace});
			if (asked != revision) continue;
			wait = ok ? kRefreshMs : RetryMs(failures, soon);
			failures = ok ? 0 : failures + 1;
			soon = soon && !ok;
		}
		if (co_await wake.Wait(wait)) failures = 0;
		while (UpdatesCanWait() && !Tasks::Stopping()) co_await inSight.Wait();   // new weather can wait until it is seen
	}
}

void Start() { Tasks::Run(Follow()); }

void SettingsChanged() {
	PostEvent(Reset{++revision});
	wake.Set();
}

void Refresh() { wake.Set(); }
void Click(int hit) {
	const auto settings = CurrentSettings();
	switch (hit) {
		case PageHit::kChoose: g_store.tabs.choosing = !g_store.tabs.choosing; return;
		case PageHit::kPrevious: mode = PageBeside(settings->weatherPages, ShownMode(*settings), -1); return;
		case PageHit::kNext: mode = PageBeside(settings->weatherPages, ShownMode(*settings), 1); return;
		case PageHit::kHourly: threeDays = false; return;
		case PageHit::kThreeDays: threeDays = true; return;
		case PageHit::kReload: reloading = true; return Refresh();
	}
	if (hit < 0 || hit >= kModes) return;   // a place on the graph is only pointed at
	mode = hit;
	g_store.tabs.choosing = false;
}
void InSight() { inSight.Set(); }

void Woke() {
	awake = true;
	PostEvent(Awake{});
	wake.Set();
}

const struct WeatherTab : TabProvider {
	WeatherTab() : TabProvider(Tab::Weather, L"weather") {}
	bool Enabled(const Settings& settings) const override { return settings.weather; }
	MenuItems Menu(const Settings& settings) const override {
		static const std::vector<int> all = PagesIn(L"", kModeNames);
		return {{.label = L"Refresh", .icon = FluentGlyphs::kReset, .run = Refresh}, MenuLine(), UnitsItem(settings), ShowPagesItem(kWeatherPages, settings, all)};
	}
	bool HasPageGrid() const override { return HasReading(*CurrentState()->weather, NowSeconds()) && CurrentSettings()->weatherPages.size() > 1; }
	void Draw(const PillContext& c, D2D1_RECT_F rect) const override {
		c.renderer.weather_.Draw(c.state, rect, c.settings, c.now);
	}
} g_tab;

}
