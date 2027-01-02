namespace Weather {

class View {
   public:
	explicit View(RenderCore& core) : core_(core), heading_(core, HitKind::Weather) {}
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

	static constexpr const wchar_t* kUnknown = L"Not available";   // beside a page's name, in place of its number

	static constexpr double kOldSec = kHourSec;   // from then on, a reading shows its age

	static std::wstring DegreesIn(const Temperature& t, bool imperial) { return t.Known() ? Degrees(t.In(imperial)) : std::wstring(); }
	// As LookFor does for now.
	static IslandWeather::DayPhase PhaseAt(const Snapshot& w, int minutes) {
		using IslandWeather::DayPhase;
		if (!std::isnan(w.lat) && !std::isnan(w.lon)) return IslandWeather::PhaseOf(IslandWeather::SolarPosition(w.lat, w.lon, UnixNowUtc() + 60.0 * (minutes - MinutesOf(w))));
		const int m = minutes % kDayMin;
		const SunTimes& sun = w.SunOn(minutes);
		if (sun.rise < 0 || sun.set <= sun.rise) return m < 360 || m >= 1110 ? DayPhase::Night : DayPhase::Day;
		if (m < sun.rise - 30 || m > sun.set + 30) return DayPhase::Night;
		if (std::abs(m - sun.rise) <= 30) return DayPhase::Sunrise;
		return std::abs(m - sun.set) <= 30 ? DayPhase::Sunset : DayPhase::Day;
	}
	// `look`: of the weather now.
	static IslandWeather::Look LookAt(const Snapshot& w, int code, double precipMm, int minutes, const IslandWeather::Look& look) {
		IslandWeather::Conditions c;
		c.code = code;
		c.precipMm = precipMm;
		IslandWeather::Look out = look;
		out.phase = PhaseAt(w, minutes);
		out.condition = IslandWeather::Classify(c);
		return out;
	}
	HourView HourOf(const Snapshot& w, const Snapshot::Hour& h, const IslandWeather::Look& look, const Settings& settings) {
		HourView hv;
		hv.look = LookAt(w, h.code, h.precipMm, h.minutes, look);
		hv.words = Widen(IslandWeather::Headline(hv.look.condition, hv.look.phase));
		hv.time = HourLabel(h.minutes, settings);
		hv.temp = DegreesIn(settings.weatherFeelsLike && h.feels.Known() ? h.feels : h.temp, settings.weatherFahrenheit);
		if (const int chance = std::max(h.chanceRain, h.chanceSnow); chance >= 20) hv.chance = std::to_wstring(chance) + L"%";
		hv.minutes = h.minutes;
		return hv;
	}
	// Sunrise and sunset fall between the hours: their exact time, the symbol, and the word where the temperature goes.
	// In the far north, the sun may set after midnight, before it rises, and on some days do only one of the two.
	std::vector<HourView> SunTimesOf(const Card& v, const Snapshot& w, const Settings& settings) {
		std::vector<HourView> out;
		if (v.hours.empty()) return out;
		const int nowMin = MinutesOf(w);
		const int lastMin = v.hours.back().minutes;
		for (int day = 0; day < static_cast<int>(w.sun.size()); ++day) {
			for (int e = 1; e <= 2; ++e) {
				const SunTimes& sun = w.sun[static_cast<size_t>(day)];
				const int minute = e == 1 ? sun.rise : sun.set, at = minute + day * kDayMin;
				if (minute < 0 || at <= nowMin || at >= lastMin) continue;
				HourView ev;
				ev.look = v.look;
				ev.minutes = at;
				ev.event = e;
				ev.time = ClockLabel(at % kDayMin, settings);
				ev.temp = ev.words = e == 1 ? L"Sunrise" : L"Sunset";
				out.push_back(ev);
			}
		}
		return out;
	}
	static std::vector<DayView> DaysOf(const Snapshot& w, const IslandWeather::Look& look, bool imperial) {
		std::vector<DayView> out;
		const int first = std::max(0, MinutesOf(w) / kDayMin);   // it may be past midnight since, or the PC's date was set back
		const int64_t today = w.day < 0 ? TimeThere(w.utcOffsetMin).day : w.day;   // when it was read
		float coldest = 1e9f, warmest = -1e9f;
		for (int i = first; i < w.dayCount; ++i) {
			const Day& day = w.days[static_cast<size_t>(i)];
			if (!day.high.Known() || !day.low.Known()) break;
			coldest = std::min(coldest, day.low.celsius), warmest = std::max(warmest, day.high.celsius);
			DayView v{.low = DegreesIn(day.low, imperial), .high = DegreesIn(day.high, imperial)};
			v.name = i == first ? L"Today" : WeekdayShort(static_cast<int>((today + i + 1) % 7));   // days are counted from a Monday
			if (day.chance >= 20) v.chance = std::to_wstring(day.chance) + L"%";
			v.look = LookAt(w, day.code, -1, i * kDayMin + kDayMin / 2, look);
			v.look.phase = IslandWeather::DayPhase::Day;
			v.from = day.low.celsius, v.to = day.high.celsius;
			out.push_back(std::move(v));
		}
		const float range = std::max(1.0f, warmest - coldest);
		for (DayView& v : out) v.from = (v.from - coldest) / range, v.to = (v.to - coldest) / range;
		return out;
	}

	// What is expected in the hours that show, and when most of it falls if one of them stands out.
	Detail RainOrSnow(const Snapshot& w, const Settings& settings) {
		const double total = w.ExpectedMm(kColumns - 1);
		Detail d{.figure = {.value = RainAmount(total, settings.weatherFahrenheit)}};
		if (total < 0) return d;
		d.figure.unit = settings.weatherFahrenheit ? L"in" : L"mm";
		const auto hours = std::span(w.hours).first(static_cast<size_t>(std::min(w.hourCount, kColumns - 1)));
		d.over = std::format(L"Next {} hours", 3 * hours.size());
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
	// Every page's reading at an hour. `rises`: by how much the pressure goes up after it, or NAN.
	static std::array<Detail, kModes> DetailsAt(const Snapshot::Hour& h, double rises, bool imperial) {
		std::array<Detail, kModes> out;
		const auto whole = [](double x) { return std::to_wstring(std::lround(x)); };
		const auto speed = [&](double kmph) { return whole(imperial ? kmph * kMilesPerKm : kmph); };
		const std::wstring perHour = imperial ? L"mph" : L"km/h";
		if (h.precipMm >= 0) {
			Detail& d = out[1];
			d.snow = h.chanceSnow > std::max(h.chanceRain, 0);
			d.figure = {.value = RainAmount(3.0 * h.precipMm, imperial), .unit = imperial ? L"in" : L"mm"};   // these add up to the total
			d.level = PrecipLevel(h.precipMm);
			d.note = d.level <= 0.0f ? L"Dry" : std::wstring(h.precipMm < kModerate ? L"Light " : h.precipMm < kHeavy ? L"Moderate " : L"Heavy ") + (d.snow ? L"snow" : L"rain");
		}
		if (h.windKmph >= 0) {
			out[2].figure = {speed(h.windKmph), perHour, Widen(IslandWeather::WindFrom(h.windFromDeg))};
			out[2].level = static_cast<float>(h.windKmph), out[2].area = static_cast<float>(h.gustKmph);   // AddDetails fits them to the graph
		}
		if (h.gustKmph >= 0) out[2].note = L"Gusts " + speed(h.gustKmph) + L" " + perHour;
		const auto level = [](double x) { return static_cast<float>(std::clamp(x, 0.0, 1.0)); };
		if (const double uv = h.uvIndex; uv >= 0) {
			out[3] = {.figure = {.value = whole(uv)}, .note = uv < 3 ? L"Low" : uv < 6 ? L"Moderate" : uv < 8 ? L"High" : uv < 11 ? L"Very high" : L"Extreme", .level = level(uv / 11.0)};
		}
		if (h.humidityPct >= 0) {
			out[4] = {.figure = {.value = whole(h.humidityPct) + L"%"}, .level = level(h.humidityPct / 100.0)};
			if (h.temp.Known()) out[4].note = L"Dew point " + DegreesIn({static_cast<float>(IslandWeather::DewPointC(h.temp.celsius, h.humidityPct))}, imperial);
		}
		if (const double km = h.visibilityKm; km >= 0) {
			out[5] = {.figure = {whole(imperial ? km * kMilesPerKm : km), imperial ? L"mi" : L"km"},
					  .note = km < 1 ? L"Very poor" : km < 4 ? L"Poor" : km < 10 ? L"Fairly clear" : L"Clear", .level = level(km / 20.0)};
		}
		if (const double hpa = h.pressureHpa; hpa >= 0) {
			const long round = std::lround(hpa);
			out[6] = {.figure = {imperial ? std::format(L"{:.2f}", hpa / 33.8639) : round >= 1000 ? std::format(L"{},{:03}", round / 1000, round % 1000) : std::to_wstring(round), imperial ? L"inHg" : L"hPa"},
					  .level = level((hpa - 980.0) / 60.0)};
			if (!std::isnan(rises)) out[6].note = rises >= 1.0 ? L"Rising" : rises <= -1.0 ? L"Falling" : L"Steady";
		}
		return out;
	}
	void AddDetails(Card& v, const Snapshot& w, const Settings& settings) {
		std::vector<Snapshot::Hour> hours{{.minutes = MinutesOf(w), .temp = w.temperature, .precipMm = w.precipMm, .windKmph = w.windKmph, .gustKmph = w.gustKmph,
										   .windFromDeg = w.windFromDeg, .uvIndex = w.uvIndex, .humidityPct = w.humidityPct, .visibilityKm = w.visibilityKm, .pressureHpa = w.pressureHpa}};
		for (int i = 0; i < std::min(w.hourCount, kColumns - 1); ++i) hours.push_back(w.hours[static_cast<size_t>(i)]);
		hours[0].chanceSnow = v.look.condition.scene == IslandWeather::Scene::Snow ? 100 : -1;
		const auto rise = [&](size_t from, size_t to) {
			return to < hours.size() && hours[from].pressureHpa > 0 && hours[to].pressureHpa > 0 ? hours[to].pressureHpa - hours[from].pressureHpa : NAN;
		};
		for (size_t i = 0; i < hours.size(); ++i) {
			v.times.push_back(i ? HourLabel(hours[i].minutes, settings) : L"Now");
			// Over the next hours, and at the end over the last ones.
			const double rises = i == 0 && hours.size() > 2 ? rise(0, 2) : i + 1 < hours.size() ? rise(i, i + 1) : i ? rise(i - 1, i) : NAN;
			std::array<Detail, kModes> at = DetailsAt(hours[i], rises, settings.weatherFahrenheit);
			for (size_t page = 1; page < at.size(); ++page) {
				at[page].over = i || v.age.empty() ? v.times[i] : v.age;
				if (at[page].figure.value.empty()) at[page].note = kUnknown;
				v.details[page].push_back(std::move(at[page]));
			}
		}
		// How hard it rains now, and not how much falls in three hours.
		if (Detail& at = v.details[1][0]; w.precipMm >= 0) at.figure = {.value = RainAmount(w.precipMm, settings.weatherFahrenheit), .unit = settings.weatherFahrenheit ? L"in/h" : L"mm/h"};
		v.expected = RainOrSnow(w, settings);
		if (v.expected.figure.value.empty()) v.expected = v.details[1][0];   // without a forecast, there is only now
		if (!v.age.empty()) v.expected.over = v.age;
		float fastest = 10.0f;
		for (const Detail& d : v.details[2]) fastest = std::max({fastest, d.level, d.area});
		for (Detail& d : v.details[2]) {
			if (d.level >= 0.0f) d.level /= fastest;
			if (d.area >= 0.0f) d.area /= fastest;
		}
		for (const HourView& sun : SunTimesOf(v, w, settings)) {
			const size_t after = static_cast<size_t>(std::ranges::upper_bound(hours, sun.minutes, {}, &Snapshot::Hour::minutes) - hours.begin()) - 1;
			if (after + 1 < hours.size()) v.suns.emplace_back(sun.event, after);
		}
	}

	// "7:10" and "PM", in the order and with the words that Windows has for them.
	static Figure ClockFigure(int minutes, const Settings& settings) {
		const SYSTEMTIME time{.wYear = 2026, .wMonth = 1, .wDay = 1, .wHour = WORD(minutes / 60 % 24), .wMinute = WORD(minutes % 60)};
		const auto written = [&](bool amPm) { return FormatIslandTime(time, settings.clockFollowSystem, settings.use24HourClock, false, amPm); };
		const std::wstring bare = written(false);
		std::wstring rest = written(true);
		if (const size_t at = rest.find(bare); at != rest.npos) rest.erase(at, bare.size());
		return {.value = bare, .unit = std::wstring(Trimmed(rest))};
	}
	static constexpr double kHorizon = -0.833;   // the sun's height as it rises and sets, in degrees
	// Its height every quarter of an hour, through today and tomorrow.
	using SunPath = std::array<double, 2 * SunView::kSteps + 1>;
	// `midnight`: in Unix seconds.
	const SunPath& SunFrom(double midnight, double lat, double lon) {
		if (const std::array key{midnight, lat, lon}; std::exchange(sunKey_, key) != key) {
			for (size_t i = 0; i < sunPath_.size(); ++i) sunPath_[i] = IslandWeather::SolarPosition(lat, lon, midnight + static_cast<double>(i) * kDaySec / SunView::kSteps).elevation;
		}
		return sunPath_;
	}
	// One curve, up from midnight and down to the next. The sun is lowest some time around midnight, not right at it, so the
	// curve would turn up again at its ends. The nights are stretched or squeezed for it to be lowest there, and the day stays as it is.
	static void ShapeSunPath(SunView& sun, const SunPath& twoDays) {
		constexpr int kSteps = SunView::kSteps;
		const auto path = std::span(twoDays).first<kSteps + 1>();
		const auto indexOf = [&](auto it) { return static_cast<int>(it - path.begin()); };
		const int noon = indexOf(std::ranges::max_element(path)), lowest = indexOf(std::ranges::min_element(path));
		const int off = lowest < noon ? lowest : lowest - kSteps;   // from midnight
		int rise = noon, set = noon;   // without one, it goes for the whole way
		if (path[static_cast<size_t>(noon)] > kHorizon) {
			while (rise > 0 && path[static_cast<size_t>(rise - 1)] > kHorizon) --rise;
			while (set < kSteps && path[static_cast<size_t>(set + 1)] > kHorizon) ++set;
			if (rise == 0) rise = noon;
			if (set == kSteps) set = noon;
		}
		// Above the horizon. What is beyond this day is as on this one.
		const auto highAt = [&](double at) {
			const double in = at < 0.0 ? at + kSteps : at > kSteps ? at - kSteps : at;
			const size_t i = std::min(static_cast<size_t>(in), static_cast<size_t>(kSteps - 1));
			return std::lerp(path[i], path[i + 1], in - static_cast<double>(i)) - kHorizon;
		};
		std::array<double, kSteps + 1> high;
		for (int i = 0; i <= kSteps; ++i) {
			double at = i;
			if (i < rise) at = std::max(at + off * std::pow(1.0 - at / rise, 2.0), static_cast<double>(off));
			else if (i > set) at = std::min(at + off * std::pow((at - set) / (kSteps - set), 2.0), static_cast<double>(off + kSteps));
			high[static_cast<size_t>(i)] = highAt(at);
		}
		const double top = std::max(*std::ranges::max_element(high), 0.0), depth = std::max(-*std::ranges::min_element(high), 0.0), whole = std::max(top + depth, 1.0);
		for (size_t i = 0; i < high.size(); ++i) sun.heights[i] = static_cast<float>(std::clamp((high[i] + depth) / whole, 0.0, 1.0));
		sun.horizon = static_cast<float>(depth / whole);
	}
	struct SunEvent { int wait = 0; bool rises = false; };   // in how many minutes
	// As the forecast has it. The path, which it agrees with to some minutes, has what the forecast lacks.
	// None within a day: in the far north and south, there may be nothing for months. `now` counts on from the midnight before its first day.
	static std::optional<SunEvent> NextSunEvent(const std::array<SunTimes, 3>& forecast, const SunPath& path, int now) {
		constexpr int kApart = 60;
		std::vector<SunEvent> known;   // also those that have passed
		for (int day = 0; day < static_cast<int>(forecast.size()); ++day) {
			const SunTimes& times = forecast[static_cast<size_t>(day)];
			if (times.rise >= 0) known.push_back({times.rise + day * kDayMin - now, true});
			if (times.set >= 0) known.push_back({times.set + day * kDayMin - now, false});
		}
		std::optional<SunEvent> next;
		const auto comes = [&](const SunEvent& e) { if (e.wait > 0 && (!next || e.wait < next->wait)) next = e; };
		for (const SunEvent& e : known) if (e.wait < kDayMin + kApart) comes(e);
		for (const SunEvent& e : OnPath(path, (now % kDayMin + kDayMin) % kDayMin)) {
			if (std::ranges::none_of(known, [&](const SunEvent& k) { return k.rises == e.rises && std::abs(k.wait - e.wait) <= kApart; })) comes(e);
		}
		return next;
	}
	// The rises and sets of the path within a day from `today`, in minutes.
	static std::vector<SunEvent> OnPath(const SunPath& path, int today) {
		constexpr int kStepMin = kDayMin / SunView::kSteps;
		std::vector<SunEvent> events;
		for (int step = today / kStepMin, last = step + SunView::kSteps; step <= last; ++step) {
			const double from = path[static_cast<size_t>(step)], to = path[static_cast<size_t>(step) + 1];
			if ((from > kHorizon) == (to > kHorizon)) continue;
			events.push_back({static_cast<int>(std::lround((step + (kHorizon - from) / (to - from)) * kStepMin)) - today, to > kHorizon});
		}
		return events;
	}
	// Without a next event. Half a day on, as the path may cross the horizon some minutes after the forecast's last rise or set.
	static bool StaysUp(const SunPath& path, int today) {
		return path[static_cast<size_t>(today * SunView::kSteps / kDayMin + SunView::kSteps / 2)] > kHorizon;
	}
	void AddSun(Card& v, const Snapshot& w, const Settings& settings) {
		SunView& sun = v.sun;
		const int now = MinutesOf(w), today = MinutesNow(w.utcOffsetMin);
		sun.now.over = v.age;
		sun.place = static_cast<float>(today) / kDayMin;
		for (size_t i = 0; i < sun.times.size(); ++i) sun.times[i] = HourLabel(static_cast<int>(i) * 6 * 60, settings);
		if (std::isnan(w.lat) || std::isnan(w.lon)) return void(sun.now.note = kUnknown);

		// Places are whole quarters of an hour apart, so the two clocks read here may be a minute apart.
		const auto& path = SunFrom(std::round((UnixNowUtc() / 60.0 - today) / 15.0) * 15.0 * 60.0, w.lat, w.lon);
		ShapeSunPath(sun, path);
		for (int hour = 0; hour <= SunView::kHours; ++hour) {
			const double height = path[static_cast<size_t>(hour * SunView::kSteps / SunView::kHours)];
			const long degrees = std::lround(std::fabs(height));
			sun.hours.push_back({.figure = ClockFigure(hour * 60, settings), .over = height > kHorizon ? L"Sun is up" : L"Sun is down",
								 .note = std::format(L"{}\u00B0 {}", degrees, height < 0.0 ? L"below" : L"high")});
		}

		if (const auto next = NextSunEvent(w.sun, path, now)) {
			sun.now.figure = ClockFigure((today + next->wait) % kDayMin, settings);
			sun.now.note = (next->rises ? L"Sunrise in " : L"Sunset in ") + FormatSpan(next->wait);
		} else {
			const bool up = StaysUp(path, today);
			sun.now.figure = {.value = up ? L"Up" : L"Down", .unit = L"all day"};
			sun.now.note = up ? L"No sunset today" : L"No sunrise today";
		}
		if (const SunTimes& times = w.SunOn(now); sun.now.over.empty() && times.rise >= 0 && times.set >= 0) {
			sun.now.over = FormatSpan(times.set - times.rise + (times.set < times.rise ? kDayMin : 0)) + L" of daylight";   // it may set after midnight
		}
	}

	// `age`: of the reading, in seconds.
	Card BuildCard(const AppState& state, const Settings& settings, double age) {
		Card v;
		v.hasData = true;
		Snapshot w = *state.weather;
		if (age >= kOldSec) {
			v.age = std::format(L"Updated {}h ago", static_cast<int>(age / kHourSec));
			w.ForgetHoursUntil(MinutesOf(w));
		}
		const bool imperial = settings.weatherFahrenheit;
		const IslandWeather::Look in = LookFor(w);
		v.look = in;
		v.city = w.city;
		v.temp.value = Degrees(w, settings.weatherFeelsLike, imperial);
		v.headline = Widen(IslandWeather::Headline(in.condition, in.phase));
		v.days = DaysOf(w, in, imperial);
		// That day may be over, in an old one.
		v.highLow = !v.age.empty() ? v.age : v.days.empty() ? L"" : L"H " + v.days[0].high + L" \x00B7 L " + v.days[0].low;
		for (int i = 0; i < w.hourCount; ++i) v.hours.push_back(HourOf(w, w.hours[static_cast<size_t>(i)], in, settings));
		AddDetails(v, w, settings);
		AddSun(v, w, settings);
		v.hours.append_range(SunTimesOf(v, w, settings));
		std::ranges::stable_sort(v.hours, {}, &HourView::minutes);
		return v;
	}

	BigFigure figure_;
	BendingGraph graph_;
	std::array<Animated, kColumns> bars_;   // of the precipitation, 0..1
	Animated column_;                       // where the dot or the light is

	void Draw(const AppState& state, const D2D1_RECT_F& rect, const Settings& settings, double now) {
		const Snapshot& w = *state.weather;
		const double age = now - w.lastUpdated;
		const bool has = HasReading(w, now), failed = !has && w.requestFailed;
		if (has) DrawAgainAt(now + kOldSec - std::fmod(std::max(age, 0.0), kOldSec));   // when its age changes
		const RenderCore::CardSpace space(core_.target_.Get(), rect);
		Ui& ui = core_.IslandUiFor(settings, 1.0f);
		if (has) TakeReading(state, settings, age, now);

		const int page = ShownMode(settings);
		const bool others = has && settings.weatherPages.size() > 1;
		heading_.Step(others, others && !g_store.tabs.choosing);
		const bool choosing = heading_.Choosing(), hasViews = has && page == 0 && !choosing && !card_.days.empty();
		const float views = Seen(views_, hasViews);
		name_.Step(has ? (page == 0 ? card_.city : kModeNames[page].label) : failed ? L"Weather" : L"");
		const float end = hasViews ? (others ? PageHeading::kArrowsLeft - 8.0f : kRight) - kViewsWidth : others && !choosing ? PageHeading::kArrowsLeft : kRight + 8.0f, room = PageHeading::Room(kLeft, end);
		const auto name = [&](const std::wstring& text, float alpha, float) {
			Text(ui, text, kHeadingPx, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(kLeft, kHeadingY - 12.0f, kLeft + room, kHeadingY + 12.0f), White(alpha));
		};
		const float wide = std::min(room, WidthOf(ui, name_.Text(), kHeadingPx, DWRITE_FONT_WEIGHT_SEMI_BOLD));
		heading_.DrawChoice(kLeft, wide, kHeadingY);
		name_.Draw(kHeadingPx, name);
		// Halfway between the name's button and the arrows. Without them, it is at the right. Leaving, it stays where it was.
		if (hasViews) {
			const float left = others ? 0.5f * (kLeft + wide + PageHeading::kChevronRoom + PageHeading::kArrowsLeft - kViewsWidth) : end;
			if (views > 0.003f) viewsLeft_.Travel(left, Springs::kSlide, 0.02f);
			else viewsLeft_ = left;
		}
		if (views > 0.003f) DrawViews(ui, views, hasViews);
		heading_.DrawArrows(kHeadingY);

		const float shown = Seen(shown_, has), open = heading_.PageShown();
		if (shown * open > 0.003f && card_.hasData) {
			const RenderCore::Fade fade(core_, shown * open);
			DrawPage(ui, page, has && !choosing, now);
		}
		heading_.DrawGrid(ui, settings.weatherPages, page, kHeadingY + 22.0f, [](int i) { return std::wstring(kModeNames[i].label); },
						  [&](int i, D2D1_POINT_2F at, float size, float ink) { DrawPageIcon(ui, i, at, size, ink); });

		const float waiting = Seen(waiting_, !has && !failed), lost = Seen(lost_, failed);
		if (waiting > 0.003f) {
			if (ReduceMotion()) Text(ui, L"Loading weather", 15, DWRITE_FONT_WEIGHT_SEMI_BOLD, kWhole, SystemColor::A(SystemColor::kSecondaryLabel, waiting), DWRITE_TEXT_ALIGNMENT_CENTER);   // a spinner that stands still would look stuck
			else DrawSpinner(core_, kWhole, waiting, waiting, now);
		}
		StepReload(w, now);
		if (lost > 0.003f) {
			const RenderCore::Fade fade(core_, lost);
			DrawReload(ui, w, settings, failed, age, now);
		}
	}

   private:
	static constexpr float kHeadingPx = 15.0f, kHeadingY = 29.5f, kFigureY = 65.0f;
	static constexpr float kViewsWidth = 118.0f;
	static constexpr D2D1_RECT_F kWhole{0.0f, 0.0f, kIslandWidth, kIslandHeight};

	// What comes and goes with a page: out first, and then in.
	static float Seen(Animated& a, bool on) { return SmoothStep01((a.To(on ? 1.0f : 0.0f, Springs::kChange) - 0.25f) / 0.75f); }

	// A new reading fades in over the old one. In the other unit, or as it feels, its numbers count there.
	void TakeReading(const AppState& state, const Settings& settings, double age, double now) {
		Card next = BuildCard(state, settings, age);
		const bool here = reads_.Here();
		const std::tuple reading{state.weather->lastUpdated, settings.weatherFahrenheit, settings.weatherFeelsLike, next.age};
		if (const auto before = std::exchange(reading_, reading); before != reading) {
			counts_ = !ReduceMotion() && std::get<0>(before) == std::get<0>(reading) && std::get<3>(before) == std::get<3>(reading);
			cardFrom_ = card_;
			++readings_;
			readAt_ = here && card_.hasData ? now : -10.0;
		}
		card_ = std::move(next);
	}
	// `draw(card)`: with what belongs to a reading.
	template <class DrawOne>
	void InReading(double now, const DrawOne& draw) {
		const float read = FadeIn(MotionSince(readAt_, now), Fades::kSlowIn);
		if (read >= 1.0f) return draw(card_);
		KeepAnimating();
		Card from = cardFrom_, to = card_;
		if (counts_) {
			const float t = SpringCurve(MotionSince(readAt_, now), Change::kSpring);
			CountNumbers(from.highLow, to.highLow, t);
			for (size_t i = 0; i < std::min(from.hours.size(), to.hours.size()); ++i) CountNumbers(from.hours[i].temp, to.hours[i].temp, t);
			for (size_t i = 0; i < std::min(from.days.size(), to.days.size()); ++i) CountNumbers(from.days[i].low, to.days[i].low, t), CountNumbers(from.days[i].high, to.days[i].high, t);
		}
		{
			const RenderCore::Fade fade(core_, 1.0f - read);
			draw(from);
		}
		const RenderCore::FadeOver fade(core_, read);
		draw(to);
	}

	// The words of another page, or of a new reading, fade in. Those of another hour are there at once, to keep up with the pointer.
	int PageOfReading(int page) const { return page + kModes * readings_; }

	// Which of the hours the pointer or the keys are on. -1: none.
	static int Pointed(int first, size_t count) {
		const int hovered = g_store.pointer.Hovered(HitKind::Weather);
		const Spot keys = g_store.keys.browsing ? g_store.keys.on.Value() : Spot{};
		const int hit = hovered >= 0 || keys.kind != HitKind::Weather ? hovered : keys.index;
		return hit >= first && hit < first + static_cast<int>(count) ? hit - first : -1;
	}

	void DrawPage(Ui& ui, int page, bool live, double now) {
		const bool strip = page == 0 && (!threeDays || card_.days.empty());
		const bool sun = page == kSunPage;
		const size_t count = page == 0 ? std::min<size_t>(card_.hours.size(), kColumns) : sun ? card_.sun.hours.size() : card_.times.size();
		const int first = sun ? PageHit::kDayPoint : PageHit::kPoint, pointed = live && (strip || page > 0) ? Pointed(first, count) : -1;
		const size_t at = static_cast<size_t>(std::max(pointed, 0));
		const HourView* hour = page == 0 && pointed >= 0 ? &card_.hours[at] : nullptr;
		const Detail* detail = page == 0 ? nullptr : sun ? (pointed < 0 ? &card_.sun.now : &card_.sun.hours[at]) : page == 1 && pointed < 0 ? &card_.expected : &card_.details[static_cast<size_t>(page)][at];
		figure_.Step(ui, detail ? detail->figure : hour && !hour->event ? Figure{.value = hour->temp} : card_.temp, PageOfReading(page));

		const auto middleOf = [&](size_t i) { return sun ? std::lerp(kLeft, kRight, static_cast<float>(i) / SunView::kHours) : ColumnMiddle(i, std::max<size_t>(count, 1)); };
		const float there = sun && pointed < 0 ? std::lerp(kLeft, kRight, card_.sun.place) : middleOf(at);
		if (sun) DrawAgainAt(now + 60.0 - std::fmod(UnixNowUtc(), 60.0));   // how long it still takes
		if (page == 0 && glow_ <= 0.01f) column_ = there;   // out of sight: nothing to come from
		else if (page > 0 || hour) column_.To(there, Springs::kPick, 0.02f);
		const float glow = std::clamp(glow_.To(hour ? 1.0f : 0.0f, Springs::kChange), 0.0f, 1.0f);
		if (glow > 0.003f) core_.FillRound(D2D1::RectF(column_ - 27.0f, 95.0f, column_ + 27.0f, 168.0f), 12.0f, White(Fill::kHover * glow));

		DrawGraphs(ui, page, static_cast<int>(at), now);
		const float end = figure_.Draw(ui, kFigureY);
		if (const float seen = Seen(nowSeen_, page == 0); seen > 0.003f) {
			const RenderCore::Fade fade(core_, seen);
			DrawWords(ui, hour, now);
		}
		if (const float seen = Seen(stripSeen_, strip); seen > 0.003f) {
			const RenderCore::Fade fade(core_, seen);
			DrawStrip(ui, now);
		}
		if (const float seen = Seen(daysSeen_, page == 0 && !strip); seen > 0.003f) {
			const RenderCore::Fade fade(core_, seen);
			InReading(now, [&](const Card& card) { DrawDays(ui, card); });
		}
		DrawNote(ui, page, detail, end);
		for (size_t i = 0; live && (strip || page > 0) && count > 1 && i < count; ++i) {
			const float half = (kRight - kLeft) * 0.5f / static_cast<float>(sun ? SunView::kHours : count), x = middleOf(i);
			core_.AddHit(HitKind::Weather, first + static_cast<int>(i), D2D1::RectF(x - half, 92.0f, x + half, 172.0f), 0, RenderCore::Outline{{x - 26.0f, 96.0f, x + 26.0f, 167.0f}, 11.0f});
		}
	}

	// What it is like, now or at the hour that is pointed at.
	void DrawWords(Ui& ui, const HourView* hour, double now) {
		constexpr float kBox = 22.0f, kGap = 6.0f;
		const float line = NoteY(ui);
		InReading(now, [&](const Card& card) {
			Text(ui, card.highLow, 12, kQuietWeight, D2D1::RectF(kRight - 180.0f, line - 27.0f, kRight, line - 9.0f), SystemColor::kSecondaryLabel,
				 DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
		});
		const int symbol = hour ? SymbolOf(*hour) : SymbolFor(card_.look);
		const std::wstring words = !hour ? card_.headline : hour->words + L" · " + hour->time;   // the time keeps its place at the right
		const std::wstring before = words_.Before();
		const int was = std::exchange(symbol_, symbol);
		words_.Step(words, readings_);
		if (words_.Before() != before) symbolBefore_ = was;
		words_.Draw(13.0f, [&](const std::wstring& text, float alpha, float) {
			const int which = text == words_.Text() ? symbol_ : symbolBefore_;
			Text(ui, text, 13, kQuietWeight, D2D1::RectF(kRight - 200.0f, line - 9.0f, kRight, line + 9.0f), White(alpha), DWRITE_TEXT_ALIGNMENT_TRAILING);
			SymbolById(ui, Around({kRight - WidthOf(ui, text, 13, kQuietWeight) - kGap - SymbolSize(which, kBox).width * 0.5f, line}, kBox * 0.5f), which, alpha);
		});
	}
	static int SymbolOf(const HourView& h) {
		return h.event ? static_cast<int>(h.event == 1 ? WeatherSymbols::Id::Sunrise : WeatherSymbols::Id::Sunset) : SymbolFor(h.look);
	}
	// The middle of a line of 13 px on the large number's baseline.
	static float NoteY(Ui& ui) { return kFigureY + BaselineFromMiddle(ui, kFigurePx, DWRITE_FONT_WEIGHT_SEMI_BOLD) - BaselineFromMiddle(ui, 13, kQuietWeight); }
	void DrawNote(Ui& ui, int page, const Detail* detail, float end) {
		over_.Step(detail ? detail->over : L"", PageOfReading(page));
		note_.Step(detail ? detail->note : L"", PageOfReading(page));
		if (std::exchange(notePage_, page) != page) {
			noteBefore_ = noteColor_, noteTint_ = 0.0f;
			if (page > 0) noteColor_ = AccentOf(page);
		}
		// The one that leaves keeps its color. If both say the same, it turns into the next.
		const float tint = std::clamp(noteTint_.To(1.0f, Springs::kChange), 0.0f, 1.0f);
		const float y = NoteY(ui), from = std::min(end + 10.0f, kRight - 60.0f);
		over_.Draw(12.0f, [&](const std::wstring& text, float alpha, float) {
			Text(ui, text, 12, kQuietWeight, D2D1::RectF(from, y - 27.0f, kRight, y - 9.0f), SystemColor::A(SystemColor::kSecondaryLabel, alpha), DWRITE_TEXT_ALIGNMENT_TRAILING);
		});
		note_.Draw(13.0f, [&](const std::wstring& text, float alpha, float) {
			Text(ui, text, 13, kQuietWeight, D2D1::RectF(from, y - 9.0f, kRight, y + 9.0f), SystemColor::A(text != note_.Text() ? noteBefore_ : note_.Rolls() ? noteColor_ : IslandUI::Mix(noteBefore_, noteColor_, tint), alpha), DWRITE_TEXT_ALIGNMENT_TRAILING);
		});
	}

	void DrawTime(Ui& ui, RollingText& rolling, const std::wstring& time, size_t i, size_t count, float y) {
		DrawTimeAt(ui, rolling, time, i, {ColumnMiddle(i, count), y}, DWRITE_TEXT_ALIGNMENT_CENTER);
	}
	void DrawTimeAt(Ui& ui, RollingText& rolling, const std::wstring& time, size_t i, D2D1_POINT_2F at, DWRITE_TEXT_ALIGNMENT to) {
		constexpr float kRoom = 28.0f;
		const TextCache::Row row(&rolling, static_cast<int64_t>(i));
		const float left = at.x - (to == DWRITE_TEXT_ALIGNMENT_LEADING ? 0.0f : to == DWRITE_TEXT_ALIGNMENT_TRAILING ? 2.0f * kRoom : kRoom);
		rolling.Step(time);
		rolling.Draw(11.5f, [&](const std::wstring& text, float alpha, float dy) {
			Text(ui, text, 11.5f, kQuietWeight, D2D1::RectF(left, at.y - 8.0f + dy, left + 2.0f * kRoom, at.y + 8.0f + dy), SystemColor::A(SystemColor::kSecondaryLabel, alpha), to);
		});
	}
	// The hours: the symbol is centered between time and temperature, together with the chance of rain if there is one.
	void DrawStrip(Ui& ui, double now) {
		const size_t count = std::min<size_t>(card_.hours.size(), kColumns);
		for (size_t i = 0; i < count; ++i) DrawTime(ui, stripTimes_[i], card_.hours[i].time, i, count, 106.0f);
		InReading(now, [&](const Card& card) {
			const size_t columns = std::min<size_t>(card.hours.size(), kColumns);
			for (size_t i = 0; i < columns; ++i) {
				const TextCache::Row row(&stripTimes_, static_cast<int64_t>(i));
				const HourView& h = card.hours[i];
				const float x = ColumnMiddle(i, columns), box = h.event ? 24.0f : 25.0f;
				const int symbol = SymbolOf(h);
				float y = 131.0f;
				if (!h.chance.empty()) {
					constexpr float kChanceHigh = 7.5f, kGap = 3.0f;
					const float height = SymbolSize(symbol, box).height, top = y - (height + kGap + kChanceHigh) * 0.5f, chance = top + height + kGap + kChanceHigh * 0.5f;
					y = top + height * 0.5f;
					Text(ui, h.chance, 10.5f, kQuietWeight, D2D1::RectF(x - 28.0f, chance - 7.0f, x + 28.0f, chance + 7.0f), kRainBlue, DWRITE_TEXT_ALIGNMENT_CENTER);
				}
				SymbolById(ui, Around({x, y}, box * 0.5f), symbol);
				Text(ui, h.temp, h.event ? 12.0f : 14.0f, h.event ? kQuietWeight : DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(x - 30.0f, 146.0f, x + 30.0f, 164.0f), White(1.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
			}
		});
	}
	// A bar for each goes from its low to its high, on the scale of all three.
	void DrawDays(Ui& ui, const Card& card) {
		constexpr float kBarLeft = 198.0f, kBarRight = 324.0f, kThick = 4.0f;
		for (size_t i = 0; i < card.days.size(); ++i) {
			const TextCache::Row row(&dayFill_, static_cast<int64_t>(i));
			const DayView& day = card.days[i];
			const float y = 108.0f + 24.5f * static_cast<float>(i);
			const auto text = [&](const std::wstring& s, float px, DWRITE_FONT_WEIGHT weight, float left, float right, const D2D1_COLOR_F& color, DWRITE_TEXT_ALIGNMENT to = DWRITE_TEXT_ALIGNMENT_LEADING) {
				Text(ui, s, px, weight, D2D1::RectF(left, y - 9.0f, right, y + 9.0f), color, to, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
			};
			text(day.name, 13, kQuietWeight, kLeft, 92.0f, White(Ink::kPrimary));
			SymbolById(ui, Around({111.0f, y}, 11.0f), SymbolFor(day.look));
			text(day.chance, 10.5f, kQuietWeight, 130.0f, 158.0f, kRainBlue);
			text(day.low, 13, kQuietWeight, 154.0f, 188.0f, SystemColor::kSecondaryLabel, DWRITE_TEXT_ALIGNMENT_TRAILING);
			text(day.high, 13, DWRITE_FONT_WEIGHT_SEMI_BOLD, 326.0f, kRight, White(1.0f), DWRITE_TEXT_ALIGNMENT_TRAILING);
			const Box track{kBarLeft, y - kThick * 0.5f, kBarRight, y + kThick * 0.5f};
			core_.FillRound(track, kThick * 0.5f, White(Fill::kButton));
			const D2D1_GRADIENT_STOP stops[] = {{0.0f, Accent::kCool}, {1.0f, Accent::kWarm}};
			Box bar = track;
			bar.left = std::min(std::lerp(track.left, track.right, day.from), track.right - kThick), bar.right = std::max(std::lerp(track.left, track.right, day.to), bar.left + kThick);
			if (ID2D1LinearGradientBrush* brush = core_.UseLinearGradient(dayFill_, stops, 2, {track.left, y}, {track.right, y})) {
				core_.target_->FillRoundedRectangle(D2D1::RoundedRect(bar, kThick * 0.5f, kThick * 0.5f), brush);
			}
		}
	}

	// Of its line, `high` above its foot.
	static D2D1_COLOR_F ColorAt(const GraphShape& g, float high) {
		return g.colors[static_cast<size_t>(std::lround(std::clamp(high / kGraphHigh, 0.0f, 1.0f) * (GraphShape::kColors - 1)))];
	}
	// `at`: the time that the dot or the light is on.
	void DrawGraphs(Ui& ui, int page, int at, double now) {
		// It bends from page to page. On the way to the first page, it fades as it is, with what is around it.
		const float seen = Seen(graphsSeen_, page > 0), rain = Seen(rainSeen_, page == 1);
		if (page > 0) graph_.Step(GraphOf(card_, graphPage_ = page));
		else if (seen > 0.003f) graph_.Step(GraphOf(card_, graphPage_));
		else graph_.Clear();
		// The bars stand on their own, without the line that the graphs have.
		if (seen <= 0.003f) {
			lineSeen_ = page > 1 ? 1.0f : 0.0f;
			for (Animated& bar : bars_) if (page == 1) bar = 0.0f;
			return;
		}
		if (page > 0) lineSeen_.To(page > 1 ? 1.0f : 0.0f, Springs::kChange);
		const RenderCore::Fade fade(core_, seen);
		const float dot = std::clamp(dot_.To((page > 1 || page == 0) && graph_.shape.alpha > 0.0f ? 1.0f : 0.0f, Springs::kChange), 0.0f, 1.0f) * std::min(1.0f, graph_.shape.alpha * 2.0f);
		if (graph_.shape.alpha > 0.0f) {
			const D2D1_POINT_2F on{column_, kFootY - HeightAt(graph_.shape, (column_ - kLeft) / (kRight - kLeft))};
			{
				std::optional<RenderCore::CutOut> gap;   // keeps the dot clear of the line
				if (dot > 0.0f) gap.emplace(core_, Around(on, 7.0f * dot), 7.0f * dot);
				DrawGraph(ui, graph_.shape, D2D1::RectF(kLeft, kFootY - kGraphHigh, kRight, kFootY));
			}
			if (dot > 0.003f) core_.FillCircle(on, 4.5f * dot, SystemColor::A(ColorAt(graph_.shape, kFootY - on.y), dot));
		}
		const float foot = kFootY - graph_.shape.foot;   // the sun's is the horizon
		if (ID2D1SolidColorBrush* line = core_.AcquireBrush(White(Fill::kLine * std::clamp<float>(lineSeen_, 0.0f, 1.0f)))) core_.target_->FillRectangle(D2D1::RectF(kLeft, foot - 0.35f, kRight, foot + 0.35f), line);
		const float ofDay = Seen(dayTimesSeen_, graphPage_ == kSunPage);
		if (const float ofHours = Seen(timesSeen_, graphPage_ != kSunPage); ofHours > 0.003f) {
			const RenderCore::Fade times(core_, ofHours);
			const size_t count = card_.times.size();
			for (size_t i = 0; i < count; ++i) DrawTime(ui, times_[i], card_.times[i], i, count, 159.0f);
			InReading(now, [&](const Card& card) {
				for (const auto& [event, after] : card.suns) {
					const float x = (ColumnMiddle(after, card.times.size()) + ColumnMiddle(after + 1, card.times.size())) * 0.5f;
					SymbolById(ui, Around({x, 158.5f}, 7.0f), static_cast<int>(event == 1 ? WeatherSymbols::Id::Sunrise : WeatherSymbols::Id::Sunset));
				}
			});
		}
		if (ofDay > 0.003f) {
			const RenderCore::Fade times(core_, ofDay);
			const size_t last = card_.sun.times.size() - 1;
			for (size_t i = 0; i <= last; ++i) {
				const float x = std::lerp(kLeft, kRight, static_cast<float>(i) / static_cast<float>(last));
				DrawTimeAt(ui, dayTimes_[i], card_.sun.times[i], i, {x, 159.0f}, i == 0 ? DWRITE_TEXT_ALIGNMENT_LEADING : i == last ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_CENTER);
			}
		}
		DrawBars(page, at, rain);
		DrawPeak(ui, at, rain);
	}
	// On tracks with a dot at each third (light, moderate, heavy), white for snow and blue for rain. They rise as the page fades
	// in and glide to a new reading. Leaving, they only fade. The one that is pointed at, or now, is lit.
	void DrawBars(int page, int at, float alpha) {
		const std::vector<Detail>& all = card_.details[1];
		constexpr float kHalf = 9.0f, kRound = 6.0f;
		// With the island's own corners.
		const auto fill = [&](const Box& box, float round, const D2D1_COLOR_F& color) {
			if (ID2D1SolidColorBrush* brush = core_.AcquireBrush(color)) core_.FillIslandShape(box, round, brush);
		};
		for (size_t i = 0; i < all.size(); ++i) {
			Animated& full = bars_[i];
			const float level = std::max(all[i].level, 0.0f);
			if (page == 1) {
				if (ReduceMotion()) full = level;
				else if (alpha <= 0.003f) full = 0.0f;   // still out of sight
				else full.To(level, Springs::kLevel);
			}
			const float lit = std::clamp(lit_[i].To(static_cast<int>(i) == at ? 1.0f : 0.0f, Springs::kQuick), 0.0f, 1.0f);
			if (alpha <= 0.003f) continue;
			const float x = ColumnMiddle(i, all.size());
			const Box track{x - kHalf, kFootY - kGraphHigh, x + kHalf, kFootY};
			fill(track, kRound, White((Fill::kCard + 0.09f * lit) * alpha));
			for (int k = 1; k <= 2; ++k) core_.FillCircle({x, track.bottom - track.H() * static_cast<float>(k) / 3.0f}, 1.2f, White(0.34f * alpha));
			if (full <= 0.0f) continue;
			const float high = std::max(3.0f * std::min(full / 0.08f, 1.0f), track.H() * full);
			fill(track.Bottom(high), std::min(kRound, high * 0.5f), SystemColor::A(all[i].snow ? White(1.0f) : Accent::kPrecipitation, (0.62f + 0.38f * lit) * alpha));
		}
	}
	// The highest bar's number stands over it, if there is one that is higher than the others. Not when that one is lit:
	// it is the large number then.
	void DrawPeak(Ui& ui, int at, float alpha) {
		const std::vector<Detail>& all = card_.details[1];
		const auto from = all.begin() + 1;   // now is a rate, and the others are amounts
		const auto most = std::max_element(from, all.end(), [](const Detail& a, const Detail& b) { return a.level < b.level; });
		const bool stands = most != all.end() && most->level > 0.0f && most - all.begin() != at && std::ranges::any_of(from, all.end(), [&](const Detail& d) { return d.level >= 0.0f && d.level < most->level - 0.02f; });
		if (stands) {
			const float x = ColumnMiddle(static_cast<size_t>(most - all.begin()), all.size()), y = kFootY - HeightOf(most->level) - 10.0f;
			if (peakSeen_ <= 0.003f) peakX_ = x, peakY_ = y;
			peakX_.Travel(x, Springs::kSlide, 0.05f), peakY_.Travel(y, Springs::kSlide, 0.05f);
			peak_.Step(most->figure.value);
		}
		const float seen = std::clamp(peakSeen_.To(stands ? 1.0f : 0.0f, Springs::kChange), 0.0f, 1.0f) * alpha;
		if (seen <= 0.003f) return;
		peak_.Draw(10.5f, [&](const std::wstring& text, float mix, float) {
			Text(ui, text, 10.5f, kQuietWeight, D2D1::RectF(peakX_ - 28.0f, peakY_ - 7.0f, peakX_ + 28.0f, peakY_ + 7.0f), White(Ink::kPrimary * mix * seen), DWRITE_TEXT_ALIGNMENT_CENTER);
		});
	}

	static void DrawPageIcon(Ui& ui, int page, D2D1_POINT_2F at, float size, float ink) {
		using Id = WeatherSymbols::Id;
		// How large each is to be to look as large as the others, for 14 px.
		static constexpr std::pair<Id, float> kIcons[kModes] = {{Id::CloudSunPlain, 18.2f}, {Id::Drop, 14.4f}, {Id::Wind, 14.0f}, {Id::SunMax, 17.7f},
																{Id::Humidity, 16.3f}, {Id::Eye, 18.2f}, {Id::Gauge, 15.9f}, {Id::Sunset, 17.5f}};
		const D2D1_COLOR_F white = White(ink);
		SymbolById(ui, Around(at, kIcons[page].second * size / 28.0f), static_cast<int>(kIcons[page].first), 1.0f, &white);
	}

	// "Hourly" or "3 days".
	void DrawViews(Ui& ui, float alpha, bool live) {
		const Box all{viewsLeft_, kHeadingY - PageHeading::kHeight * 0.5f, viewsLeft_ + kViewsWidth, kHeadingY + PageHeading::kHeight * 0.5f};
		core_.FillRound(all, all.H() * 0.5f, White(Fill::kCard * alpha));
		const float half = kViewsWidth * 0.5f, at = all.left + half * view_.To(threeDays ? 1.0f : 0.0f, Springs::kPick);
		core_.FillRound(D2D1::RectF(at + 2.0f, all.top + 2.0f, at + half - 2.0f, all.bottom - 2.0f), 12.0f, White(0.22f * alpha));
		for (const auto& [hit, label, left] : {std::tuple{PageHit::kHourly, L"Hourly", all.left}, {PageHit::kThreeDays, L"3 days", all.left + half}}) {
			const PageHeading::Touch touch = heading_.TouchOf(hit);
			const bool on = (hit == PageHit::kThreeDays) == threeDays;
			const Box box{left, all.top, left + half, all.bottom};
			if (!on && touch.hover > 0.003f) core_.FillRound(box.Inset(2.0f, 2.0f), 12.0f, White(Fill::kHover * touch.hover * alpha));
			Text(ui, label, 11.5f, kQuietWeight, box, White(Ink::kPrimary * (1.0f - Ink::kPressed * touch.press) * alpha), DWRITE_TEXT_ALIGNMENT_CENTER);
			if (live) core_.AddHit(HitKind::Weather, hit, box, 0, RenderCore::Pill(box.Inset(2.0f, 2.0f)));
		}
	}

	// After the button was clicked, it says for a moment that nothing has changed.
	void StepReload(const Snapshot& w, double now) {
		if (std::exchange(failures_, w.failures) != w.failures && reloading) {
			reloading = false;
			if (w.requestFailed) stillUntil_ = now + 3.0;
		}
		if (!w.requestFailed && reloading) reloading = false;
	}
	void DrawReload(Ui& ui, const Snapshot& w, const Settings& settings, bool live, double age, double now) {
		const D2D1_POINT_2F c{kIslandWidth * 0.5f, 74.0f};
		const PageHeading::Touch touch = heading_.TouchOf(PageHit::kReload);
		core_.FillButton(Around(c, 24.0f), 24.0f, White(Fill::kCard + (Fill::kLit - Fill::kCard) * touch.hover));
		const bool checking = live && (w.checking || reloading);
		{
			const Transformed turned(core_.target_.Get(), D2D1::Matrix3x2F::Rotation(arrow_.Step(checking), c));
			const float dims = reloadDims_.To(checking && ReduceMotion() ? 1.0f : 0.0f, Springs::kChange);
			core_.glyphs_.DrawIcon(FluentGlyphs::kReset, c, 24.0f * (1.0f - PointerMotion::kSink * touch.press), White(Ink::kPrimary * (1.0f - 0.52f * dims)));
		}
		if (live) core_.AddHit(HitKind::Weather, PageHit::kReload, Around(c, 24.0f), 0, RenderCore::Round(c, 20.0f));

		const std::wstring city = w.city.empty() ? ShownCity(settings.weatherCity, L"") : w.city;
		const bool still = now < stillUntil_;
		if (still) DrawAgainAt(stillUntil_);
		why_.Step(checking ? L"Checking..." : w.unknownPlace ? (still ? L"Still not found" : L"No place called “" + city + L"”") : still ? L"Still no connection" : L"Can't reach the weather");
		const std::wstring old = w.hasData ? std::format(L"Updated {}h ago", static_cast<int>(age / kHourSec)) : std::wstring();
		where_.Step(w.unknownPlace ? L"Check its name in the settings" : city + (city.empty() || old.empty() ? L"" : L" · ") + old);
		why_.Draw(15.0f, [&](const std::wstring& text, float alpha, float) {
			Text(ui, text, 15, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(kLeft, 108.0f, kRight, 128.0f), White(alpha), DWRITE_TEXT_ALIGNMENT_CENTER);
		});
		where_.Draw(13.0f, [&](const std::wstring& text, float alpha, float) {
			Text(ui, text, 13, kQuietWeight, D2D1::RectF(kLeft, 130.0f, kRight, 148.0f), SystemColor::A(SystemColor::kSecondaryLabel, alpha), DWRITE_TEXT_ALIGNMENT_CENTER);
		});
	}

	PageHeading heading_;
	RollingText name_, words_, over_, note_, peak_, why_, where_;
	std::array<RollingText, kColumns> stripTimes_, times_;
	std::array<RollingText, 5> dayTimes_;
	Animated timesSeen_, dayTimesSeen_;
	SunPath sunPath_{};
	std::array<double, 3> sunKey_{};   // the day and the place it is for
	Animated views_, view_, shown_, waiting_, lost_, nowSeen_, stripSeen_, daysSeen_, graphsSeen_, rainSeen_, lineSeen_, peakSeen_;   // how much there is to see of each
	Animated viewsLeft_, glow_, dot_, peakX_, peakY_;
	std::array<Animated, kColumns> lit_;
	int readings_ = 0;       // counts up with each new one
	int graphPage_ = 1;      // the last one with a graph
	int notePage_ = 0;
	D2D1_COLOR_F noteColor_ = White(1.0f), noteBefore_ = noteColor_;
	Animated noteTint_ = 1.0f;
	int symbol_ = -1, symbolBefore_ = -1;   // beside the words
	Card card_, cardFrom_;       // as drawn last, and before the newest reading came
	Presence reads_;
	std::tuple<double, bool, bool, std::wstring> reading_;
	double readAt_ = -10.0;
	bool counts_ = false;        // it is the same reading, in the other unit or as it feels
	TurningArrow arrow_;
	Animated reloadDims_;
	unsigned failures_ = 0;   // as of the last frame
	double stillUntil_ = -10.0;
	RenderCore::LinearGradientSlot dayFill_;
};

}
