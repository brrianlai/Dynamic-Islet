// Weather maths with no Windows or mod dependencies: where the sun is (NOAA solar position equations), and what
// the weather code and measurements add up to (scene, intensity, gales and freezing).
namespace IslandWeather {

constexpr double kPi = 3.14159265358979323846;
inline double Rad(double d) { return d * kPi / 180.0; }
inline double Deg(double r) { return r * 180.0 / kPi; }
inline bool Finite(double v) { return v == v && v > -1e300 && v < 1e300; }

// Sun
struct Sun {
    double elevation = 0.0;   // degrees above the horizon (no refraction correction)
    bool morning = true;      // before solar noon
    double sunriseUtcMin = -1, sunsetUtcMin = -1, noonUtcMin = -1;  // minutes after 00:00 UTC that day; -1: none
};

// NOAA's simplified solar position for a place and a moment (seconds since 1970, UTC).
inline Sun SolarPosition(double lat, double lon, double unixUtc) {
    Sun s;
    const double jd = unixUtc / 86400.0 + 2440587.5;
    const double jc = (jd - 2451545.0) / 36525.0;
    const double L = std::fmod(280.46646 + jc * (36000.76983 + jc * 0.0003032), 360.0);
    const double M = 357.52911 + jc * (35999.05029 - 0.0001537 * jc);
    const double e = 0.016708634 - jc * (0.000042037 + 0.0000001267 * jc);
    const double C = std::sin(Rad(M)) * (1.914602 - jc * (0.004817 + 0.000014 * jc)) +
                     std::sin(Rad(2 * M)) * (0.019993 - 0.000101 * jc) + std::sin(Rad(3 * M)) * 0.000289;
    const double trueLong = L + C;
    const double omega = 125.04 - 1934.136 * jc;
    const double appLong = trueLong - 0.00569 - 0.00478 * std::sin(Rad(omega));
    const double meanObliq = 23.0 + (26.0 + (21.448 - jc * (46.815 + jc * (0.00059 - jc * 0.001813))) / 60.0) / 60.0;
    const double obliq = meanObliq + 0.00256 * std::cos(Rad(omega));
    const double decl = Deg(std::asin(std::sin(Rad(obliq)) * std::sin(Rad(appLong))));
    const double y = std::tan(Rad(obliq / 2)) * std::tan(Rad(obliq / 2));
    const double eqTime = 4.0 * Deg(y * std::sin(2 * Rad(L)) - 2 * e * std::sin(Rad(M)) +
                                    4 * e * y * std::sin(Rad(M)) * std::cos(2 * Rad(L)) -
                                    0.5 * y * y * std::sin(4 * Rad(L)) - 1.25 * e * e * std::sin(2 * Rad(M)));
    double dayMin = std::fmod(unixUtc, 86400.0) / 60.0;
    if (dayMin < 0) dayMin += 1440.0;
    double tst = std::fmod(dayMin + eqTime + 4.0 * lon, 1440.0);
    if (tst < 0) tst += 1440.0;
    const double ha = tst / 4.0 < 0 ? tst / 4.0 + 180.0 : tst / 4.0 - 180.0;
    double cosZ = std::sin(Rad(lat)) * std::sin(Rad(decl)) + std::cos(Rad(lat)) * std::cos(Rad(decl)) * std::cos(Rad(ha));
    cosZ = cosZ < -1 ? -1 : cosZ > 1 ? 1 : cosZ;
    s.elevation = 90.0 - Deg(std::acos(cosZ));
    s.morning = ha < 0;
    s.noonUtcMin = 720.0 - 4.0 * lon - eqTime;
    const double cosHa = std::cos(Rad(90.833)) / (std::cos(Rad(lat)) * std::cos(Rad(decl))) -
                         std::tan(Rad(lat)) * std::tan(Rad(decl));
    if (cosHa >= -1 && cosHa <= 1) {
        const double haRise = Deg(std::acos(cosHa));
        s.sunriseUtcMin = s.noonUtcMin - 4.0 * haRise;
        s.sunsetUtcMin = s.noonUtcMin + 4.0 * haRise;
    }
    return s;
}

enum class DayPhase { Night, Dawn, Sunrise, Golden, Day, Sunset, Dusk };

// From the sun's height: civil twilight (-6 to -0.83 deg) is dawn or dusk, the sun on the horizon is sunrise or
// sunset, up to 6 deg is golden hour.
inline DayPhase PhaseOf(const Sun& s) {
    const double el = s.elevation;
    if (el < -6.0) return DayPhase::Night;
    if (el < -0.833) return s.morning ? DayPhase::Dawn : DayPhase::Dusk;
    if (el < 1.5) return s.morning ? DayPhase::Sunrise : DayPhase::Sunset;
    if (el < 6.0) return DayPhase::Golden;
    return DayPhase::Day;
}

inline bool IsDark(DayPhase p) { return p == DayPhase::Night || p == DayPhase::Dawn || p == DayPhase::Dusk; }

// "06:25 AM" -> 385 minutes after midnight; -1 for anything unparseable.
inline int ClockMinutes(const std::string& text) {
    int h = 0, m = 0;
    char ampm[3] = {};
    if (std::sscanf(text.c_str(), "%d:%d %2s", &h, &m, ampm) < 2 || h < 0 || h > 23 || m < 0 || m > 59) return -1;
    const bool pm = (ampm[0] == 'P' || ampm[0] == 'p'), am = (ampm[0] == 'A' || ampm[0] == 'a');
    if ((pm || am) && (h < 1 || h > 12)) return -1;
    if (pm && h != 12) h += 12;
    if (am && h == 12) h = 0;
    return h * 60 + m;
}

// Conditions
enum class Scene { Clear, PartlyCloudy, Cloudy, Overcast, Fog, Mist, Haze, Drizzle, Rain, Showers, Thunderstorm,
                   ThunderNearby, Snow, Sleet };

enum Flag : unsigned {
    kGale = 1u << 0, kFreezing = 1u << 1,
};

struct Conditions {
    int code = 113;         // wttr.in / WWO weather code
    double visibilityKm = -1, humidity = -1, windKmph = -1, gustKmph = -1;   // -1: unknown
    double precipMm = -1;   // measured in the last hour
};

struct Condition {
    Scene scene = Scene::Clear;
    int intensity = 1;   // 1 light, 2 moderate, 3 heavy (rain, snow, storms, wind)
    unsigned flags = 0;
    Scene nearby = Scene::Clear;   // falling somewhere close but not here (wttr's "patchy ... nearby"): drawn as cloud
    bool Has(Flag f) const { return (flags & f) != 0; }
};

// What a weather code of wttr.in stands for (they are World Weather Online's).
struct CodeMeans {
    int code;
    Scene scene;
    int intensity = 1;
    unsigned flags = 0;
    Scene nearby = Scene::Clear;   // "Patchy rain nearby": somewhere close, not here
};
constexpr CodeMeans kCodes[] = {
    {113, Scene::Clear}, {116, Scene::PartlyCloudy}, {119, Scene::Cloudy}, {122, Scene::Overcast},
    {143, Scene::Mist}, {248, Scene::Fog, 2}, {260, Scene::Fog, 2, kFreezing},
    {176, Scene::Cloudy, 1, 0, Scene::Rain}, {179, Scene::Cloudy, 1, 0, Scene::Snow}, {182, Scene::Cloudy, 1, 0, Scene::Sleet},
    {185, Scene::Cloudy, 1, kFreezing, Scene::Drizzle},
    {200, Scene::ThunderNearby}, {386, Scene::Thunderstorm, 1}, {389, Scene::Thunderstorm, 3}, {392, Scene::Thunderstorm, 1}, {395, Scene::Thunderstorm, 3},
    {263, Scene::Drizzle, 1}, {266, Scene::Drizzle, 1}, {281, Scene::Drizzle, 1, kFreezing}, {284, Scene::Drizzle, 2, kFreezing},
    {293, Scene::Rain, 1}, {296, Scene::Rain, 1}, {299, Scene::Rain, 2}, {302, Scene::Rain, 2}, {305, Scene::Rain, 3}, {308, Scene::Rain, 3},
    {311, Scene::Rain, 1, kFreezing}, {314, Scene::Rain, 2, kFreezing},
    {353, Scene::Showers, 1}, {356, Scene::Showers, 2}, {359, Scene::Showers, 3},
    {323, Scene::Snow, 1}, {326, Scene::Snow, 1}, {368, Scene::Snow, 1}, {329, Scene::Snow, 2}, {332, Scene::Snow, 2},
    {227, Scene::Snow, 3}, {335, Scene::Snow, 3}, {338, Scene::Snow, 3}, {371, Scene::Snow, 3}, {230, Scene::Snow, 3, kGale},
    {317, Scene::Sleet, 1}, {362, Scene::Sleet, 1}, {374, Scene::Sleet, 1},
    {320, Scene::Sleet, 2}, {350, Scene::Sleet, 2}, {365, Scene::Sleet, 2}, {377, Scene::Sleet, 2},
};
Condition SceneFromCode(int code) {
    const auto means = std::ranges::find(kCodes, code, &CodeMeans::code);
    if (means == std::end(kCodes)) return {.scene = Scene::Cloudy};
    return {.scene = means->scene, .intensity = means->intensity, .flags = means->flags, .nearby = means->nearby};
}

// The code, corrected by what was measured.
Condition Classify(const Conditions& c) {
    Condition s = SceneFromCode(c.code);
    const auto isOneOf = [&](std::initializer_list<Scene> scenes) { return std::ranges::find(scenes, s.scene) != scenes.end(); };
    // Light rain by the code, and nothing has fallen: it is close, not here.
    if (isOneOf({Scene::Drizzle, Scene::Rain, Scene::Showers, Scene::Snow, Scene::Sleet}) && s.intensity == 1 && c.precipMm >= 0 && c.precipMm < 0.05) {
        s.nearby = std::exchange(s.scene, Scene::Cloudy);
    }
    // How far one sees: damp air is mist, dry air is haze.
    if (isOneOf({Scene::Clear, Scene::PartlyCloudy, Scene::Cloudy, Scene::Overcast}) && c.visibilityKm >= 0 && c.visibilityKm <= 5.0) {
        if (c.visibilityKm < 1.0) {
            s.scene = Scene::Fog;
            s.intensity = 2;
        } else if (c.humidity >= 90) {
            s.scene = Scene::Mist;
        } else if (c.humidity >= 0 && c.humidity < 85) {
            s.scene = Scene::Haze;
        }
    }
    if (c.windKmph >= 50 || c.gustKmph >= 75) s.flags |= kGale;
    return s;
}

// Where the wind blows from, on eight points of the compass, from its direction in degrees.
inline const char* WindFrom(double degrees) {
    static constexpr const char* kPoints[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    return degrees >= 0 && degrees <= 360 ? kPoints[int(degrees / 45.0 + 0.5) % 8] : "";
}

// The temperature at which this air would be damp enough for dew (the Magnus formula).
inline double DewPointC(double tempC, double humidityPct) {
    const double g = std::log(std::max(humidityPct, 1.0) / 100.0) + 17.62 * tempC / (243.12 + tempC);
    return 243.12 * g / (17.62 - g);
}

// The line under the temperature: what is happening outside, in plain words.
inline const char* Headline(const Condition& s, DayPhase p) {
    const int i = s.intensity;
    switch (s.nearby) {
        case Scene::Rain: case Scene::Showers: return "Rain nearby";
        case Scene::Drizzle: return "Drizzle nearby";
        case Scene::Snow: return "Snow nearby";
        case Scene::Sleet: return "Sleet nearby";
        default: break;
    }
    switch (s.scene) {
        case Scene::Thunderstorm: return i >= 3 ? "Thunderstorm" : "Thundery showers";
        case Scene::ThunderNearby: return "Thunder nearby";
        case Scene::Rain: return s.Has(kFreezing) ? "Freezing rain" : i >= 3 ? "Heavy rain" : i == 2 ? "Rain" : "Light rain";
        case Scene::Showers: return i >= 3 ? "Torrential showers" : i == 2 ? "Showers" : "Light showers";
        case Scene::Drizzle: return s.Has(kFreezing) ? "Freezing drizzle" : "Drizzle";
        case Scene::Snow: return s.Has(kGale) ? "Blizzard" : i >= 3 ? "Heavy snow" : i == 2 ? "Snow" : "Light snow";
        case Scene::Sleet: return "Sleet";
        case Scene::Fog: return s.Has(kFreezing) ? "Freezing fog" : "Fog";
        case Scene::Mist: return "Mist";
        case Scene::Haze: return "Hazy";
        default: break;
    }
    if (s.Has(kGale)) return "Gale";
    if (s.scene == Scene::Overcast) return "Overcast";
    if (s.scene == Scene::Cloudy) return p == DayPhase::Night ? "Cloudy night" : "Cloudy";
    const bool partly = s.scene == Scene::PartlyCloudy;
    switch (p) {
        case DayPhase::Night: return partly ? "Partly cloudy night" : "Clear night";
        case DayPhase::Dawn: return "Dawn";
        case DayPhase::Sunrise: return "Sunrise";
        case DayPhase::Sunset: return "Sunset";
        case DayPhase::Dusk: return "Dusk";
        case DayPhase::Golden: return "Golden hour";
        case DayPhase::Day: return partly ? "Partly cloudy" : "Sunny";
    }
    return "Clear";
}

}  // namespace IslandWeather

namespace IslandWeather {
// What a weather symbol is picked from: the conditions and the time of day.
struct Look {
    Condition condition;
    DayPhase phase = DayPhase::Day;
};
}  // namespace IslandWeather

