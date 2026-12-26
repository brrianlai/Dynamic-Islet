// The clock, the date, the weather, and the battery on the closed island.
class IdleStrip {
   public:
    IdleStrip(RenderCore& core, Weather::View& weather) : core_(core), weather_(weather) {}

    // The loop sizes the island with this, and Draw lays the slots out from the same numbers, so the pill always fits
    // its text.
    IdleStripMetrics Measure(const AppState& state, const Settings& settings,
                                      double now) {
        // Needed here: measuring before the formats are rebuilt would size the pill for the previous scale. Cheap when
        // nothing changed.
        core_.EnsureTextFormats(settings);

        IdleStripMetrics metrics;
        IDWriteTextFormat* fmt = core_.idleTextFormat_.Get();

        const SYSTEMTIME local = LocalTimeNow();
        const std::wstring clock = CollapsedTime(local, settings);
        metrics.clockWidth =
            core_.MeasureTextWidthCached(WidestDigitForm(clock), fmt, core_.idleClockWidthCache_, settings.secondsCollapsed);

        // Not before it has loaded, and not once it is old.
        if (state.weather->hasData) reading_ = state.weather;   // kept while it fades out
        const bool weather = settings.weather && settings.weatherInPill && state.weather->hasData && now - state.weather->lastUpdated < kOldSec;
        metrics.weatherShown = reading_->hasData ? weatherSlot_.Room(weather) : weatherSlot_.Gone();
        if (metrics.weatherShown > 0.0f) {
            // The same label as in IdleStrip::Draw: the icon (as wide as two digits) and the temperature.
            const std::wstring label = Weather::Degrees(*reading_, settings.weatherFeelsLike);
            metrics.weatherIconWidth = core_.MeasureTextWidthCached(L"88", fmt, core_.idleWeatherIconWidthCache_) * 1.15f;
            metrics.weatherTempWidth = core_.MeasureTextWidthCached(WidestDigitForm(label), fmt, core_.idleWeatherWidthCache_);
            metrics.weatherWidth = metrics.weatherIconWidth + IdleStripLayout::kIconGap + metrics.weatherTempWidth;
        }
        // The rain that is coming. While it leaves, it stays as it was.
        const std::wstring rain = weather ? weather_.RainAlertLabel(*state.weather, settings, now) : std::wstring();
        if (!rain.empty() && rain != rain_) {
            rainBefore_ = rainSlot_.shown > 0.0f ? rain_ : std::wstring();
            rainAt_ = rainBefore_.empty() ? -10.0 : now;
            rainBeforeWidth_ = rainWidth_;
            rain_ = rain;
        }
        metrics.rainShown = metrics.weatherShown > 0.0f ? rainSlot_.Room(!rain.empty()) : rainSlot_.Gone();
        if (metrics.rainShown > 0.0f) metrics.rainWidth = rainWidth_ = core_.MeasureTextWidthCached(WidestDigitForm(rain_), fmt, core_.idleRainWidthCache_);

        float total = IdleStripLayout::kPadX * 2.0f + metrics.clockWidth;
        total += (IdleStripLayout::kGap + metrics.weatherWidth) * weatherSlot_.Takes() +
                 (IdleStripLayout::kGap + metrics.rainWidth) * rainSlot_.Takes();

        const Alerts::Battery& battery = state.alerts->battery;
        const bool wanted = settings.batteryInPill == PillBattery::On || (settings.batteryInPill == PillBattery::Charging && battery.plugged);
        metrics.batteryShown = battery.percent < 0 ? batterySlot_.Gone() : batterySlot_.Room(wanted);
        if (metrics.batteryShown > 0.0f) {
            metrics.batteryTextWidth = core_.MeasureTextWidthCached(WidestDigitForm(std::format(L"{}%", battery.percent)), fmt, core_.idleBatteryWidthCache_);
            metrics.batteryWidth = kBatteryIcon + IdleStripLayout::kIconGap + metrics.batteryTextWidth;
            total += (IdleStripLayout::kGap + metrics.batteryWidth) * batterySlot_.Takes();
        }

        // On either side of the clock, if all of it fits.
        if (settings.dateInPill != PillDate::Off) {
            const std::wstring date = FormatIslandDate(local, settings.pillDateFormat, L"ddd, MMM d");
            if (date != date_) {
                dateBefore_ = std::max(dateSlots_[0].shown, dateSlots_[1].shown) > 0.0f ? date_ : std::wstring();
                dateAt_ = dateBefore_.empty() ? -10.0 : now;
                date_ = date;
            }
        }
        metrics.dateWidth = core_.MeasureTextWidthCached(date_, fmt, core_.idleDateWidthCache_);
        const float date = IdleStripLayout::kDateGap + metrics.dateWidth;
        const bool fits = !date_.empty() && total + date <= IdleStripLayout::kMaxWidth;
        for (int side = 0; side < 2; ++side) {
            metrics.dateShown[side] = dateSlots_[side].Room(fits && settings.dateInPill == (side == 0 ? PillDate::Before : PillDate::After));
            total += date * dateSlots_[side].Takes();
        }

        total = std::ceil(total / IdleStripLayout::kWidthQuantum) * IdleStripLayout::kWidthQuantum;
        metrics.totalWidth = std::clamp(total, IdleStripLayout::kMinWidth, IdleStripLayout::kMaxWidth);
        return metrics;
    }

