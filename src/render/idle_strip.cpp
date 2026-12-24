// The clock, the weather and the battery on the closed island.
class IdleStrip {
   public:
    IdleStrip(RenderCore& core, Weather::View& weather) : core_(core), weather_(weather) {}

    // Measures the collapsed idle strip so the loop can size the island to
    // the text it is actually about to paint.
    // Draw calls this too and lays the slots out from the same
    // numbers, so the pill can never be sized for a clock width the painter is
    // not using.
    IdleStripMetrics Measure(const AppState& state, const Settings& settings,
                                      double now) {
        // Idempotent and cheap when nothing changed, but necessary here: measuring
        // before the formats are rebuilt would size the pill for the previous scale.
        core_.EnsureTextFormats(SizeScale(settings), settings.fontFamily);

        IdleStripMetrics metrics;
        IDWriteTextFormat* fmt = core_.idleTextFormat_.Get();

        SYSTEMTIME local = {};
        GetLocalTime(&local);
        const std::wstring clock = CollapsedTime(local, settings);
        metrics.clockWidth =
            core_.MeasureTextWidthCached(WidestDigitForm(clock), fmt, core_.idleClockWidthCache_);

        metrics.hasWeather = settings.weather && settings.weatherInPill && state.weather->hasData;   // not before it has loaded
        if (metrics.hasWeather) {
            // Mirrors the label IdleStrip::Draw builds, including the placeholder for
            // an old reading, so the reserved slot matches what gets drawn.
            // The current weather icon (as wide as two digits) and the temperature.
            const bool hasData = state.weather->hasData && (now - state.weather->lastUpdated < 3600.0);
            const std::wstring label = hasData ? std::format(L"{:.0f}\u00B0", state.weather->Shown(settings.weatherFeelsLike)) : L"--\u00B0";
            metrics.weatherIconWidth = core_.MeasureTextWidthCached(L"88", fmt, core_.idleWeatherIconWidthCache_) * 1.15f;
            metrics.weatherTempWidth = core_.MeasureTextWidthCached(WidestDigitForm(label), fmt, core_.idleWeatherWidthCache_);
            metrics.degreesWidth = metrics.weatherTempWidth;
            // The room changes with the text, so the gaps stay as they are.
            if (const std::wstring rain = weather_.RainAlertLabel(*state.weather, settings, now); !rain.empty()) {
                metrics.rainWidth = core_.MeasureTextWidthCached(rain, fmt, core_.idleRainWidthCache_);
                const Turn turn = TurnAt(now);
                metrics.weatherTempWidth += (metrics.rainWidth - metrics.degreesWidth) * (turn.rain ? turn.in : 1.0f - turn.in);
            }
            metrics.weatherWidth = metrics.weatherIconWidth + IdleStripLayout::kIconGap + metrics.weatherTempWidth;
        }

        float total = IdleStripLayout::kPadX * 2.0f + metrics.clockWidth;
        if (metrics.hasWeather) {
            total += IdleStripLayout::kGap + metrics.weatherWidth;
        }

        const Alerts::Battery& battery = state.alerts->battery;
        const bool wanted = settings.batteryInPill == PillBattery::On || (settings.batteryInPill == PillBattery::Charging && battery.plugged);
        if (ReduceMotion()) batteryShown_ = wanted ? 1.0f : 0.0f;
        metrics.batteryShown = battery.percent < 0 ? 0.0f : SmoothStep01(batteryShown_.Ramp(wanted ? 1.0f : 0.0f, 0.4f));
        if (metrics.batteryShown > 0.0f) {
            metrics.batteryTextWidth = core_.MeasureTextWidthCached(WidestDigitForm(std::format(L"{}%", battery.percent)), fmt, core_.idleBatteryWidthCache_);
            metrics.batteryWidth = kBatteryIcon + IdleStripLayout::kIconGap + metrics.batteryTextWidth;
            total += (IdleStripLayout::kGap + metrics.batteryWidth) * metrics.batteryShown;
        }

        total = std::ceil(total / IdleStripLayout::kWidthQuantum) * IdleStripLayout::kWidthQuantum;
        metrics.totalWidth = Clamp(total, IdleStripLayout::kMinWidth, IdleStripLayout::kMaxWidth);
        return metrics;
    }

