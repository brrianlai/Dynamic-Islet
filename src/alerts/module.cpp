// Passing alerts
//
// Each one checks its own setting here. While something is typed on the island, none of them shows, so the form stays
// where it is. Notifications and a low battery wait while the island is open (AlertsHeld); the others are dropped.
namespace Alerts {

class PassingAlert : public ActivityProvider {
   public:
    using ActivityProvider::ActivityProvider;
    bool Active(const AppState& state, const Settings& settings, double now) const final {
        return !IslandKeys::active && (Pressing(state) || !BehindFullScreen()) && Showing(state, settings, now);
    }
    bool OverFullScreen(const Settings& settings) const override { return settings.alertsInFullscreen; }
    // Worth coming up for over a full-screen app. The others don't even replace one that is.
    virtual bool Pressing(const AppState&) const { return false; }
    bool Passing() const override { return true; }
    virtual bool Showing(const AppState& state, const Settings& settings, double now) const = 0;

   protected:
    // For what only confirms something that was just done: it doesn't replace an open island, and pointing at it opens
    // the island at once.
    static bool InTheWay() { return g_store.view.open || g_store.view.opening; }
    template <typename Alert>
    static bool Up(const Alert& alert, double now) { return alert.active && now < alert.expiresAt; }
};

const struct LockKeyActivity : PassingAlert {
    LockKeyActivity() : PassingAlert(IslandKind::LockKey, 70) {}
    bool Showing(const AppState& state, const Settings& settings, double now) const override {
        const bool wanted = state.alerts->lockKey.key == LockKey::Caps ? settings.capsLock : settings.numLock;
        return wanted && !InTheWay() && Up(state.alerts->lockKey, now);
    }
    D2D1_SIZE_F Size(const PillContext&, bool) const override { return {180.0f, kPillHeight}; }
    void Draw(const PillContext& c, D2D1_RECT_F rect) const override { c.renderer.alerts_.DrawLockKey(c.state, rect); }
    double Item(const AppState& state) const override { return static_cast<double>(state.alerts->lockKey.key); }
    bool Pops(const AppState& state) const override { return state.alerts->lockKey.on; }   // only when it turns on
    bool MadeWay(const AppState& state, double now) const override { return InTheWay() && Up(state.alerts->lockKey, now); }
} g_lockKeyActivity;

const struct OutputActivity : PassingAlert {
    OutputActivity() : PassingAlert(IslandKind::Output, 60) {}
    bool Showing(const AppState& state, const Settings& settings, double now) const override {
        return settings.outputPill && !InTheWay() && Up(state.alerts->output, now);
    }
    D2D1_SIZE_F Size(const PillContext& c, bool) const override { return {IslandUI::PillWidthFor(c.renderer.IslandUiFor(c.settings, 1.0f), c.state.alerts->output.name), kPillHeight}; }
    void Draw(const PillContext& c, D2D1_RECT_F rect) const override { c.renderer.alerts_.DrawOutputPill(c.state, rect); }
    double Item(const AppState& state) const override { return state.alerts->output.changedAt; }
    bool MadeWay(const AppState& state, double now) const override { return InTheWay() && Up(state.alerts->output, now); }
} g_outputActivity;

const struct StatusActivity : PassingAlert {
    StatusActivity() : PassingAlert(IslandKind::Status, 50) {}
    bool Showing(const AppState& state, const Settings& settings, double now) const override {
        const StatusSnapshot& status = state.alerts->status;
        return Wanted(status.kind, settings) && !WindowsOwn(status) && !InTheWay() && Up(status, now);
    }
    // Windows turns Do Not Disturb on for a full-screen app, which is no news on an island brought up over it either.
    static bool WindowsOwn(const StatusSnapshot& status) {
        return status.kind == StatusKind::DoNotDisturb && status.on && g_store.view.isFullscreen;
    }
    static bool Wanted(StatusKind kind, const Settings& settings) {
        switch (kind) {
            case StatusKind::Bluetooth: return settings.bluetoothAlerts;
            case StatusKind::Usb: return settings.usbAlerts;
            case StatusKind::DoNotDisturb: return settings.dndAlerts;
            case StatusKind::Airplane: return settings.airplaneAlerts;
        }
        return false;
    }
    D2D1_SIZE_F Size(const PillContext& c, bool) const override {
        if (IsMode(c.state.alerts->status.kind)) return {210.0f, kPillHeight};
        return {IslandUI::PillWidthFor(c.renderer.IslandUiFor(c.settings, 1.0f), c.state.alerts->status.detail), kPillHeight};
    }
    void Draw(const PillContext& c, D2D1_RECT_F rect) const override { c.renderer.alerts_.DrawStatusPill(c.state, rect); }
    double Item(const AppState& state) const override { return state.alerts->status.changedAt; }
    bool Pops(const AppState& state) const override { return !IsMode(state.alerts->status.kind) || state.alerts->status.on; }
    bool MadeWay(const AppState& state, double now) const override { return InTheWay() && Up(state.alerts->status, now); }
} g_statusActivity;

const struct BatteryActivity : PassingAlert {
    BatteryActivity() : PassingAlert(IslandKind::Battery, 50) {}
    bool Pressing(const AppState&) const override { return true; }
    bool Showing(const AppState& state, const Settings& settings, double now) const override {
        const BatteryAlertSnapshot& battery = state.alerts->batteryAlert;
        return settings.batteryAlerts && (IsLow(battery.kind) || !InTheWay()) && Up(battery, now);
    }
    D2D1_SIZE_F Size(const PillContext& c, bool) const override {
        return IsLow(c.state.alerts->batteryAlert.kind) ? D2D1::SizeF(330.0f, 80.0f) : D2D1::SizeF(250.0f, kPillHeight);
    }
    void Draw(const PillContext& c, D2D1_RECT_F rect) const override { c.renderer.batteryAlert_.Draw(c.state, rect); }
    double Item(const AppState& state) const override { return state.alerts->batteryAlert.changedAt; }
    bool MadeWay(const AppState& state, double now) const override {
        return InTheWay() && !IsLow(state.alerts->batteryAlert.kind) && Up(state.alerts->batteryAlert, now);
    }
    bool Clickable(const AppState& state) const override { return IsLow(state.alerts->batteryAlert.kind); }
    // Opens Windows' settings for the battery. The energy saver on a PC without a battery is under power settings.
    bool OnClick(const AppState& state, const Settings& settings, bool beside) const override {
        if (beside || !Clickable(state)) return PassingAlert::OnClick(state, settings, beside);
        const wchar_t* page = state.alerts->batteryAlert.percent < 0 ? L"ms-settings:powersleep" : L"ms-settings:batterysaver";
        g_slowWork.Post([page] { ShellExecuteW(nullptr, L"open", page, nullptr, nullptr, SW_SHOWNORMAL); });
        g_store.view.clickExpanded = false;
        return true;
    }
} g_batteryActivity;

const struct NotificationActivity : PassingAlert {
    NotificationActivity() : PassingAlert(IslandKind::Notification, 40) {}
    bool Showing(const AppState& state, const Settings& settings, double now) const override {
        return settings.notificationBanners && Up(state.alerts->notification, now);
    }
    D2D1_SIZE_F Size(const PillContext&, bool) const override { return {360.0f, 58.0f}; }
    void Draw(const PillContext& c, D2D1_RECT_F rect) const override { c.renderer.alerts_.DrawNotification(c.state, rect); }
    double Item(const AppState& state) const override { return state.alerts->notification.shownAt; }
    bool Clickable(const AppState&) const override { return true; }
    // A click opens the sender.
    bool OnClick(const AppState& state, const Settings&, bool beside) const override {
        if (beside) return false;
        const NotificationSnapshot& from = state.alerts->notification;
        // Not on g_slowWork: another program that doesn't answer would hold it up.
        Tasks::Run([](std::wstring id, std::wstring app) -> Task<> {
            OpenNotificationApp(id, app);
            co_return;
        }(from.aumid, from.app));
        Send(AlertDismissed{AlertKind::Notification, from.revision});
        g_store.view.clickExpanded = false;
        return true;
    }
} g_notificationActivity;

}
