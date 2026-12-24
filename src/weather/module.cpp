// The weather module: its task and its tab.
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
            std::optional<Snapshot> fresh = co_await Fetch(*settings, CurrentState()->weather->utcOffsetMin);
            const bool ok = fresh.has_value();
            if (ok) PostEvent(Fetched{asked, std::move(*fresh)});
            else PostEvent(Failed{asked});
            if (asked != revision) continue;
            wait = ok ? kRefreshMs : RetryMs(failures, soon);
            failures = ok ? 0 : failures + 1;
            soon = soon && !ok;
        }
        if (co_await wake.Wait(wait)) failures = 0;
        while (BehindFullScreen() && !Tasks::Stopping()) co_await inSight.Wait();   // new weather can wait until it is seen
    }
}

void Start() { Tasks::Run(Follow()); }

void SettingsChanged() {
    PostEvent(Reset{++revision});
    wake.Set();
}

void Refresh() { wake.Set(); }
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
        MenuItems items;
        if (settings.weatherTabs.size() > 1) {
            for (const int i : settings.weatherTabs) {
                items.push_back({.label = kModeNames[i].label, .run = [i] { mode = i; }, .checked = ShownMode(settings) == i});
            }
            items.push_back(MenuLine());
        }
        items.push_back({.label = L"Refresh", .run = Refresh});
        return items;
    }
    void Draw(const PillContext& c, D2D1_RECT_F rect) const override {
        c.renderer.weather_.Draw(c.state, rect, c.settings, c.now, 1.0f);
    }
} g_tab;

}  // namespace Weather