    // The collapsed clock strip: the time, then the weather. Also drawn by the media
    // surface while music is idle, so the two views look the same as they hand over.
    // The clock, the weather and the battery, in the middle of the room there is. Each has the width it was measured with,
    // for its widest digits, so nothing shifts as they change.
    void Draw(const AppState& state, D2D1_RECT_F rect, const Settings& settings, double now) {
        IdleStripMetrics sizes = Measure(state, settings, now);
        // 9:59 to 10:00, or another format: what is beside the clock moves over with the pill, and the time fades.
        SYSTEMTIME local = {};
        GetLocalTime(&local);
        const std::wstring clock = CollapsedTime(local, settings);
        if (!clockSeen_.Here()) {   // back after the music, say: the time it showed then is long gone
            clockRoom_ = sizes.clockWidth;
            clock_ = clock;
            clockAt_ = -10.0;
        }
        sizes.clockWidth = clockRoom_.To(sizes.clockWidth, Springs::kSlide, 0.05f);
        if (WidestDigitForm(clock) != WidestDigitForm(clock_)) {
            clockBefore_ = clock_;
            clockAt_ = now;
        }
        clock_ = clock;
        float width = sizes.clockWidth + (IdleStripLayout::kGap + sizes.batteryWidth) * sizes.batteryShown;
        if (sizes.hasWeather) width += IdleStripLayout::kGap + sizes.weatherWidth;
        float x = rect.left + IdleStripLayout::kPadX + std::max(0.0f, rect.right - rect.left - 2.0f * IdleStripLayout::kPadX - width) * 0.5f;

        const D2D1_RECT_F clockBox = D2D1::RectF(x - 20.0f, rect.top, x + sizes.clockWidth + 20.0f, rect.bottom);
        const float since = MotionSince(clockAt_, now), in = SmoothStep01((since - 0.04f) / 0.2f), out = 1.0f - SmoothStep01(since / 0.14f);
        if (in < 1.0f) KeepAnimating();
        if (out > 0.003f) Label(settings, clockBefore_, clockBox, 0.96f * out);
        Label(settings, clock, clockBox, 0.96f * in);
        x += sizes.clockWidth;
        // It fades in once it has loaded, while the pill widens for it.
        const float weather = SmoothStep01((weatherShown_.Ramp(sizes.hasWeather ? 1.0f : 0.0f, 0.45f) - 0.25f) / 0.75f);
        if (sizes.hasWeather) x = DrawWeather(state, rect, settings, sizes, x + IdleStripLayout::kGap, weather, now);
        battery_.reset();
        const float battery = SmoothStep01(sizes.batteryShown * 2.0f - 1.0f);   // once there is room for it
        if (battery > 0.0f) DrawBattery(state, rect, settings, sizes, x + IdleStripLayout::kGap, battery);
    }


    std::optional<Alerts::ClosedBattery> battery_;   // where it is, as of the last frame
    bool batteryAway_ = false;                       // its alert draws it
    std::wstring clock_, clockBefore_;   // as shown, and before it got another length
    double clockAt_ = -10.0;
    Presence clockSeen_;
    Animated clockRoom_{0.0f, kForever};
    Animated weatherShown_;   // 0 until it has loaded, then 1
    Animated batteryShown_;   // makes room for it as it comes and goes

   private:
    static constexpr float kBatteryIcon = Alerts::View::kPillBattery;

    // The temperature and the rain that is coming, by turns.
    struct Turn {
        bool rain;      // whose turn it is
        float in;       // 0..1, how far it has come in
        double until;
    };
    static Turn TurnAt(double now) {
        constexpr double kEach = Weather::View::kRainAlertCycleSec;
        const double t = std::fmod(now, kEach * 2.0), since = std::fmod(t, kEach);
        return {t >= kEach, SmoothStep01(Clamp(static_cast<float>(since / 0.45), 0.0f, 1.0f)), now + kEach - since};
    }
    RenderCore& core_;
    Weather::View& weather_;

