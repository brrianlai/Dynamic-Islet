namespace Weather {

// The weather tab (current conditions and forecast).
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

    // Rain alert for the collapsed island: "Rain 3 PM" (or "Snow 3 PM") when a forecast
    // slot in the next four hours is likely wet and it is dry now. wttr.in forecasts in
    // 3-hour steps, so this names the hour rather than counting minutes. Empty: no alert.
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

    // The weather symbol, sized to `box` (the collapsed island's icon).
    void DrawSymbol(D2D1_RECT_F box, const IslandWeather::Look& in, const Settings& settings) {
        IslandUI::Symbol(core_.IslandUiFor(settings, 1.0f), box, in);
    }

    // UV index, humidity, visibility and pressure, as they come from wttr.in (< 0: unknown): what to write, and how high it
    // sits on its graph.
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

    // How much rain or snow is expected in the hours of the strip, and when most of it falls if one of them stands out.
    Card::Detail RainOrSnow(const Snapshot& w, const Settings& settings) {
        const double total = w.ExpectedMm();
        Card::Detail d{.name = L"Precipitation", .value = RainAmount(total, settings.weatherFahrenheit)};
        if (total < 0) {
            d.note = kUnknown;
            return d;
        }
        d.unit = settings.weatherFahrenheit ? L"in" : L"mm";
        const auto most = std::max_element(w.hours.begin(), w.hours.begin() + w.hourCount, [](const auto& a, const auto& b) {
            return std::pair{a.precipMm, std::max(a.chanceRain, a.chanceSnow)} < std::pair{b.precipMm, std::max(b.chanceRain, b.chanceSnow)};
        });
        const std::wstring what = most->chanceSnow > most->chanceRain ? L"Snow" : L"Rain";
        if (total > 0) {
            bool alike = false, wet = false;   // another hour has about as much
            int spells = 0;
            for (auto h = w.hours.begin(); h != w.hours.begin() + w.hourCount; ++h) {
                alike |= h != most && most->precipMm < 1.25 * h->precipMm + 0.05;
                const bool was = std::exchange(wet, h->precipMm > 0.05);
                spells += wet && !was;
            }
            d.note = !alike ? what + L" heaviest at " + HourLabel(most->minutes, settings) : spells > 1 ? what + L" at times" : L"Steady " + ToLowerCopy(what);
        } else d.note = std::max(most->chanceRain, most->chanceSnow) < 20 ? L"None expected" : what + L" possible";
        return d;
    }

    static constexpr const wchar_t* kUnknown = L"Not available";   // beside a detail's name, in place of its number

    // An old reading stays, with its age, when no newer one can be had. In that time, some of its forecast is still to come.
    static constexpr double kOldSec = kHourSec, kTooOldSec = 12 * kHourSec;

    // `age`: of the reading, in seconds.
    Card BuildCard(const AppState& state, const Settings& settings, bool hasWeather, double age) {
        using IslandWeather::DayPhase;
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
        const auto deg = [imperial](double c) {
            return c < -100 ? std::wstring() : std::to_wstring(int(std::lround(imperial ? c * 9.0 / 5.0 + 32.0 : c))) + L"\x00B0";
        };
        const IslandWeather::Look in = LookFor(w);
        v.look = in;
        v.city = w.city;
        v.temp = Degrees(w, settings.weatherFeelsLike);
        v.headline = Widen(IslandWeather::Headline(in.condition, in.phase));
        for (const auto& [name, at] : {std::pair{L"H:", w.maxTempC}, {L"L:", w.minTempC}}) {
            if (at >= -100) v.highLow += (v.highLow.empty() ? L"" : L" ") + (name + deg(at));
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
            const double tempC = imperial ? (w.temperature - 32.0) * 5.0 / 9.0 : w.temperature;
            v.details[3].note = L"Dew point " + deg(IslandWeather::DewPointC(tempC, w.humidityPct));
        }
        v.details[4] = {.name = L"Visibility", .value = now4[2].text, .unit = km < 0 ? L"" : imperial ? L"mi" : L"km",
                        .note = km < 0 ? L"" : km < 1 ? L"Very poor" : km < 4 ? L"Poor" : km < 10 ? L"Fairly clear" : L"Clear"};
        v.details[5] = {.name = L"Pressure", .value = now4[3].text, .unit = w.pressureHpa < 0 ? L"" : imperial ? L"inHg" : L"hPa"};
        if (w.pressureHpa > 0 && w.hourCount > 1 && w.hours[1].pressureHpa > 0) {   // over the next hours
            const double change = w.hours[1].pressureHpa - w.pressureHpa;
            v.details[5].note = change >= 1.0 ? L"Rising" : change <= -1.0 ? L"Falling" : L"Steady";
        }

        for (Card::Detail& d : v.details) if (d.value.empty() && d.note.empty()) d.note = kUnknown;

        // The coming hours, each with its own condition.
        for (int i = 0; i < w.hourCount; ++i) {
            const Snapshot::Hour& h = w.hours[size_t(i)];
            IslandWeather::Conditions c;
            c.code = h.code;
            c.precipMm = h.precipMm;
            const int m = h.minutes % kDayMin;
            const DayPhase phase =
                w.sunriseMin >= 0 && w.sunsetMin > w.sunriseMin
                    ? (m < w.sunriseMin - 30 || m > w.sunsetMin + 30 ? DayPhase::Night
                       : std::abs(m - w.sunriseMin) <= 30            ? DayPhase::Sunrise
                       : std::abs(m - w.sunsetMin) <= 30             ? DayPhase::Sunset
                                                                     : DayPhase::Day)
                    : (m < 360 || m >= 1110 ? DayPhase::Night : DayPhase::Day);
            HourView hv;
            hv.look = in;
            hv.look.phase = phase;
            hv.look.condition = IslandWeather::Classify(c);
            hv.time = HourLabel(h.minutes, settings);
            hv.temp = deg(settings.weatherFeelsLike && h.feelsC > -200 ? h.feelsC : h.tempC);
            hv.readings = Readings({h.uvIndex, h.humidityPct, h.visibilityKm, h.pressureHpa}, imperial);
            const int chance = std::max(h.chanceRain, h.chanceSnow);
            if (chance >= 20) hv.chance = std::to_wstring(chance) + L"%";
            hv.minutes = h.minutes;
            hv.chanceRain = h.chanceRain;
            hv.chanceSnow = h.chanceSnow;
            hv.precipMm = h.precipMm;
            hv.amount = RainAmount(h.precipMm < 0 ? -1 : 3.0 * h.precipMm, imperial);   // these add up to the total
            hv.windKmph = h.windKmph;
            hv.gustKmph = h.gustKmph;
            v.hours.push_back(hv);
        }

        // Sunrise and sunset fall between the hours: their exact time,
        // the symbol, and the word where the temperature goes.
        if (!v.hours.empty() && w.sunriseMin >= 0 && w.sunsetMin > w.sunriseMin) {
            const int nowMin = MinutesOf(w);
            const int lastMin = v.hours.back().minutes;
            for (int day = 0; day < 3; ++day) {
                for (int e = 1; e <= 2; ++e) {
                    const int at = (e == 1 ? w.sunriseMin : w.sunsetMin) + day * kDayMin;
                    if (at <= nowMin || at >= lastMin) continue;
                    HourView ev;
                    ev.look = in;
                    ev.minutes = at;
                    ev.event = e;
                    ev.time = ClockLabel(at % kDayMin, settings);
                    ev.temp = e == 1 ? L"Sunrise" : L"Sunset";
                    v.hours.push_back(ev);
                }
            }
            std::stable_sort(v.hours.begin(), v.hours.end(),
                             [](const HourView& a, const HourView& b) { return a.minutes < b.minutes; });
        }

        return v;
    }

    Presence wxSeen_;
    Animated wxSel_, wxHover_[kModes], wxPress_[kModes];
    int wxMode_ = 0, wxPrev_ = 0;
    Handover wxTurn_;
    double wxSwapAt_ = -10.0;
    GraphShape wxGraphLast_, wxGraphBefore_;   // the same one frame earlier: how fast it was going
    float wxDrawnFor_ = 0.0f, wxFrame_ = 0.0f;   // how long the last frame was, and what it was when the mode changed on the way
    GraphShape wxGraph_, wxGraphFrom_;   // as it was drawn last, and when the mode changed
    std::wstring wxFigure_, wxFigureFrom_;
    HourFigures wxHours_, wxHoursFrom_;
    UnitPlace wxUnit_;
    Decimals wxDecimals_;
    std::array<Animated, 6> wxHourEnds_, wxHourBars_;
    EventSpot wxEventAt_;
    Card wxCard_, wxCardFrom_;   // as it was drawn last, and before the newest reading came
    std::tuple<bool, bool, double, bool, bool, std::wstring> wxReading_;
    double wxReadAt_ = -10.0;

    void Draw(const AppState& state, D2D1_RECT_F rect, const Settings& settings, double now, float scale) {
        const double age = now - state.weather->lastUpdated;
        const bool hasWeather = state.weather->hasData && age < kTooOldSec;
        if (hasWeather) DrawAgainAt(now + kOldSec - std::fmod(std::max(age, 0.0), kOldSec));   // when its age changes
        rect.right = std::max(rect.right, rect.left + MediaLayout::kExpandedWidth * scale);
        rect.bottom = std::max(rect.bottom, rect.top + MediaLayout::kExpandedHeight * scale);
        Card view = BuildCard(state, settings, hasWeather, age);

        // The mode switch: the capsule springs to the chosen segment, the numbers count, the other texts crossfade and the graph bends.
        const bool here = wxSeen_.Here();
        // A new reading while it is on screen comes in over the old one.
        const std::tuple reading{hasWeather, state.weather->requestFailed && !hasWeather, state.weather->lastUpdated, settings.weatherFahrenheit, settings.weatherFeelsLike, view.age};
        if (std::exchange(wxReading_, reading) != reading) {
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
            wxFigureFrom_ = wxFigure_;
            wxHoursFrom_ = wxHours_;
            if (here) wxUnit_.Changes(), wxDecimals_.Changes();
            wxGraphFrom_ = wxGraph_;   // it bends on from here, also when the last change was still under way
        }
        Chrome chrome;
        chrome.mode = wxMode_;
        chrome.tabs = settings.weatherTabs;
        const float at = static_cast<float>(std::find(chrome.tabs.begin(), chrome.tabs.end(), chosen) - chrome.tabs.begin());
        chrome.prevMode = wxPrev_;
        chrome.turn = wxTurn_;
        chrome.figureFrom = wxFigureFrom_;
        chrome.hoursFrom = wxHoursFrom_;
        chrome.unit = &wxUnit_;
        chrome.decimals = &wxDecimals_;
        chrome.hourEnds = &wxHourEnds_;
        chrome.hourBars = &wxHourBars_;
        chrome.eventAt = &wxEventAt_;
        chrome.mix = std::clamp(MotionSince(wxSwapAt_, now) / Change::kSec, 0.0f, 1.0f);
        chrome.graphFrom = Further(wxGraphFrom_, wxGraphBefore_, Change::Onward(chrome.mix, wxFrame_));
        if (chrome.mix < 1.0f) KeepAnimating();
        chrome.selPos = wxSel_.To(at, Springs::kPick);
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
            draw(wxCardFrom_, old, 1.0f - read);
        }
        {
            const RenderCore::Fade fade(core_, read);
            if (read < 1.0f) core_.FillRound(rect, 0.0f, SystemColor::kBackground);   // so what stays the same doesn't flicker
            draw(view, chrome, read);
        }
        wxCard_ = std::move(view);
        wxGraphLast_ = std::exchange(wxGraph_, chrome.graph), wxDrawnFor_ = g_frame.dt;
        wxFigure_ = chrome.figure;
        wxHours_ = chrome.hoursNow;

        // The switch's segments, with a little slop above and below the capsule.
        if (chrome.switchRect.right > chrome.switchRect.left) {
            const D2D1_RECT_F sw = chrome.switchRect;
            const int count = static_cast<int>(chrome.tabs.size());
            const float seg = (sw.right - sw.left) / count, pad = 4.0f * scale;
            for (int i = 0; i < count; ++i)
                core_.AddHit(HitKind::WeatherSegment, chrome.tabs[i],
                       D2D1::RectF(sw.left + seg * float(i), sw.top - pad, sw.left + seg * float(i + 1), sw.bottom + pad),
                             0, RenderCore::Round({sw.left + seg * (float(i) + 0.5f), (sw.top + sw.bottom) * 0.5f}, seg * 0.5f - 2.0f * scale));
        }
    }

};

}  // namespace Weather