    // Also drawn by the media surface while music is idle, so the two look the same as they hand over. Each part has
    // the width it was measured with, for its widest digits, so nothing shifts as they change.
    void Draw(const AppState& state, D2D1_RECT_F rect, const Settings& settings, double now) {
        IdleStripMetrics sizes = Measure(state, settings, now);
        // 9:59 to 10:00, or another format: the parts beside the clock move with the pill, and the time fades.
        const SYSTEMTIME local = LocalTimeNow();
        const std::wstring clock = CollapsedTime(local, settings);
        if (!clockSeen_.Here()) {   // the time it showed before is long gone
            clockRoom_ = sizes.clockWidth;
            clock_ = clock;
            clockAt_ = -10.0;
            rainRoom_ = sizes.rainWidth;
            rainAt_ = -10.0;
            dateRoom_ = sizes.dateWidth;
            dateAt_ = -10.0;
        }
        sizes.clockWidth = clockRoom_.To(sizes.clockWidth, Springs::kSlide, 0.05f);
        if (dateSlots_[0].shown + dateSlots_[1].shown <= 0.0f) dateRoom_ = sizes.dateWidth;
        sizes.dateWidth = dateRoom_.To(sizes.dateWidth, Springs::kSlide, 0.05f);
        if (rainSlot_.shown <= 0.0f) rainRoom_ = sizes.rainWidth;
        sizes.rainWidth = rainRoom_.To(sizes.rainWidth, Springs::kSlide, 0.05f);
        if (WidestDigitForm(clock) != WidestDigitForm(clock_)) {
            clockBefore_ = clock_;
            clockAt_ = now;
        }
        clock_ = clock;
        const float date = IdleStripLayout::kDateGap + sizes.dateWidth;
        const float width = sizes.clockWidth + date * (sizes.dateShown[0] + sizes.dateShown[1]) + (IdleStripLayout::kGap + sizes.weatherWidth) * sizes.weatherShown +
                            (IdleStripLayout::kGap + sizes.rainWidth) * sizes.rainShown + (IdleStripLayout::kGap + sizes.batteryWidth) * sizes.batteryShown;
        float x = rect.left + IdleStripLayout::kPadX + std::max(0.0f, rect.right - rect.left - 2.0f * IdleStripLayout::kPadX - width) * 0.5f;

        left_ = x - (rect.left + rect.right) * 0.5f;
        // Before the clock, the date is at the pill's start, and that has to be out of its way. As it goes, both of its
        // neighbors come closer, so each gives way by half.
        const auto gives = [&](int side) { return 0.5f * date * std::max(0.0f, 1.0f - sizes.dateShown[side]); };
        x += date * sizes.dateShown[0];
        if (sizes.dateShown[0] > 0.0f) {
            const float left = x - date + gives(0);
            DrawDate(rect, settings, sizes.dateWidth, left, dateSlots_[0].Seen(DateFits(rect, rect.left + rect.right - left, sizes.dateShown[0])), now);
        }
        const D2D1_RECT_F clockBox = D2D1::RectF(x - 20.0f, rect.top, x + sizes.clockWidth + 20.0f, rect.bottom);
        const float since = MotionSince(clockAt_, now), in = FadeIn(since, Fades::kFollow), out = FadeOut(since, Fades::kOut);
        if (in < 1.0f) KeepAnimating();
        if (out > 0.003f) Label(settings, clockBefore_, clockBox, Ink::kPill * out, settings.secondsCollapsed);
        Label(settings, clock, clockBox, Ink::kPill * in, settings.secondsCollapsed);
        x += sizes.clockWidth;
        if (sizes.dateShown[1] > 0.0f) {
            const float right = x + date - gives(1);
            DrawDate(rect, settings, sizes.dateWidth, right - sizes.dateWidth, dateSlots_[1].Seen(DateFits(rect, right, sizes.dateShown[1])), now);
            x += date * sizes.dateShown[1];
        }
        // Each fades in once the pill has widened for it.
        if (sizes.weatherShown > 0.0f) {
            const float left = x + IdleStripLayout::kGap;
            const float seen = weatherSlot_.Seen(RoomFor(rect, left + sizes.weatherWidth));
            if (seen > 0.003f) DrawWeather(rect, settings, sizes, left, seen);
            x += (IdleStripLayout::kGap + sizes.weatherWidth) * sizes.weatherShown;
            if (weatherSlot_.wanted) DrawAgainAt(state.weather->lastUpdated + kOldSec);
        }
        if (sizes.rainShown > 0.0f) {
            const float left = x + IdleStripLayout::kGap;
            const float seen = rainSlot_.Seen(RoomFor(rect, left + sizes.rainWidth));
            if (seen > 0.003f) DrawRain(rect, settings, left, seen, now);
            x += (IdleStripLayout::kGap + sizes.rainWidth) * sizes.rainShown;
        }
        battery_.reset();
        if (sizes.batteryShown > 0.0f) {
            const float left = x + IdleStripLayout::kGap;
            const float seen = batterySlot_.Seen(RoomFor(rect, left + sizes.batteryWidth));
            if (seen > 0.003f) DrawBattery(state, rect, settings, sizes, left, seen);
        }
    }

