// Passing alerts
//
// Each one checks its own setting here; that is what keeps it off the island. While something is typed on the
// island, none of them shows, so the form stays where it is. Notifications and a low battery wait for as long as the
// island is open (AlertsHeld); the others only tell of something that has just happened, and pass.
namespace Alerts {

class PassingAlert : public ActivityProvider {
   public:
    using ActivityProvider::ActivityProvider;
    bool Active(const AppState& state, const Settings& settings, double now) const final {
        return !IslandKeys::active && (Pressing(state) || !BehindFullScreen()) && Showing(state, settings, now);
    }
    bool OverFullScreen(const Settings& settings) const override { return settings.alertsInFullscreen; }
    // Worth coming up for over a full-screen app. The others don't even take the place of one that is.
    virtual bool Pressing(const AppState&) const { return false; }
    bool Passing() const override { return true; }
    virtual bool Showing(const AppState& state, const Settings& settings, double now) const = 0;

   protected:
    // For what only confirms something that was just done. An open island isn't taken away for that, and the pointer on the
    // alert opens it at once.
    static bool InTheWay() { return g_store.view.open || g_store.view.opening; }
    template <typename Alert>
    static bool Up(const Alert& alert, double now) { return alert.active && now < alert.expiresAt; }
};

const struct CapsLockActivity : PassingAlert {
    CapsLockActivity() : PassingAlert(IslandKind::CapsLock, 70) {}
    bool Showing(const AppState& state, const Settings& settings, double now) const override {
        return settings.capsLock && !InTheWay() && Up(state.alerts->capsLock, now);
    }
    D2D1_SIZE_F Size(const PillContext&, bool) const override { return {180.0f, kPillHeight}; }
    void Draw(const PillContext& c, D2D1_RECT_F rect) const override { c.renderer.alerts_.DrawCapsLock(c.state, rect); }
    bool Pops(const AppState& state) const override { return state.alerts->capsLock.capsOn; }   // only when it turns on
    bool MadeWay(const AppState& state, double now) const override { return InTheWay() && Up(state.alerts->capsLock, now); }
    void Dismiss() const override { Send(QuickDismissed{.capsLock = true}); }
} g_capsLockActivity;

const struct OutputActivity : PassingAlert {
    OutputActivity() : PassingAlert(IslandKind::Output, 60) {}
    bool Showing(const AppState& state, const Settings& settings, double now) const override {
        return settings.outputPill && !InTheWay() && Up(state.alerts->output, now);
    }
    D2D1_SIZE_F Size(const PillContext& c, bool) const override { return {IslandUI::PillWidthFor(c.renderer.IslandUiFor(c.settings, 1.0f), c.state.alerts->output.name), kPillHeight}; }
    void Draw(const PillContext& c, D2D1_RECT_F rect) const override { c.renderer.alerts_.DrawOutputPill(c.state, rect); }
    double Item(const AppState& state) const override { return state.alerts->output.changedAt; }
    bool MadeWay(const AppState& state, double now) const override { return InTheWay() && Up(state.alerts->output, now); }
    void Dismiss() const override { Send(QuickDismissed{.output = true}); }
} g_outputActivity;

// Battery, Bluetooth, USB, Do Not Disturb and airplane mode.
const struct StatusActivity : PassingAlert {
    StatusActivity() : PassingAlert(IslandKind::Status, 50) {}
    static StatusKind Kind(const AppState& state) { return state.alerts->status.kind; }
    bool Pressing(const AppState& state) const override { return IsBattery(Kind(state)); }
    static bool Wanted(StatusKind kind, const Settings& settings) {
        switch (kind) {
            case StatusKind::Bluetooth: return settings.bluetoothAlerts;
            case StatusKind::Usb: return settings.usbAlerts;
            case StatusKind::DoNotDisturb: return settings.dndAlerts;
            case StatusKind::Airplane: return settings.airplaneAlerts;
            default: return settings.batteryAlerts;
        }
    }
    bool Showing(const AppState& state, const Settings& settings, double now) const override {
        const StatusKind kind = Kind(state);
        return Wanted(kind, settings) && (IsLow(kind) || !InTheWay()) && Up(state.alerts->status, now);
    }
    D2D1_SIZE_F Size(const PillContext& c, bool) const override {
        if (IsLow(Kind(c.state))) return {330.0f, 80.0f};
        if (IsMode(Kind(c.state))) return {210.0f, kPillHeight};
        return {IsDevice(Kind(c.state)) ? IslandUI::PillWidthFor(c.renderer.IslandUiFor(c.settings, 1.0f), c.state.alerts->status.detail) : 250.0f, kPillHeight};
    }
    void Draw(const PillContext& c, D2D1_RECT_F rect) const override {
        c.renderer.alerts_.DrawStatusPill(c.state, rect);
    }
    double Item(const AppState& state) const override { return state.alerts->status.changedAt; }
    bool Pops(const AppState& state) const override { return !IsMode(Kind(state)) || state.alerts->status.on; }   // a mode only when it turns on
    bool MadeWay(const AppState& state, double now) const override { return InTheWay() && !IsLow(Kind(state)) && Up(state.alerts->status, now); }
    void Dismiss() const override { Send(QuickDismissed{.status = true}); }
    bool Clickable(const AppState& state) const override { return IsLow(Kind(state)); }
    // To Windows' settings for the battery and the energy saver. Without a battery, that one is among those for power.
    bool OnClick(const AppState& state, const Settings& settings, bool beside) const override {
        if (beside || !Clickable(state)) return PassingAlert::OnClick(state, settings, beside);
        const wchar_t* page = state.alerts->status.percent < 0 ? L"ms-settings:powersleep" : L"ms-settings:batterysaver";
        g_slowWork.Post([page] { ShellExecuteW(nullptr, L"open", page, nullptr, nullptr, SW_SHOWNORMAL); });
        g_store.view.clickExpanded = false;
        return true;
    }
} g_statusActivity;

const struct NotificationActivity : PassingAlert {
    NotificationActivity() : PassingAlert(IslandKind::Notification, 40) {}
    bool Showing(const AppState& state, const Settings& settings, double now) const override {
        return settings.notificationBanners && Up(state.alerts->notification, now);
    }
    D2D1_SIZE_F Size(const PillContext&, bool) const override { return {360.0f, 58.0f}; }
    void Draw(const PillContext& c, D2D1_RECT_F rect) const override { c.renderer.alerts_.DrawNotification(c.state, rect); }
    double Item(const AppState& state) const override { return state.alerts->notification.shownAt; }
    void Dismiss() const override { Send(NotificationDismissed{}); }
    bool Clickable(const AppState&) const override { return true; }
    // A click opens the sender, like a banner tap.
    bool OnClick(const AppState& state, const Settings&, bool beside) const override {
        if (beside) return false;
        const NotificationSnapshot& from = state.alerts->notification;
        // Not on g_slowWork: another program that doesn't answer would hold it up, with the notification gone already.
        Tasks::Run([](std::wstring id, std::wstring app) -> Task<> {
            OpenNotificationApp(id, app);
            co_return;
        }(from.aumid, from.app));
        Send(NotificationDismissed{});
        g_store.view.clickExpanded = false;
        return true;
    }
} g_notificationActivity;

}  // namespace Alerts
