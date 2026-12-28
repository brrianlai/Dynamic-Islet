namespace Alerts {

void ShowBatteryAlert(BatteryAlertKind kind, std::wstring title, std::wstring detail, int percent) {
    PostEvent(BatteryAlertRaised{kind, std::move(title), std::move(detail), percent});
}

void ShowLowBattery(int percent) {
    ShowBatteryAlert(BatteryAlertKind::BatteryLow, BatteryTitle(percent), L"Click for battery settings", percent);
}

// Low power mode is Windows' energy saver, or battery saver before that. `percent` -1: a PC without a battery.
void ShowLowPower(int percent) {
    if (percent < 0) ShowBatteryAlert(BatteryAlertKind::LowPower, L"Low power mode", L"On", percent);
    else ShowBatteryAlert(BatteryAlertKind::LowPower, BatteryTitle(percent), L"Low power mode on", percent);
}

// Its value is in SYSTEM_POWER_STATUS too.
constexpr GUID kBatterySaverStatus = {0xE00958C0, 0xC213, 0x4ACE, {0xAC, 0x77, 0xFE, 0xCC, 0xED, 0x2E, 0xEE, 0xA5}};
// The energy saver, also on PCs without a battery. From Windows 11 24H2 on: 0 off, 1 or 2 on.
constexpr GUID kEnergySaverStatus = {0x550E8400, 0xE29B, 0x41D4, {0xA7, 0x16, 0x44, 0x66, 0x55, 0x44, 0x00, 0x00}};

// Window thread: called on power notifications, and now and then while plugged in, as charging may stop without one.
// Windows has no general charge limit, but some laptops stop at about 80%, so "Charged" means the battery stopped
// charging while plugged in, not only that it reached 100%.
namespace BatteryWatch {
// -1: Windows hasn't said yet.
struct Known {
    int percent = -1, ac = -1, energySaver = -1, saver = -1;
    bool charging = false, lowShown = false, criticalShown = false, chargedShown = false;
    Battery said;
} known;
bool PluggedIn() { return known.ac == 1; }

// A power message that came with a value.
void Told(const POWERBROADCAST_SETTING& message) {
    DWORD value = 0;
    if (!IsEqualGUID(message.PowerSetting, kEnergySaverStatus) || message.DataLength < sizeof(value)) return;
    memcpy(&value, message.Data, sizeof(value));
    // The first word says how things are, not that something happened.
    if (std::exchange(known.energySaver, value != 0) < 0 && value) known.saver = 1;
}

void Look(const SYSTEM_POWER_STATUS& s, const Settings& settings) {
    const bool saver = known.energySaver > 0 || s.SystemStatusFlag == 1;
    const std::optional<Charge> charge = ChargeOf(s);
    const int pct = charge ? charge->percent : -1;
    const Battery is{pct, s.ACLineStatus == 1, saver};
    if (std::exchange(known.said, is) != is) PostEvent(BatteryRead{is});
    // On since before the island started: nothing new.
    if (std::exchange(known.saver, saver) == 0 && saver && settings.batteryAlerts) {
        ShowLowPower(pct);
        if (charge && pct <= 20) known.lowShown = true;
        if (charge && pct <= 10) known.criticalShown = true;
    }
    if (!charge) return;
    const int ac = s.ACLineStatus == 1 ? 1 : 0;
    const bool charging = charge->charging;
    const bool first = known.percent < 0;
    const int prevAc = known.ac;
    const bool prevCharging = known.charging;
    known.percent = pct;
    known.ac = ac;
    known.charging = charging;
    if (first) {
        known.chargedShown = ac && !charging;
        return;
    }
    if (!settings.batteryAlerts) return;
    const std::wstring pctText = std::format(L"{}%", pct);
    if (ac && prevAc == 0) {
        known.chargedShown = false;
        known.lowShown = known.criticalShown = false;
        if (pct >= 100) known.chargedShown = true;   // plugged in full: there is nothing to charge
        ShowBatteryAlert(known.chargedShown ? BatteryAlertKind::Charged : BatteryAlertKind::Charging, known.chargedShown ? L"Charged" : L"Charging", pctText, pct);
        return;
    }
    if (!ac) {
        known.chargedShown = false;
        if (pct > 25) known.lowShown = known.criticalShown = false;
        if (pct <= 10 && !known.criticalShown) {
            known.criticalShown = known.lowShown = true;
            saver ? ShowLowPower(pct) : ShowLowBattery(pct);
        } else if (pct <= 20 && !known.lowShown) {
            known.lowShown = true;
            saver ? ShowLowPower(pct) : ShowLowBattery(pct);
        }
        return;
    }
    if (!known.chargedShown && ((prevCharging && !charging && pct >= 50) || pct >= 100)) {
        known.chargedShown = true;
        ShowBatteryAlert(BatteryAlertKind::Charged, L"Charged", pctText, pct);
    }
}

void Check(const Settings& settings) {
    SYSTEM_POWER_STATUS s{};
    if (ReadPower(s)) Look(s, settings);
}
}

}
