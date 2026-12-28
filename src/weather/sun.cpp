// NOAA solar position equations, and the time of day they imply.
namespace IslandWeather {

inline double Rad(double d) { return d * std::numbers::pi / 180.0; }
inline double Deg(double r) { return r * 180.0 / std::numbers::pi; }

struct Sun {
    double elevation = 0.0;   // degrees above the horizon (no refraction correction)
    bool morning = true;      // before solar noon
    double sunriseUtcMin = -1, noonUtcMin = -1;  // minutes after 00:00 UTC that day; -1: none
};

// NOAA's simplified equations. `unixUtc`: seconds since 1970, UTC.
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
    }
    return s;
}

enum class DayPhase { Night, Dawn, Sunrise, Golden, Day, Sunset, Dusk };

// By the sun's height: civil twilight (-6 to -0.83 deg) is dawn or dusk, the sun on the horizon is sunrise or sunset,
// up to 6 deg is golden hour.
inline DayPhase PhaseOf(const Sun& s) {
    const double el = s.elevation;
    if (el < -6.0) return DayPhase::Night;
    if (el < -0.833) return s.morning ? DayPhase::Dawn : DayPhase::Dusk;
    if (el < 1.5) return s.morning ? DayPhase::Sunrise : DayPhase::Sunset;
    if (el < 6.0) return DayPhase::Golden;
    return DayPhase::Day;
}

inline bool IsDark(DayPhase p) { return p == DayPhase::Night || p == DayPhase::Dawn || p == DayPhase::Dusk; }

}