    float left_ = 0.0f;   // from the middle of the pill
    std::optional<Alerts::ClosedBattery> battery_;   // where it is, as of the last frame
    bool batteryAway_ = false;                       // its alert draws it
    std::wstring clock_, clockBefore_;   // as shown, and before its length changed
    double clockAt_ = -10.0;
    Presence clockSeen_;
    Animated clockRoom_{0.0f, kForever}, rainRoom_{0.0f, kForever}, dateRoom_{0.0f, kForever};
    PillSlot weatherSlot_, rainSlot_, batterySlot_, dateSlots_[2];   // the date's: before the clock, and after it
    Part<Weather::State> reading_;     // as shown
    std::wstring date_, dateBefore_;   // as shown, and before it changed
    double dateAt_ = -10.0;
    Animated dateWhite_;   // 0 gray .. 1 white
    std::wstring rain_, rainBefore_;   // "Rain 3 PM", as shown and before it changed
    float rainWidth_ = 0.0f, rainBeforeWidth_ = 0.0f;
    double rainAt_ = -10.0;

   private:
    static constexpr double kOldSec = Weather::View::kOldSec;
    static constexpr float kBatteryIcon = Alerts::View::kPillBattery;

    RenderCore& core_;
    Weather::View& weather_;

    // The same face and size as in Measure.
    void Label(const Settings& settings, const std::wstring& text, D2D1_RECT_F box, float opacity, bool ticks = false) {
        IslandUI::PillText(core_.IslandUiFor(settings, 1.0f), text, box, SystemColor::A(SystemColor::kLabel, opacity), ticks);
    }
    // Gray unless the settings say otherwise. A change fades, as the clock's does.
    void DrawDate(const D2D1_RECT_F& rect, const Settings& settings, float width, float x, float alpha, double now) {
        const float since = MotionSince(dateAt_, now), in = FadeIn(since, Fades::kFollow), out = dateBefore_.empty() ? 0.0f : FadeOut(since, Fades::kOut);
        if (in < 1.0f) KeepAnimating();
        const D2D1_RECT_F box = D2D1::RectF(x - 20.0f, rect.top, x + width + 20.0f, rect.bottom);
        const float white = std::clamp(dateWhite_.To(settings.pillDateWhite ? 1.0f : 0.0f, Springs::kChange), 0.0f, 1.0f);
        const D2D1_COLOR_F ink = IslandUI::Mix(SystemColor::kSecondaryLabel, SystemColor::A(SystemColor::kLabel, Ink::kPill), white);
        if (alpha * out > 0.003f) IslandUI::PillText(core_.IslandUiFor(settings, 1.0f), dateBefore_, box, SystemColor::A(ink, alpha * out));
        if (alpha * in > 0.003f) IslandUI::PillText(core_.IslandUiFor(settings, 1.0f), date_, box, SystemColor::A(ink, alpha * in));
    }
    // The pill trails the room it makes, so the last part waits until it isn't cut off.
    static float RoomFor(const D2D1_RECT_F& pill, float end) {
        return SmoothStep01((pill.right - end - 0.25f * IdleStripLayout::kPadX) / (0.5f * IdleStripLayout::kPadX));
    }
    // The date is wide and between two others, so it is gone by the time half of its room is.
    static float DateFits(const D2D1_RECT_F& pill, float end, float room) { return std::min(RoomFor(pill, end), SmoothStep01((room - 0.5f) / 0.45f)); }
    void DrawWeather(const D2D1_RECT_F& rect, const Settings& settings, const IdleStripMetrics& sizes, float x, float alpha) {
        const std::wstring degrees = Weather::Degrees(*reading_, settings.weatherFeelsLike);
        const float icon = sizes.weatherIconWidth, y = (rect.top + rect.bottom) * 0.5f, left = x + icon + IdleStripLayout::kIconGap;
        const RenderCore::Fade fade(core_, alpha);
        weather_.DrawSymbol(D2D1::RectF(x, y - icon * 0.5f, x + icon, y + icon * 0.5f), Weather::LookFor(*reading_), settings);
        Label(settings, degrees, D2D1::RectF(left, rect.top, left + sizes.weatherTempWidth, rect.bottom), Ink::kPill);
    }
    // Another hour fades in over the old one.
    void DrawRain(const D2D1_RECT_F& rect, const Settings& settings, float x, float alpha, double now) {
        const float since = MotionSince(rainAt_, now);
        const TextTurn turn = TextTurn::At(since, kPillTextPx);
        if (since < TextTurn::kSec) {
            KeepAnimating();
            alpha *= RoomFor(rect, x + rainWidth_);   // a longer one waits for the pill
        }
        const auto draw = [&](const std::wstring& text, float width, float seen, float dy) {
            if (alpha * seen > 0.003f) Label(settings, text, D2D1::RectF(x, rect.top + dy, x + width, rect.bottom + dy), Ink::kPill * alpha * seen);
        };
        draw(rainBefore_, rainBeforeWidth_, turn.goneAlpha, turn.goneDy);
        draw(rain_, rainWidth_, turn.alpha, turn.dy);
    }
    void DrawBattery(const AppState& state, const D2D1_RECT_F& rect, const Settings& settings, const IdleStripMetrics& sizes, float x, float alpha) {
        const Alerts::Battery& battery = state.alerts->battery;
        const float left = x + kBatteryIcon + IdleStripLayout::kIconGap, middle = (rect.left + rect.right) * 0.5f;
        const D2D1_COLOR_F color = Glyphs::BatteryColor(battery.percent, battery.plugged, battery.saver, SystemColor::A(SystemColor::kLabel, Ink::kPill));
        battery_ = {.icon = x + kBatteryIcon * 0.5f - middle, .text = left + sizes.batteryTextWidth * 0.5f - middle,
                    .percent = battery.percent, .plugged = battery.plugged, .color = color};
        if (batteryAway_) return;
        core_.glyphs_.DrawBattery({x + kBatteryIcon * 0.5f, (rect.top + rect.bottom) * 0.5f}, kBatteryIcon, static_cast<float>(battery.percent) / 100.0f, battery.plugged,
                                  SystemColor::A(color, alpha));
        Label(settings, std::format(L"{}%", battery.percent), D2D1::RectF(left, rect.top, left + sizes.batteryTextWidth, rect.bottom), Ink::kPill * alpha);
    }
};
