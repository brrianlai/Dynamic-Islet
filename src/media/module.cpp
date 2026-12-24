// Music
//
// Blocklisted sources stay off the island entirely.
namespace Media {

bool HasPlayer(const AppState& state, const Settings& settings) {
    return settings.media && state.media->available && !MediaExpandBlocked(*state.media);
}
bool PlayerOnIsland(const AppState& state, const Settings& settings) {
    return HasPlayer(state, settings) && !g_ui.idleCollapsed;
}

const struct MediaActivity : ActivityProvider {
    MediaActivity() : ActivityProvider(IslandKind::Media, 20) {}
    bool Active(const AppState& state, const Settings& settings, double) const override { return PlayerOnIsland(state, settings); }
    D2D1_SIZE_F Size(const PillContext& c, bool beside) const override {
        constexpr float kHeight = 44.0f;
        // Paused for a while it is the clock strip, at that size, so it hands over to the clock in place.
        if (g_ui.idle) {
            return {c.renderer.idle_.Measure(c.state, c.settings, c.now).totalWidth, IdleStripLayout::kHeight};
        }
        if (beside) return {MediaPillLayout::kBaseWidth, kHeight};   // the cover and the waveform
        return {c.renderer.media_.PillWidth(c.state, c.settings, c.now), kHeight};
    }
    void Draw(const PillContext& c, D2D1_RECT_F rect) const override {
        c.renderer.DrawMusicIsland(c.state, rect, c.settings, c.now, c.beside);
    }
    bool HasTabs() const override { return true; }
    bool CrossFades() const override { return true; }
    bool HasWaveform() const override { return true; }
    bool OnClick(const AppState&, const Settings&, bool beside) const override {
        if (beside) OpenRelevantApp();
        return beside;   // the main pill has buttons
    }
    MenuItems Menu(const Settings&) const override { return MediaMenuItems(false); }
} g_mediaActivity;

const struct MediaTab : TabProvider {
    MediaTab() : TabProvider(Tab::Media, L"media") {}
    bool Enabled(const Settings&) const override { return g_store.tabs.mediaViewActive; }
    void Draw(const PillContext& c, D2D1_RECT_F rect) const override {
        if (c.player) c.renderer.media_.DrawPlayerCard(c.state, rect, c.settings, c.now, *c.player);
    }
    MenuItems Menu(const Settings&) const override { return MediaMenuItems(true); }
} g_mediaTab;


void Start() { Tasks::Run(MediaTask()); }

}  // namespace Media
