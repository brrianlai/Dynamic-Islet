// The Toggles tab.
namespace Devices {

const struct TogglesTab : TabProvider {
    TogglesTab() : TabProvider(Tab::Toggles, L"toggles") {}
    bool Enabled(const Settings& settings) const override { return settings.quickToggles; }
    void Draw(const PillContext& c, D2D1_RECT_F rect) const override {
        c.renderer.toggles_.Draw(c.state, rect, c.settings, c.now);
    }
    MenuItems Menu(const Settings&) const override {
        return {{.label = L"Output", .sub = SoundItems(false)}, {.label = L"Microphone", .sub = SoundItems(true)}};
    }
} g_togglesTab;

}  // namespace Devices
