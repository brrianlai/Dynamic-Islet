namespace Weather {

class View {
   public:
    explicit View(RenderCore& core) : core_(core) {}
    RenderCore& core_;
    std::wstring ClockLabel(int minutes, const Settings& settings) {
        if (minutes < 0) return {};
        SYSTEMTIME st = {};
        st.wYear = 2026;
        st.wMonth = 1;
        st.wDay = 1;
        st.wHour = WORD(minutes / 60 % 24);
        st.wMinute = WORD(minutes % 60);
        return FormatIslandTime(st, settings.clockFollowSystem, settings.use24HourClock, false);
    }

    // "Rain 3 PM" (or "Snow 3 PM") when it is dry now and a forecast slot in the next four hours is likely wet. wttr.in
    // forecasts in 3-hour steps, so this names the hour. Empty: no alert.
    std::wstring RainAlertLabel(const Snapshot& w, const Settings& settings, double now) {
        if (!settings.weather || !settings.weatherInPill || !settings.weatherRainNote || !w.hasData || now - w.lastUpdated > kOldSec) return {};
        if (w.precipMm >= 0.2) return {};   // already wet: the icon says so
        const int nowMin = MinutesOf(w);
        for (int i = 0; i < w.hourCount; ++i) {
            const Snapshot::Hour& h = w.hours[size_t(i)];
            const int ahead = h.minutes - nowMin;
            if (ahead <= 0) continue;
            if (ahead > 240) break;
            const bool snow = h.chanceSnow >= 60;
            const bool rain = h.chanceRain >= 60 || h.precipMm >= 0.5;
            if (snow || rain) return std::wstring(snow ? L"Snow " : L"Rain ") + HourLabel(h.minutes, settings);
        }
        return {};
    }

    // "9 PM" for the hourly strip ("21:00" stays as it is).
    std::wstring HourLabel(int minutes, const Settings& settings) {
        std::wstring s = ClockLabel(minutes % kDayMin, settings);
        const size_t at = s.find(L":00 ");
        if (at != std::wstring::npos) s.erase(at, 3);
        return s;
    }

    // Sized to `box` (the collapsed island's icon).
    void DrawSymbol(D2D1_RECT_F box, const IslandWeather::Look& in, const Settings& settings) {
        IslandUI::Symbol(core_.IslandUiFor(settings, 1.0f), box, in);
    }

    // As they come from wttr.in (< 0: unknown): what to write, and how high it sits on its graph.
    static std::array<Reading, 4> Readings(const std::array<double, 4>& in, bool imperial) {
        std::array<Reading, 4> out;
        for (size_t i = 0; i < in.size(); ++i) {
            const double x = in[i];
            if (x < 0) continue;
            const long whole = std::lround(i == 2 && imperial ? x * kMilesPerKm : x);
            out[i].text = i == 1                ? std::format(L"{}%", whole)
                        : i == 3 && imperial    ? std::format(L"{:.2f}", x / 33.8639)
                        : whole >= 1000         ? std::format(L"{},{:03}", whole / 1000, whole % 1000)
                                                : std::to_wstring(whole);
            const double at = i == 0 ? x / 11.0 : i == 1 ? x / 100.0 : i == 2 ? x / 20.0 : (x - 980.0) / 60.0;
            out[i].level = static_cast<float>(std::clamp(at, 0.0, 1.0));
        }
        return out;
    }

    // What is expected in the hours of the strip, and when most of it falls if one of them stands out.
    Card::Detail RainOrSnow(const Snapshot& w, const Settings& settings) {
        const double total = w.ExpectedMm();
        Card::Detail d{.name = L"Precipitation", .value = RainAmount(total, settings.weatherFahrenheit)};
        if (total < 0) {
            d.note = kUnknown;
            return d;
        }
        d.unit = settings.weatherFahrenheit ? L"in" : L"mm";
        const auto hours = std::span(w.hours).first(static_cast<size_t>(w.hourCount));
        const Snapshot::Hour& most = *std::ranges::max_element(hours, {}, [](const Snapshot::Hour& h) { return std::pair{h.precipMm, std::max(h.chanceRain, h.chanceSnow)}; });
        const std::wstring what = most.chanceSnow > most.chanceRain ? L"Snow" : L"Rain";
        if (total > 0) {
            bool alike = false, wet = false;   // another hour has about as much
            int spells = 0;
            for (const Snapshot::Hour& h : hours) {
                alike |= &h != &most && most.precipMm < 1.25 * h.precipMm + 0.05;
                const bool was = std::exchange(wet, h.precipMm > 0.05);
                spells += wet && !was;
            }
            d.note = !alike ? what + L" heaviest at " + HourLabel(most.minutes, settings) : spells > 1 ? what + L" at times" : L"Steady " + ToLowerCopy(what);
        } else d.note = std::max(most.chanceRain, most.chanceSnow) < 20 ? L"None expected" : what + L" possible";
        return d;
    }

    static constexpr const wchar_t* kUnknown = L"Not available";   // beside a detail's name, in place of its number

    // An old reading stays, with its age, when no newer one can be had. Some of its forecast is still to come.
    static constexpr double kOldSec = kHourSec, kTooOldSec = 12 * kHourSec;

    static std::wstring DegreesFrom(double c, bool imperial) {
        return c < -100 ? std::wstring() : std::to_wstring(int(std::lround(imperial ? FahrenheitFrom(c) : c))) + L"\x00B0";
    }
    static IslandWeather::DayPhase PhaseAt(const Snapshot& w, int minutes) {
        using IslandWeather::DayPhase;
        const int m = minutes % kDayMin;
        if (w.sunriseMin < 0 || w.sunsetMin <= w.sunriseMin) return m < 360 || m >= 1110 ? DayPhase::Night : DayPhase::Day;
        if (m < w.sunriseMin - 30 || m > w.sunsetMin + 30) return DayPhase::Night;
        if (std::abs(m - w.sunriseMin) <= 30) return DayPhase::Sunrise;
        return std::abs(m - w.sunsetMin) <= 30 ? DayPhase::Sunset : DayPhase::Day;
    }
    // `look`: of the weather now.
    HourView HourOf(const Snapshot& w, const Snapshot::Hour& h, const IslandWeather::Look& look, const Settings& settings) {
        IslandWeather::Conditions c;
        c.code = h.code;
        c.precipMm = h.precipMm;
        HourView hv;
        hv.look = look;
        hv.look.phase = PhaseAt(w, h.minutes);
        hv.look.condition = IslandWeather::Classify(c);
        hv.time = HourLabel(h.minutes, settings);
        hv.temp = DegreesFrom(settings.weatherFeelsLike && h.feelsC > -200 ? h.feelsC : h.tempC, settings.weatherFahrenheit);
        hv.readings = Readings({h.uvIndex, h.humidityPct, h.visibilityKm, h.pressureHpa}, settings.weatherFahrenheit);
        const int chance = std::max(h.chanceRain, h.chanceSnow);
        if (chance >= 20) hv.chance = std::to_wstring(chance) + L"%";
        hv.minutes = h.minutes;
        hv.chanceRain = h.chanceRain;
        hv.chanceSnow = h.chanceSnow;
        hv.precipMm = h.precipMm;
        hv.amount = RainAmount(h.precipMm < 0 ? -1 : 3.0 * h.precipMm, settings.weatherFahrenheit);   // these add up to the total
        hv.windKmph = h.windKmph;
        hv.gustKmph = h.gustKmph;
        return hv;
    }
    // Sunrise and sunset fall between the hours: their exact time, the symbol, and the word where the temperature goes.
    void AddSunTimes(Card& v, const Snapshot& w, const Settings& settings) {
        if (v.hours.empty() || w.sunriseMin < 0 || w.sunsetMin <= w.sunriseMin) return;
        const int nowMin = MinutesOf(w);
        const int lastMin = v.hours.back().minutes;
        for (int day = 0; day < 3; ++day) {
            for (int e = 1; e <= 2; ++e) {
                const int at = (e == 1 ? w.sunriseMin : w.sunsetMin) + day * kDayMin;
                if (at <= nowMin || at >= lastMin) continue;
                HourView ev;
                ev.look = v.look;
                ev.minutes = at;
                ev.event = e;
                ev.time = ClockLabel(at % kDayMin, settings);
                ev.temp = e == 1 ? L"Sunrise" : L"Sunset";
                v.hours.push_back(ev);
            }
        }
        std::ranges::stable_sort(v.hours, {}, &HourView::minutes);
    }

    // `age`: of the reading, in seconds.
    Card BuildCard(const AppState& state, const Settings& settings, bool hasWeather, double age) {
        Card v;
        v.waiting = state.weather->requestFailed ? L"Weather unavailable. Retrying..." : ReduceMotion() ? L"Loading weather" : L"";   // a spinner that stands still would look stuck
        v.hasData = hasWeather;
        if (!hasWeather) return v;
        Snapshot w = *state.weather;
        if (age >= kOldSec) {
            v.age = std::format(L"Updated {}h ago", static_cast<int>(age / kHourSec));
            w.ForgetHoursUntil(MinutesOf(w));
        }
        const bool imperial = settings.weatherFahrenheit;
        v.imperial = imperial;
        const IslandWeather::Look in = LookFor(w);
        v.look = in;
        v.city = w.city;
        v.temp = Degrees(w, settings.weatherFeelsLike, imperial);
        v.headline = Widen(IslandWeather::Headline(in.condition, in.phase));
        for (const auto& [name, at] : {std::pair{L"High: ", w.maxTempC}, {L"Low: ", w.minTempC}}) {
            if (at >= -100) v.highLow += (v.highLow.empty() ? L"" : L" \x00B7 ") + (name + DegreesFrom(at, imperial));
        }

        // What each of the other modes is about, as it is now.
        const auto now4 = Readings({w.uvIndex, w.humidityPct, w.visibilityKm, w.pressureHpa}, imperial);
        const auto speed = [imperial](double kmph) { return std::to_wstring(std::lround(imperial ? kmph * kMilesPerKm : kmph)); };
        const std::wstring perHour = imperial ? L"mph" : L"km/h";
        v.details[0] = RainOrSnow(w, settings);
        v.details[1] = {.name = L"Wind"};
        if (w.windKmph >= 0) {
            v.details[1].value = speed(w.windKmph);
            v.details[1].unit = perHour;
            v.details[1].aside = Widen(IslandWeather::WindFrom(w.windFromDeg));
        }
        if (w.gustKmph >= 0) v.details[1].note = L"Gusts " + speed(w.gustKmph) + L" " + perHour;

        const double uv = w.uvIndex, km = w.visibilityKm;
        v.details[2] = {.name = L"UV index", .value = now4[0].text,
                        .note = uv < 0 ? L"" : uv < 3 ? L"Low" : uv < 6 ? L"Moderate" : uv < 8 ? L"High" : uv < 11 ? L"Very high" : L"Extreme"};
        v.details[3] = {.name = L"Humidity", .value = now4[1].text};
        if (w.humidityPct >= 0) {
            v.details[3].note = L"Dew point " + DegreesFrom(IslandWeather::DewPointC(w.temperature.celsius, w.humidityPct), imperial);
        }
        v.details[4] = {.name = L"Visibility", .value = now4[2].text, .unit = km < 0 ? L"" : imperial ? L"mi" : L"km",
                        .note = km < 0 ? L"" : km < 1 ? L"Very poor" : km < 4 ? L"Poor" : km < 10 ? L"Fairly clear" : L"Clear"};
        v.details[5] = {.name = L"Pressure", .value = now4[3].text, .unit = w.pressureHpa < 0 ? L"" : imperial ? L"inHg" : L"hPa"};
        if (w.pressureHpa > 0 && w.hourCount > 1 && w.hours[1].pressureHpa > 0) {   // over the next hours
            const double change = w.hours[1].pressureHpa - w.pressureHpa;
            v.details[5].note = change >= 1.0 ? L"Rising" : change <= -1.0 ? L"Falling" : L"Steady";
        }

        for (Card::Detail& d : v.details) if (d.value.empty() && d.note.empty()) d.note = kUnknown;

        for (int i = 0; i < w.hourCount; ++i) v.hours.push_back(HourOf(w, w.hours[size_t(i)], in, settings));
        AddSunTimes(v, w, settings);
        return v;
    }

    // On the way from one unit or kind of temperature to the other, both cards show the same numbers. The large ones and
    // those in the strip count by themselves, as from page to page.
    static void ShareNumbers(Card& from, Card& to, float t) {
        CountNumbers(from.temp, to.temp, t), CountNumbers(from.highLow, to.highLow, t);
        for (size_t i = 0; i < to.details.size(); ++i) {
            CountNumbers(from.details[i].note, to.details[i].note, t);
            from.details[i].value = to.details[i].value;
        }
        from.imperial = to.imperial;
        for (size_t i = 0; i < std::min(from.hours.size(), to.hours.size()); ++i) {
            CountNumbers(from.hours[i].temp, to.hours[i].temp, t), CountNumbers(from.hours[i].amount, to.hours[i].amount, t);
            from.hours[i].readings = to.hours[i].readings;
        }
    }

    Presence wxSeen_;
    FigureUI::GlidingSwitch wxModes_;
    Animated wxHover_[kModes], wxPress_[kModes];
    int wxMode_ = 0, wxPrev_ = 0;
    Handover wxTurn_;
    double wxSwapAt_ = -10.0;
    GraphShape wxGraphLast_, wxGraphBefore_;   // one frame earlier: how fast it was going
    float wxDrawnFor_ = 0.0f, wxFrame_ = 0.0f;   // how long the last frame was, and what it was when the mode changed on the way
    GraphShape wxGraph_, wxGraphFrom_;   // as drawn last, and when the mode changed
    std::wstring wxFigure_, wxFigureFrom_;
    HourFigures wxHours_, wxHoursFrom_;
    UnitPlace wxUnit_;
    Decimals wxDecimals_;
    std::array<Animated, 6> wxHourEnds_, wxHourBars_;
    std::array<RollingText, 6> wxHourTimes_;
    EventSpot wxEventAt_;
    Card wxCard_, wxCardFrom_;   // as drawn last, and before the newest reading came
    std::tuple<bool, bool, double, bool, bool, std::wstring> wxReading_;
    double wxReadAt_ = -10.0;
    bool wxCounts_ = false;      // it is the same reading, in the other unit or as it feels
    bool wxRecounts_ = false;    // the numbers last changed with the unit, and not with the page
    double wxCountAt_ = -10.0;

    // The numbers go on from what they are now. `unit`: the one after the large number changes.
    void CountFrom(double now, bool unit) {
        wxCountAt_ = now;
        wxFigureFrom_ = wxFigure_;
        wxHoursFrom_ = wxHours_;
        if (unit) wxUnit_.Changes(), wxDecimals_.Changes();
    }

    void Draw(const AppState& state, D2D1_RECT_F rect, const Settings& settings, double now, float scale) {
        const double age = now - state.weather->lastUpdated;
        const bool hasWeather = state.weather->hasData && age < kTooOldSec;
        if (hasWeather) DrawAgainAt(now + kOldSec - std::fmod(std::max(age, 0.0), kOldSec));   // when its age changes
        rect.right = std::max(rect.right, rect.left + MediaLayout::kExpandedWidth * scale);
        rect.bottom = std::max(rect.bottom, rect.top + MediaLayout::kExpandedHeight * scale);
        Card view = BuildCard(state, settings, hasWeather, age);

        // The capsule springs to the chosen segment, the numbers count, the other texts crossfade, and the graph bends.
        const bool here = wxSeen_.Here();
        // A new reading while it is on screen fades in over the old one. In the other unit, or as it feels, its numbers count there.
        const std::tuple reading{hasWeather, state.weather->requestFailed && !hasWeather, state.weather->lastUpdated, settings.weatherFahrenheit, settings.weatherFeelsLike, view.age};
        if (const auto before = std::exchange(wxReading_, reading); before != reading) {
            const bool otherUnit = settings.weatherFahrenheit != std::get<3>(before);
            wxCounts_ = !ReduceMotion() && state.weather->lastUpdated == std::get<2>(before) && (otherUnit || settings.weatherFeelsLike != std::get<4>(before));
            if (here && wxCounts_ && otherUnit) {
                wxRecounts_ = true;
                CountFrom(now, wxMode_ > 0 && wxFigure_ != view.details[static_cast<size_t>(wxMode_) - 1].value);
            }
            wxCardFrom_ = std::move(wxCard_);
            wxReadAt_ = here ? now : -10.0;
        }
        const int chosen = ShownMode(settings);
        if (chosen != wxMode_) {
            const float mix = wxPrev_ == wxMode_ ? 1.0f : std::clamp(MotionSince(wxSwapAt_, now) / Change::kSec, 0.0f, 1.0f);
            wxTurn_.Turn(wxMode_, chosen, mix);
            wxFrame_ = here && mix < 1.0f ? wxDrawnFor_ : 0.0f;   // at rest there is no speed to keep
            wxGraphBefore_ = wxGraphLast_;
            wxPrev_ = here ? wxTurn_.before : chosen;
            wxMode_ = chosen;
            wxSwapAt_ = now;
            wxRecounts_ = false;
            CountFrom(now, here);
            wxGraphFrom_ = wxGraph_;   // it bends on from here, also when the last change was still under way
        }
        Chrome chrome;
        chrome.mode = wxMode_;
        wxModes_.Step(settings.weatherPages, chosen);
        chrome.modes = wxModes_.Look();
        chrome.prevMode = wxPrev_;
        chrome.turn = wxTurn_;
        chrome.figureFrom = wxFigureFrom_;
        chrome.hoursFrom = wxHoursFrom_;
        chrome.unit = &wxUnit_;
        chrome.decimals = &wxDecimals_;
        chrome.hourEnds = &wxHourEnds_;
        chrome.hourBars = &wxHourBars_;
        for (size_t i = 0; i < std::min(view.hours.size(), wxHourTimes_.size()); ++i) wxHourTimes_[i].Step(view.hours[i].time, TimeStyle(settings));
        chrome.hourTimes = &wxHourTimes_;
        chrome.eventAt = &wxEventAt_;
        chrome.mix = std::clamp(MotionSince(wxSwapAt_, now) / Change::kSec, 0.0f, 1.0f);
        chrome.countMix = std::clamp(MotionSince(wxCountAt_, now) / Change::kSec, 0.0f, 1.0f);
        chrome.recounts = wxRecounts_ && wxMode_ > 0 && chrome.countMix < 1.0f;
        chrome.graphFrom = Further(wxGraphFrom_, wxGraphBefore_, Change::Onward(chrome.mix, wxFrame_));
        if (std::min(chrome.mix, chrome.countMix) < 1.0f) KeepAnimating();
        const int hovered = g_store.pointer.Hovered(HitKind::WeatherSegment);
        const int pressed = g_store.pointer.Pressed(HitKind::WeatherSegment);
        for (int i = 0; i < kModes; ++i) {
            chrome.hover[i] = PointerMotion::Hover(wxHover_[i], hovered == i);
            chrome.press[i] = PointerMotion::Press(wxPress_[i], pressed == i);
        }

        const auto draw = [&](const Card& card, Chrome& with, float much) {
            if (card.hasData || !card.waiting.empty()) DrawCard(core_.IslandUiFor(settings, scale), rect, card, with);
            else if (!ReduceMotion()) DrawSpinner(core_, rect, 1.0f, much, now, scale);
        };
        const float read = FadeIn(MotionSince(wxReadAt_, now), Fades::kSlowIn);
        if (read < 1.0f) {
            KeepAnimating();
            Chrome old = chrome;   // with copies of what moves, which is only to move once in a frame
            UnitPlace unit = wxUnit_;
            Decimals decimals = wxDecimals_;
            std::array<Animated, 6> hourEnds = wxHourEnds_, hourBars = wxHourBars_;
            EventSpot eventAt = wxEventAt_;
            old.unit = &unit, old.decimals = &decimals, old.hourEnds = &hourEnds, old.hourBars = &hourBars, old.eventAt = &eventAt;
            Card from = wxCardFrom_;
            old.leaves = wxRecounts_ && wxMode_ > 0;
            if (wxCounts_) ShareNumbers(from, view, SpringCurve(MotionSince(wxReadAt_, now), Change::kSpring));
            const RenderCore::Fade fade(core_, 1.0f - read);
            draw(from, old, 1.0f - read);
        }
        {
            const RenderCore::FadeOver fade(core_, read);
            draw(view, chrome, read);
        }
        wxCard_ = std::move(view);
        wxGraphLast_ = std::exchange(wxGraph_, chrome.graph), wxDrawnFor_ = g_frame.dt;
        wxFigure_ = chrome.figure;
        wxHours_ = chrome.hoursNow;

        // The switch's segments, with a little slop above and below the capsule.
        if (!wxCard_.hasData || settings.weatherPages.size() < 2) return;
        const float right = rect.right - IslandSpacing::kEdge * scale, half = 0.5f * chrome.modes.segment * scale;
        const float middle = rect.top + (IslandSpacing::kEdge - IslandSpacing::kTextLead + kSwitchY) * scale, high = (0.5f * FigureUI::kSwitchHeight + 4.0f) * scale;
        for (const auto& [mode, place, seen] : chrome.modes.segments) {
            if (!std::ranges::contains(settings.weatherPages, mode)) continue;   // it is on its way out
            const D2D1_POINT_2F at{right - place * scale, middle};
            core_.AddHit(HitKind::WeatherSegment, mode, D2D1::RectF(at.x - half, at.y - high, at.x + half, at.y + high), 0, RenderCore::Round(at, half - 2.0f * scale));
        }
    }

};

}
