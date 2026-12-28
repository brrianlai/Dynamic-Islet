// From IdleStrip::Measure. The loop uses totalWidth to size the island; IdleStrip::Draw uses the widths of the parts.
struct IdleStripMetrics {
    float clockWidth = 0.0f;
    float dateWidth = 0.0f;
    float dateShown[2] = {};       // 0..1, how much of its room it has before the clock, and after it
    float weatherWidth = 0.0f;     // icon + gap + temperature
    float weatherIconWidth = 0.0f;
    float weatherTempWidth = 0.0f;
    float rainWidth = 0.0f;        // of the rain that is coming, beside it
    float batteryWidth = 0.0f;     // the same with its charge
    float batteryTextWidth = 0.0f;
    float weatherShown = 0.0f;     // 0..1, how much of that room it has
    float rainShown = 0.0f;
    float batteryShown = 0.0f;
    float totalWidth = IdleStripLayout::kMinWidth;
};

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
            core_.MeasureTextWidthCached(WidestDigitForm(clock), fmt, core_.widths_.clock, settings.secondsCollapsed);

        // Not before it has loaded, and not once it is old.
        if (state.weather->hasData) reading_ = state.weather;   // kept while it fades out
        const bool weather = settings.weather && settings.weatherInPill && state.weather->hasData && now - state.weather->lastUpdated < kOldSec;
        metrics.weatherShown = reading_->hasData ? weatherSlot_.Room(weather) : weatherSlot_.Gone();
        if (metrics.weatherShown > 0.0f) {
            // The same label as in IdleStrip::Draw: the icon (as wide as two digits) and the temperature.
            const std::wstring label = Weather::Degrees(*reading_, settings.weatherFeelsLike, settings.weatherFahrenheit);
            if (label != temperature_.text) temperature_.Change(label, weatherSlot_.shown > 0.0f, now);
            metrics.weatherIconWidth = core_.MeasureTextWidthCached(L"88", fmt, core_.widths_.weatherIcon) * 1.15f;
            metrics.weatherTempWidth = core_.MeasureTextWidthCached(WidestDigitForm(label), fmt, core_.widths_.weather);
            metrics.weatherWidth = metrics.weatherIconWidth + IdleStripLayout::kIconGap + metrics.weatherTempWidth;
        }
        // The rain that is coming. While it leaves, it stays as it was.
        const std::wstring rain = weather ? weather_.RainAlertLabel(*state.weather, settings, now) : std::wstring();
        const int style = TimeStyle(settings);
        const bool rewritten = std::exchange(timeStyle_, style) != style;
        if (!rain.empty() && rain != rain_.text) {
            rainFades_ = rewritten;
            rain_.Change(rain, rainSlot_.shown > 0.0f, now);
            rainBeforeWidth_ = rainWidth_;
        }
        metrics.rainShown = metrics.weatherShown > 0.0f ? rainSlot_.Room(!rain.empty()) : rainSlot_.Gone();
        if (metrics.rainShown > 0.0f) metrics.rainWidth = rainWidth_ = core_.MeasureTextWidthCached(WidestDigitForm(rain_.text), fmt, core_.widths_.rain);

        float total = IdleStripLayout::kPadX * 2.0f + metrics.clockWidth;
        total += (IdleStripLayout::kGap + metrics.weatherWidth) * weatherSlot_.Takes() +
                 (IdleStripLayout::kGap + metrics.rainWidth) * rainSlot_.Takes();

        const Alerts::Battery& battery = state.alerts->battery;
        const bool wanted = settings.batteryInPill == PillBattery::On || (settings.batteryInPill == PillBattery::Charging && battery.plugged);
        metrics.batteryShown = battery.percent < 0 ? batterySlot_.Gone() : batterySlot_.Room(wanted);
        if (metrics.batteryShown > 0.0f) {
            metrics.batteryTextWidth = core_.MeasureTextWidthCached(WidestDigitForm(std::format(L"{}%", battery.percent)), fmt, core_.widths_.battery);
            metrics.batteryWidth = kBatteryIcon + IdleStripLayout::kIconGap + metrics.batteryTextWidth;
            total += (IdleStripLayout::kGap + metrics.batteryWidth) * batterySlot_.Takes();
        }

        // On either side of the clock, if all of it fits.
        if (settings.dateInPill != PillDate::Off) {
            const std::wstring date = FormatIslandDate(local, settings.pillDateFormat, L"ddd, MMM d");
            if (date != date_.text) date_.Change(date, std::max(dateSlots_[0].shown, dateSlots_[1].shown) > 0.0f, now);
        }
        metrics.dateWidth = core_.MeasureTextWidthCached(date_.text, fmt, core_.widths_.date);
        const float date = IdleStripLayout::kDateGap + metrics.dateWidth;
        const bool fits = !date_.text.empty() && total + date <= IdleStripLayout::kMaxWidth;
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
            clock_.Rest(sizes.clockWidth);
            temperature_.Rest(sizes.weatherTempWidth);
            clock_.text = clock;
            rain_.Rest(sizes.rainWidth);
            date_.Rest(sizes.dateWidth);
        }
        sizes.clockWidth = clock_.room.To(sizes.clockWidth, Springs::kSlide, 0.05f);
        if (dateSlots_[0].shown + dateSlots_[1].shown <= 0.0f) date_.room = sizes.dateWidth;
        sizes.dateWidth = date_.room.To(sizes.dateWidth, Springs::kSlide, 0.05f);
        if (rainSlot_.shown <= 0.0f) rain_.room = sizes.rainWidth;
        sizes.rainWidth = rain_.room.To(sizes.rainWidth, Springs::kSlide, 0.05f);
        clock_.Tell(clock, settings.secondsCollapsed, now);
        if (weatherSlot_.shown <= 0.0f) temperature_.room = sizes.weatherTempWidth;
        const float degrees = temperature_.room.To(sizes.weatherTempWidth, Springs::kSlide, 0.05f);
        sizes.weatherWidth += degrees - sizes.weatherTempWidth;
        sizes.weatherTempWidth = degrees;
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
        clock_.Draw(core_.IslandUiFor(settings, 1.0f), clockBox, SystemColor::A(SystemColor::kLabel, Ink::kPill), now);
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
            if (seen > 0.003f) DrawWeather(rect, settings, sizes, left, seen, now);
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
    ChangingText clock_, date_, rain_, temperature_;   // the rain: "Rain 3 PM"
    int timeStyle_ = -1;
    bool rainFades_ = false;   // written in another way, and not another hour
    Presence clockSeen_;
    PillSlot weatherSlot_, rainSlot_, batterySlot_, dateSlots_[2];   // the date's: before the clock, and after it
    Part<Weather::State> reading_;     // as shown
    Animated dateWhite_;   // 0 gray .. 1 white
    Animated charging_;    // 0..1: green, with the bolt
    IslandWeather::Look look_, lookBefore_;   // the weather's symbol, as drawn last, and what it was before
    double lookAt_ = -10.0;
    Presence lookSeen_;
    float rainWidth_ = 0.0f, rainBeforeWidth_ = 0.0f;

   private:
    static constexpr double kOldSec = Weather::View::kOldSec;
    static constexpr float kBatteryIcon = Alerts::BatteryView::kPillBattery;

    RenderCore& core_;
    Weather::View& weather_;

    // The same face and size as in Measure.
    void Label(const Settings& settings, const std::wstring& text, D2D1_RECT_F box, float opacity) {
        IslandUI::PillText(core_.IslandUiFor(settings, 1.0f), text, box, SystemColor::A(SystemColor::kLabel, opacity));
    }
    // Gray unless the settings say otherwise. A change fades, as the clock's does.
    void DrawDate(const D2D1_RECT_F& rect, const Settings& settings, float width, float x, float alpha, double now) {
        const D2D1_RECT_F box = D2D1::RectF(x - 20.0f, rect.top, x + width + 20.0f, rect.bottom);
        const float white = std::clamp(dateWhite_.To(settings.pillDateWhite ? 1.0f : 0.0f, Springs::kChange), 0.0f, 1.0f);
        const D2D1_COLOR_F ink = IslandUI::Mix(SystemColor::kSecondaryLabel, SystemColor::A(SystemColor::kLabel, Ink::kPill), white);
        date_.Draw(core_.IslandUiFor(settings, 1.0f), box, SystemColor::A(ink, alpha), now);
    }
    // The pill trails the room it makes, so the last part waits until it isn't cut off.
    static float RoomFor(const D2D1_RECT_F& pill, float end) {
        return SmoothStep01((pill.right - end - 0.25f * IdleStripLayout::kPadX) / (0.5f * IdleStripLayout::kPadX));
    }
    // The date is wide and between two others, so it is gone by the time half of its room is.
    static float DateFits(const D2D1_RECT_F& pill, float end, float room) { return std::min(RoomFor(pill, end), SmoothStep01((room - 0.5f) / 0.45f)); }
    void DrawWeather(const D2D1_RECT_F& rect, const Settings& settings, const IdleStripMetrics& sizes, float x, float alpha, double now) {
        const float icon = sizes.weatherIconWidth, y = (rect.top + rect.bottom) * 0.5f, left = x + icon + IdleStripLayout::kIconGap;
        const RenderCore::Fade fade(core_, alpha);
        const IslandWeather::Look look = Weather::LookFor(*reading_);
        const bool here = lookSeen_.Here();
        if (IslandUI::SymbolFor(look) != IslandUI::SymbolFor(look_)) lookBefore_ = look_, lookAt_ = now;
        if (!here) lookAt_ = -10.0;
        look_ = look;
        const auto symbol = [&](const IslandWeather::Look& of, float seen) {
            if (seen <= 0.003f) return;
            const RenderCore::Fade part(core_, seen);
            weather_.DrawSymbol(D2D1::RectF(x, y - icon * 0.5f, x + icon, y + icon * 0.5f), of, settings);
        };
        const float since = MotionSince(lookAt_, now), in = FadeIn(since, Fades::kFollow);
        if (in < 1.0f) KeepAnimating();
        symbol(lookBefore_, FadeOut(since, Fades::kOut));
        symbol(look, in);
        temperature_.Draw(core_.IslandUiFor(settings, 1.0f), D2D1::RectF(left - 20.0f, rect.top, left + sizes.weatherTempWidth + 20.0f, rect.bottom), SystemColor::A(SystemColor::kLabel, Ink::kPill), now);
    }
    // Another hour rolls in. The same one written in another way fades, as the clock beside it does.
    void DrawRain(const D2D1_RECT_F& rect, const Settings& settings, float x, float alpha, double now) {
        const float since = MotionSince(rain_.at, now);
        const TextTurn turn = rainFades_ ? TextTurn{FadeOut(since, Fades::kOut), 0.0f, FadeIn(since, Fades::kFollow), 0.0f} : TextTurn::At(since, kPillTextPx);
        if (since < TextTurn::kSec) {
            KeepAnimating();
            alpha *= RoomFor(rect, x + rainWidth_);   // a longer one waits for the pill
        }
        const auto draw = [&](const std::wstring& text, float width, float seen, float dy) {
            if (alpha * seen > 0.003f) Label(settings, text, D2D1::RectF(x, rect.top + dy, x + width, rect.bottom + dy), Ink::kPill * alpha * seen);
        };
        draw(rain_.before, rainBeforeWidth_, rain_.from * turn.goneAlpha, turn.goneDy);
        draw(rain_.text, rainWidth_, turn.alpha, turn.dy);
    }
    void DrawBattery(const AppState& state, const D2D1_RECT_F& rect, const Settings& settings, const IdleStripMetrics& sizes, float x, float alpha) {
        const Alerts::Battery& battery = state.alerts->battery;
        const float left = x + kBatteryIcon + IdleStripLayout::kIconGap, middle = (rect.left + rect.right) * 0.5f;
        const D2D1_COLOR_F color = Glyphs::BatteryColor(battery.percent, battery.plugged, battery.saver, SystemColor::A(SystemColor::kLabel, Ink::kPill));
        battery_ = {.icon = x + kBatteryIcon * 0.5f - middle, .text = left + sizes.batteryTextWidth * 0.5f - middle,
                    .percent = battery.percent, .plugged = battery.plugged, .color = color};
        const float charging = std::clamp(charging_.To(battery.plugged ? 1.0f : 0.0f, Springs::kChange), 0.0f, 1.0f);
        if (batteryAway_) return;
        const D2D1_COLOR_F unplugged = Glyphs::BatteryColor(battery.percent, false, battery.saver, SystemColor::A(SystemColor::kLabel, Ink::kPill));
        const D2D1_COLOR_F ink = IslandUI::Mix(unplugged, SystemColor::kGreen, charging);
        for (const auto& [plugged, seen] : {std::pair{false, 1.0f - charging}, {true, charging}}) {
            if (seen * alpha <= 0.003f) continue;
            core_.glyphs_.DrawBattery({x + kBatteryIcon * 0.5f, (rect.top + rect.bottom) * 0.5f}, kBatteryIcon, static_cast<float>(battery.percent) / 100.0f, plugged,
                                      SystemColor::A(ink, seen * alpha));
        }
        Label(settings, std::format(L"{}%", battery.percent), D2D1::RectF(left, rect.top, left + sizes.batteryTextWidth, rect.bottom), Ink::kPill * alpha);
    }
};