   private:
    // The same face and size as in Measure.
    void Label(const Settings& settings, const std::wstring& text, D2D1_RECT_F box, float opacity) {
        IslandUI::PillText(core_.IslandUiFor(settings, 1.0f), text, box, SystemColor::A(SystemColor::kLabel, opacity));
    }
    // The pill is a little behind the room it makes, so what is last in it waits until it isn't cut off by the end of it.
    static float RoomFor(const D2D1_RECT_F& pill, float end) {
        return SmoothStep01((pill.right - end - 0.25f * IdleStripLayout::kPadX) / (0.5f * IdleStripLayout::kPadX));
    }
    // What it is like now, and the temperature. Returns where it ends.
    float DrawWeather(const AppState& state, const D2D1_RECT_F& rect, const Settings& settings, const IdleStripMetrics& sizes, float x, float alpha, double now) {
        const bool known = state.weather->hasData && now - state.weather->lastUpdated < 3600.0;
        const std::wstring degrees = known ? std::format(L"{:.0f}\u00B0", state.weather->Shown(settings.weatherFeelsLike)) : L"--\u00B0";
        const std::wstring rain = known ? weather_.RainAlertLabel(*state.weather, settings, now) : std::wstring();
        const float icon = sizes.weatherIconWidth, y = (rect.top + rect.bottom) * 0.5f, left = x + icon + IdleStripLayout::kIconGap;
        const RenderCore::Fade fade(core_, alpha);
        if (known) weather_.DrawSymbol(D2D1::RectF(x, y - icon * 0.5f, x + icon, y + icon * 0.5f), Weather::LookFor(*state.weather), settings);
        if (rain.empty()) {
            Label(settings, degrees, D2D1::RectF(left, rect.top, left + sizes.weatherTempWidth, rect.bottom), 0.96f);
            return left + sizes.weatherTempWidth;
        }
        // The two take turns, one fading into the other as they slide up a touch.
        const Turn turn = TurnAt(now);
        if (turn.in < 1.0f) KeepAnimating();
        DrawAgainAt(turn.until);
        const auto draw = [&](bool isRain, float seen, float dy) {
            const float width = isRain ? sizes.rainWidth : sizes.degreesWidth;
            const float alpha = 0.96f * seen * RoomFor(rect, left + width);
            if (alpha > 0.003f) Label(settings, isRain ? rain : degrees, D2D1::RectF(left, rect.top + dy, left + width, rect.bottom + dy), alpha);
        };
        draw(!turn.rain, 1.0f - turn.in, Shift(-4.0f) * turn.in);
        draw(turn.rain, turn.in, Shift(4.0f) * (1.0f - turn.in));
        return left + sizes.weatherTempWidth;
    }
    void DrawBattery(const AppState& state, const D2D1_RECT_F& rect, const Settings& settings, const IdleStripMetrics& sizes, float x, float alpha) {
        const Alerts::Battery& battery = state.alerts->battery;
        const float left = x + kBatteryIcon + IdleStripLayout::kIconGap, middle = (rect.left + rect.right) * 0.5f;
        const D2D1_COLOR_F color = Glyphs::BatteryColor(battery.percent, battery.plugged, battery.saver, SystemColor::A(SystemColor::kLabel, 0.96f));
        battery_ = {.icon = x + kBatteryIcon * 0.5f - middle, .text = left + sizes.batteryTextWidth * 0.5f - middle,
                    .percent = battery.percent, .plugged = battery.plugged, .color = color};
        if (batteryAway_) return;
        core_.glyphs_.DrawBattery({x + kBatteryIcon * 0.5f, (rect.top + rect.bottom) * 0.5f}, kBatteryIcon, static_cast<float>(battery.percent) / 100.0f, battery.plugged,
                                  SystemColor::A(color, alpha));
        Label(settings, std::format(L"{}%", battery.percent), D2D1::RectF(left, rect.top, left + sizes.batteryTextWidth, rect.bottom), 0.96f * alpha * RoomFor(rect, left + sizes.batteryTextWidth));
    }
};
