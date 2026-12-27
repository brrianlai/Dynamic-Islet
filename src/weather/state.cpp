namespace Weather {

constexpr double FahrenheitFrom(double celsius) { return celsius * 9.0 / 5.0 + 32.0; }
// As it was read, in both units: wttr.in rounds each by itself.
struct Temperature {
    float celsius = NAN, fahrenheit = NAN;   // without the second, it is worked out
    float In(bool imperial) const { return !imperial ? celsius : std::isnan(fahrenheit) ? static_cast<float>(FahrenheitFrom(celsius)) : fahrenheit; }
};

struct Snapshot {
    bool requestFailed = false;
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
    int sunriseMin = -1, sunsetMin = -1;   // local minutes after midnight
    int utcOffsetMin = INT_MIN;            // the place's UTC offset; INT_MIN: use this PC's
    int64_t day = -1;                      // the one that is today here. The next one may have begun since; -1: unknown
    double maxTempC = -999, minTempC = -999;   // today
    struct Hour {
        int minutes = -1;                  // local minutes after today's midnight (tomorrow: + 1440)
        int code = 0;
        double tempC = -999, feelsC = -999;
        int chanceRain = -1, chanceSnow = -1;
        double precipMm = -1;              // per hour, though each of these covers three
        double windKmph = -1, gustKmph = -1;
        double uvIndex = -1, humidityPct = -1, visibilityKm = -1, pressureHpa = -1;
    };
    std::array<Hour, 6> hours{};           // the next 3-hourly forecasts
    int hourCount = 0;

    // -1: unknown.
    double ExpectedMm() const {
        double sum = -1;
        for (int i = 0; i < hourCount; ++i) {
            if (const double mm = hours[static_cast<size_t>(i)].precipMm; mm >= 0) sum = std::max(sum, 0.0) + 3.0 * mm;
        }
        return sum;
    }
    // Leaves out the forecasts for up to `now`, in minutes as they count them.
    void ForgetHoursUntil(int now) {
        const auto gone = std::ranges::remove_if(std::span(hours).first(static_cast<size_t>(hourCount)), [now](const Hour& h) { return h.minutes <= now; });
        hourCount -= static_cast<int>(gone.size());
    }
    float Shown(bool feels, bool imperial) const { return (feels && !std::isnan(feelsLike.celsius) ? feelsLike : temperature).In(imperial); }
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
std::wstring Degrees(const Snapshot& w, bool feels, bool imperial) { return std::format(L"{:.0f}\u00B0", w.Shown(feels, imperial)); }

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
    if (w.lat == w.lat && w.lon == w.lon) {
        in.phase = IslandWeather::PhaseOf(IslandWeather::SolarPosition(w.lat, w.lon, nowUtc));
    } else if (w.sunriseMin >= 0 && w.sunsetMin >= 0) {
        in.phase = minutes < w.sunriseMin - 25 || minutes > w.sunsetMin + 25 ? DayPhase::Night
                 : minutes < w.sunriseMin - 5                         ? DayPhase::Dawn
                 : minutes < w.sunriseMin + 10                        ? DayPhase::Sunrise
                 : minutes > w.sunsetMin + 5                          ? DayPhase::Dusk
                 : minutes > w.sunsetMin - 10                         ? DayPhase::Sunset
                 : minutes > w.sunsetMin - 45 || minutes < w.sunriseMin + 45 ? DayPhase::Golden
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
struct Failed { unsigned revision = 0; };
struct Awake {};                           // back from sleep
using Event = std::variant<Reset, Fetched, Failed, Awake>;

// After sleep, the network takes a few seconds, so that starts sooner. Otherwise, it asks less often each time: wttr.in
// is a free community service, and asking too much makes it stop answering.
int RetryMs(size_t failures, bool awake) {
    static constexpr int kSeconds[] = {5, 10, 20, 60, 2 * 60, 5 * 60, 15 * 60};
    return 1000 * kSeconds[std::min(failures + (awake ? 0 : 3), std::size(kSeconds) - 1)];
}

// 0 conditions, 1 precipitation, 2 wind, 3.. the graphs.
constexpr int kModes = 7;
Drawn<int> mode{0};
struct ModeName { const wchar_t *setting, *label; };   // as Weather.Tabs spells it, and in the menu
constexpr ModeName kModeNames[kModes] = {{L"conditions", L"Conditions"}, {L"precipitation", L"Precipitation"}, {L"wind", L"Wind"},
                                         {L"uv", L"UV index"}, {L"humidity", L"Humidity"}, {L"visibility", L"Visibility"}, {L"pressure", L"Pressure"}};

// "wind, conditions" -> those two, in that order. All of them when it names none.
std::vector<int> ParseTabs(std::wstring_view text) {
    std::vector<int> tabs;
    for (const std::wstring& word : WordsIn(text)) {
        for (int i = 0; i < kModes; ++i) {
            if (word == kModeNames[i].setting && !std::ranges::contains(tabs, i)) tabs.push_back(i);
        }
    }
    if (tabs.empty()) for (int i = 0; i < kModes; ++i) tabs.push_back(i);
    return tabs;
}

// When the page that shows is taken off the list, the one before it takes over, or the first if there is none.
void PagesChanged(const std::vector<int>& before, const std::vector<int>& now) {
    auto at = std::ranges::find(before, mode.Value());
    if (at == before.end() || std::ranges::contains(now, *at)) return;
    while (at != before.begin()) {
        if (std::ranges::contains(now, *--at)) {
            mode = *at;
            return;
        }
    }
    mode = now.front();
}

// module.cpp
void Start();
void SettingsChanged();   // another city, or the weather was turned on
void Woke();              // the PC was asleep
void InSight();           // the full-screen app is gone
void Refresh();

}
