// @testing
// A battery that isn't there, to try out on a PC without one what a laptop shows. It gains or loses 1% every few seconds.
class PretendBattery {
   public:
    static constexpr double kEach = 3.0;
    struct Wish {
        bool on = false, charging = false, saver = false;
        int percent = 0;   // 0: stays as it is
    };
    void Set(const Wish& wish, double now) {
        std::lock_guard lock(m_);
        from_ = wish.percent ? wish.percent : wish_.on ? LevelAt(now) : 64;
        since_ = now;
        wish_ = wish;
    }
    Wish Now(double now) const {
        std::lock_guard lock(m_);
        Wish wish = wish_;
        wish.percent = wish.on ? LevelAt(now) : 0;
        return wish;
    }
    bool Read(SYSTEM_POWER_STATUS& s, double now) const {
        const Wish wish = Now(now);
        if (!wish.on) return false;
        s = {.ACLineStatus = wish.charging,
             .BatteryFlag = static_cast<BYTE>(wish.charging && wish.percent < 100 ? 8 : 0),
             .BatteryLifePercent = static_cast<BYTE>(wish.percent),
             .SystemStatusFlag = wish.saver,
             .BatteryLifeTime = wish.charging ? static_cast<DWORD>(-1) : static_cast<DWORD>(wish.percent * 150),
             .BatteryFullLifeTime = static_cast<DWORD>(-1)};
        return true;
    }

   private:
    int LevelAt(double now) const {
        const int steps = static_cast<int>((now - since_) / kEach + 0.001);
        return std::clamp(from_ + (wish_.charging ? steps : -steps), 1, 100);
    }
    mutable std::mutex m_;   // the system page reads it from a thread of its own
    Wish wish_;
    int from_ = 64;
    double since_ = 0.0;
} g_pretendBattery;
// @end testing

bool ReadPower(SYSTEM_POWER_STATUS& s) {
    // @testing
    if (g_pretendBattery.Read(s, NowSeconds())) return true;
    // @end testing
    return GetSystemPowerStatus(&s) != FALSE;
}

struct Charge {
    int percent = 0;
    bool charging = false;
};
// Nothing without a battery, or when Windows doesn't know.
std::optional<Charge> ChargeOf(const SYSTEM_POWER_STATUS& s) {
    constexpr BYTE kCharging = 8, kNone = 128;   // unknown is 255, so that has kNone in it
    if ((s.BatteryFlag & kNone) || s.BatteryLifePercent > 100) return {};
    return Charge{s.BatteryLifePercent, (s.BatteryFlag & kCharging) != 0};
}
