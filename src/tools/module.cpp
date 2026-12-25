// The control center tab, and the timer, stopwatch and reminders on the closed island.
// A reminder that is due or a timer that finished. It comes before everything else: it waits for an answer.
namespace Tools {

const struct ToolAlertActivity : ActivityProvider {
    ToolAlertActivity() : ActivityProvider(IslandKind::ToolAlert, 80) {}
    bool Active(const AppState& state, const Settings&, double) const override { return !state.tools->alerts.empty(); }
    D2D1_SIZE_F Size(const PillContext&, bool) const override { return {380.0f, 64.0f}; }
    void Draw(const PillContext& c, D2D1_RECT_F rect) const override { c.renderer.tools_.live_.DrawToolAlert(*c.state.tools, rect, c.now); }
    double Item(const AppState& state) const override { return state.tools->alertShownAt; }
    bool OverFullScreen(const Settings& settings) const override { return settings.alertsInFullscreen; }
} g_toolAlertActivity;

// Seconds until the time on the small pill reads differently; never while it is paused.
double ToNextToolSecond(const State& tools) {
    const auto now = ToolClock::now();
    const bool timer = LiveToolNow(tools) == LiveTool::Timer;
    if (timer ? tools.timer.phase != TimerState::Phase::Running : !tools.stopwatch.running) return kForever;
    // Hundredths, at 30 pictures a second: they go by too fast for more to show.
    if (!timer && tools.stopwatch.Elapsed(now) < std::chrono::hours(1)) return 1.0 / 30.0;
    const int64_t ms = (timer ? tools.timer.Remaining(now) : tools.stopwatch.Elapsed(now)).count() % 1000;
    return ((timer ? ms : 1000 - ms) + 1) / 1000.0;
}

// A running timer or stopwatch. Music keeps the main pill; the timer wins over the stopwatch.
const struct ToolLiveActivity : ActivityProvider {
    ToolLiveActivity() : ActivityProvider(IslandKind::ToolLive, 10, Place::Beside) {}
    bool Active(const AppState& state, const Settings&, double) const override {
        return LiveToolNow(*state.tools) != LiveTool::None;
    }
    D2D1_SIZE_F Size(const PillContext&, bool) const override { return {104.0f, IdleStripLayout::kHeight}; }
    void Draw(const PillContext& c, D2D1_RECT_F rect) const override {
        DrawAgainAt(c.now + ToNextToolSecond(*c.state.tools));
        c.renderer.tools_.live_.DrawLiveBubble(*c.state.tools, rect, SmoothStep01((c.renderer.sidePresent_ - 0.45f) / 0.5f));
    }
    // Resting on it, or a click, opens the island on its page.
    void OnPointedAt(const Settings& settings) const override { ShowLiveTool(settings); }
    bool OnClick(const AppState&, const Settings& settings, bool beside) const override {
        if (beside) ShowLiveTool(settings);
        return false;
    }
} g_toolLiveActivity;

const struct ControlTab : TabProvider {
    ControlTab() : TabProvider(Tab::Control, L"control") {}
    bool Enabled(const Settings& settings) const override { return settings.controlCenter; }
    void Draw(const PillContext& c, D2D1_RECT_F rect) const override {
        c.renderer.tools_.DrawControlCenter(c.state, rect, c.settings, c.now);
    }
    bool HidesDots() const override { return g_ui.page != ToolPage::kGrid; }
} g_controlTab;

}  // namespace Tools
