namespace System {

// Whether there is a battery is known before the first numbers, so its place is there from the start.
std::optional<Readings> BeforeTheFirst(const AppState& state) {
    if (state.system->valid || state.system->battery >= 0 || state.alerts->battery.percent < 0) return {};
    Readings waiting = *state.system;
    waiting.battery = state.alerts->battery.percent;
    return waiting;
}

const struct SystemTab : TabProvider {
    SystemTab() : TabProvider(Tab::System, L"system") {}
    bool Enabled(const Settings& settings) const override { return settings.systemTab; }
    MenuItems Menu(const Settings&) const override {
        static constexpr const wchar_t* kNames[] = {L"All", L"Processor", L"Graphics", L"Memory", L"Disk", L"Network", L"Battery"};
        MenuItems items;
        const auto state = CurrentState();
        const std::optional<Readings> waiting = BeforeTheFirst(*state);
        for (int i = 0; i <= StatCount(waiting ? *waiting : *state->system); ++i) items.push_back({.label = kNames[i], .run = [i] { shown = i; }, .checked = shown == i});
        return items;
    }
    bool CanGoBack() const override { return shown != 0; }
    void GoBack() const override { shown = 0; }
    void Draw(const PillContext& c, D2D1_RECT_F rect) const override {
        const std::optional<Readings> waiting = BeforeTheFirst(c.state);
        c.renderer.system_.Draw(waiting ? *waiting : *c.state.system, rect, c.settings, c.now);
    }
} g_systemTab;

}
