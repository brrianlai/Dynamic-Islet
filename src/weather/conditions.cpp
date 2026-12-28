// What the weather code and measurements add up to.
namespace IslandWeather {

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
    Scene nearby = Scene::Clear;   // close but not here (wttr's "patchy ... nearby"): drawn as cloud
    bool Has(Flag f) const { return (flags & f) != 0; }
};

// wttr.in uses World Weather Online's codes.
struct CodeMeans {
    int code;
    Scene scene;
    int intensity = 1;
    unsigned flags = 0;
    Scene nearby = Scene::Clear;   // "Patchy rain nearby"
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
    // Damp air is mist, dry air is haze.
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

inline const char* WindFrom(double degrees) {
    static constexpr const char* kPoints[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    return degrees >= 0 && degrees <= 360 ? kPoints[int(degrees / 45.0 + 0.5) % 8] : "";
}

// The Magnus formula.
inline double DewPointC(double tempC, double humidityPct) {
    const double g = std::log(std::max(humidityPct, 1.0) / 100.0) + 17.62 * tempC / (243.12 + tempC);
    return 243.12 * g / (17.62 - g);
}

// The line under the temperature, in plain words.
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

struct Look {
    Condition condition;
    DayPhase phase = DayPhase::Day;
};
}
