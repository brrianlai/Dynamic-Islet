namespace Weather {

constexpr double FahrenheitFrom(double celsius) { return celsius * 9.0 / 5.0 + 32.0; }
// As it was read, in both units: wttr.in rounds each by itself.
struct Temperature {
	float celsius = NAN, fahrenheit = NAN;   // without the second, it is worked out
	bool Known() const { return !std::isnan(celsius); }
	float In(bool imperial) const { return !imperial ? celsius : std::isnan(fahrenheit) ? static_cast<float>(FahrenheitFrom(celsius)) : fahrenheit; }
};

// In local minutes after midnight. -1: not on that day, or unknown.
struct SunTimes { int rise = -1, set = -1; };

struct Day {
	Temperature high, low;
	int code = 0;      // around noon
	int chance = -1;   // of rain or snow, at its most likely
};

struct Snapshot {
	bool requestFailed = false;
	bool unknownPlace = false;   // that is why: there is no such city
	bool checking = false;       // it failed, and is being asked for again
	unsigned failures = 0;       // counts up: one may begin and end between two frames
	bool hasData = false;
	Temperature temperature{.celsius = 0.0f}, feelsLike;
	int weatherCode = 0;
	std::wstring city;
	double lastUpdated = 0.0;
	// From wttr.in (metric; < 0 or -999 = unknown).
	double lat = NAN, lon = NAN;
	double windKmph = -1, gustKmph = -1, humidityPct = -1;
	double windFromDeg = -1;
	double visibilityKm = -1, precipMm = -1, uvIndex = -1, pressureHpa = -1;
	std::array<SunTimes, 3> sun;           // today and the days after
	int utcOffsetMin = INT_MIN;            // the place's UTC offset; INT_MIN: use this PC's
	int64_t day = -1;                      // the one that is today here. The next one may have begun since; -1: unknown
	std::array<Day, 3> days;               // today and the days after
	int dayCount = 0;
	struct Hour {
		int minutes = -1;                  // local minutes after today's midnight (tomorrow: + 1440)
		int code = 0;
		Temperature temp, feels;
		int chanceRain = -1, chanceSnow = -1;
		double precipMm = -1;              // per hour, though each of these covers three
		double windKmph = -1, gustKmph = -1, windFromDeg = -1;
		double uvIndex = -1, humidityPct = -1, visibilityKm = -1, pressureHpa = -1;
	};
	std::array<Hour, 6> hours{};           // the next 3-hourly forecasts
	int hourCount = 0;

	// `minutes` count on from today's midnight.
	const SunTimes& SunOn(int minutes) const { return sun[static_cast<size_t>(std::clamp(minutes / kDayMin, 0, static_cast<int>(sun.size()) - 1))]; }
	// In the next `most` of the hours. -1: unknown.
	double ExpectedMm(int most = 6) const {
		double sum = -1;
		for (int i = 0; i < std::min(hourCount, most); ++i) {
			if (const double mm = hours[static_cast<size_t>(i)].precipMm; mm >= 0) sum = std::max(sum, 0.0) + 3.0 * mm;
		}
		return sum;
	}
	// Leaves out the forecasts for up to `now`, in minutes as they count them.
	void ForgetHoursUntil(int now) {
		const auto gone = std::ranges::remove_if(std::span(hours).first(static_cast<size_t>(hourCount)), [now](const Hour& h) { return h.minutes <= now; });
		hourCount -= static_cast<int>(gone.size());
	}
	float Shown(bool feels, bool imperial) const { return (feels && feelsLike.Known() ? feelsLike : temperature).In(imperial); }
};

// In mm or inches, without the unit: "4.5", "14", "0.57". Empty when it is unknown.
std::wstring RainAmount(double mm, bool imperial) {
	if (mm < 0) return {};
	const double amount = imperial ? mm / 25.4 : mm;
	std::wstring text = imperial ? std::format(L"{:.2f}", amount) : amount < 9.95 ? std::format(L"{:.1f}", amount) : std::format(L"{:.0f}", amount);
	if (text.find(L'.') != text.npos) {
		text.erase(text.find_last_not_of(L'0') + 1);
		if (text.back() == L'.') text.pop_back();
	}
	return text;
}

constexpr double kMilesPerKm = 0.621371;
// "12°"
std::wstring Degrees(float degrees) { return std::to_wstring(std::lround(degrees)) + L"\u00B0"; }
std::wstring Degrees(const Snapshot& w, bool feels, bool imperial) { return Degrees(w.Shown(feels, imperial)); }

inline double UnixNowUtc() {
	return SecondsOf(UnixNowTicks());
}

// At the weather's place (its UTC offset when known, else this PC's time zone).
struct PlaceTime { int64_t day = 0; int minutes = 0; };
inline PlaceTime TimeThere(int utcOffsetMin) {
	SYSTEMTIME st;
	if (utcOffsetMin == INT_MIN) GetLocalTime(&st);
	else GetSystemTime(&st);
	const int64_t all = TicksOf(st) / kTicksPerMinute + (utcOffsetMin == INT_MIN ? 0 : utcOffsetMin);
	return {all / kDayMin, static_cast<int>(all % kDayMin)};
}
inline int MinutesNow(int utcOffsetMin) { return TimeThere(utcOffsetMin).minutes; }
// As the hours of a reading count: from the midnight before it was read, so after the next one it is 1440 and more.
inline int MinutesOf(const Snapshot& w) {
	const PlaceTime now = TimeThere(w.utcOffsetMin);
	return now.minutes + (w.day < 0 ? 0 : static_cast<int>(now.day - w.day) * kDayMin);
}

// The scene for right now: the sun's height from the coordinates (or wttr.in's sunrise and sunset when they're
// missing), and the conditions.
inline IslandWeather::Look LookFor(const Snapshot& w) {
	using IslandWeather::DayPhase;
	IslandWeather::Look in;
	const double nowUtc = UnixNowUtc();
	const int minutes = MinutesNow(w.utcOffsetMin);
	const SunTimes& sun = w.SunOn(MinutesOf(w));
	if (w.lat == w.lat && w.lon == w.lon) {
		in.phase = IslandWeather::PhaseOf(IslandWeather::SolarPosition(w.lat, w.lon, nowUtc));
	} else if (sun.rise >= 0 && sun.set >= 0) {
		in.phase = minutes < sun.rise - 25 || minutes > sun.set + 25 ? DayPhase::Night
				 : minutes < sun.rise - 5                         ? DayPhase::Dawn
				 : minutes < sun.rise + 10                        ? DayPhase::Sunrise
				 : minutes > sun.set + 5                          ? DayPhase::Dusk
				 : minutes > sun.set - 10                         ? DayPhase::Sunset
				 : minutes > sun.set - 45 || minutes < sun.rise + 45 ? DayPhase::Golden
																: DayPhase::Day;
	} else {
		in.phase = minutes < 360 || minutes >= 1110 ? DayPhase::Night : DayPhase::Day;
	}
	IslandWeather::Conditions c;
	c.code = w.weatherCode;
	c.visibilityKm = w.visibilityKm;
	c.humidity = w.humidityPct;
	c.windKmph = w.windKmph;
	c.gustKmph = w.gustKmph;
	c.precipMm = w.precipMm;
	in.condition = IslandWeather::Classify(c);
	return in;
}

struct State : Snapshot {
	unsigned revision = 0;   // counts changes of the city: older answers are dropped
};

struct Reset { unsigned revision = 0; };   // the city changed
struct Fetched { unsigned revision = 0; Snapshot weather; };
struct Asked { unsigned revision = 0; };   // for the weather, once more
struct Failed { unsigned revision = 0; bool unknownPlace = false; };
struct Awake {};                           // back from sleep
using Event = std::variant<Reset, Asked, Fetched, Failed, Awake>;

// After sleep, the network takes a few seconds, so that starts sooner. Otherwise, it asks less often each time: wttr.in
// is a free community service, and asking too much makes it stop answering.
int RetryMs(size_t failures, bool awake) {
	static constexpr int kSeconds[] = {5, 10, 20, 60, 2 * 60, 5 * 60, 15 * 60};
	return 1000 * kSeconds[std::min(failures + (awake ? 0 : 3), std::size(kSeconds) - 1)];
}

// 0 conditions, 1 precipitation, 2 wind, 3.. the graphs, and last the sun.
constexpr int kModes = 8, kSunPage = 7;
Drawn<int> mode{0};
Drawn<bool> threeDays{false};   // on the first page: the days instead of the hours
Drawn<bool> reloading{false};   // the button that asks again was clicked
constexpr PageName kModeNames[kModes] = {{L"conditions", L"Forecast"}, {L"precipitation", L"Precipitation"}, {L"wind", L"Wind"},
										 {L"uv", L"UV index"}, {L"humidity", L"Humidity"}, {L"visibility", L"Visibility"}, {L"pressure", L"Pressure"}, {L"sun", L"Sun"}};

// An old reading stays, with its age, when no newer one can be had. Some of its forecast is still to come.
bool HasReading(const Snapshot& w, double now) { return w.hasData && now - w.lastUpdated < 12 * kHourSec; }
void PagesChanged(const std::vector<int>& before, const std::vector<int>& now) { mode = PageAfter(mode, before, now); }

// module.cpp
void Start();
void SettingsChanged();   // another city, or the weather was turned on
void Woke();              // the PC was asleep
void InSight();           // the full-screen app is gone
void Refresh();
void Click(int hit);      // a page, or a PageHit

}
