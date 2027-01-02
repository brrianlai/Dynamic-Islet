// Tests for reading wttr.in's answer (see build/build.py --test).

// `extra`: more of the current reading. The second day's hours are always still to come.
Weather::Snapshot Read(const std::string& extra) {
    Weather::Snapshot w;
    const std::string body = R"({"current_condition": [{"weatherCode": "116", "temp_C": "5", "temp_F": "41")" + extra + R"(}],
        "weather": [{"maxtempC": "24", "maxtempF": "76", "hourly": []}, {"hourly": [{"time": "300", "weatherCode": "113", "tempC": "4", "tempF": "40", "FeelsLikeC": "1", "uvIndex": "2",
        "humidity": "86", "visibility": "7", "pressure": "999"}]}]})";
    CHECK(Weather::Wttr::Parse(body, 0, &w));
    return w;
}
void TheReadingsComeThrough() {
    const char* more = R"(, "FeelsLikeC": "3", "FeelsLikeF": "38", "uvIndex": "1", "humidity": "85", "visibility": "10", "pressure": "1000")";
    const Weather::Snapshot w = Read(more);
    CHECK(w.Shown(false, false) == 5.0f && w.Shown(true, false) == 3.0f);
    CHECK(w.uvIndex == 1 && w.humidityPct == 85 && w.visibilityKm == 10 && w.pressureHpa == 1000);
    CHECK(w.hourCount == 1 && w.hours[0].feels.celsius == 1.0f && w.hours[0].uvIndex == 2 && w.hours[0].humidityPct == 86);
    CHECK(w.hours[0].visibilityKm == 7 && w.hours[0].pressureHpa == 999);
    CHECK(w.Shown(false, true) == 41.0f && w.Shown(true, true) == 38.0f);   // as wttr.in rounds it: 3 is 37.4
    CHECK(w.dayCount == 2 && w.days[0].high.In(true) == 76.0f && w.hours[0].temp.In(true) == 40.0f && !w.days[0].low.Known());
}
void WhatIsMissingIsUnknown() {
    const Weather::Snapshot w = Read(R"(, "uvIndex": "lots", "pressure": "3")");
    CHECK(w.Shown(true, false) == 5.0f);   // no feels-like: the actual one
    CHECK(w.uvIndex < 0 && w.pressureHpa < 0 && w.humidityPct < 0);
}
void TheRainAddsUp() {
    Weather::Snapshot w;
    CHECK(w.ExpectedMm() < 0);   // no forecast
    w.hours[0].precipMm = 1.2, w.hours[1].precipMm = 0.3, w.hourCount = 3;   // the third is unknown
    CHECK(std::fabs(w.ExpectedMm() - 4.5) < 1e-9);   // each is per hour, for three hours
    using Weather::RainAmount;
    CHECK(RainAmount(4.5, false) == L"4.5" && RainAmount(3.0, false) == L"3" && RainAmount(14.4, false) == L"14");
    CHECK(RainAmount(9.96, false) == L"10" && RainAmount(0.0, false) == L"0" && RainAmount(-1, false).empty());
    CHECK(RainAmount(14.4, true) == L"0.57" && RainAmount(25.4, true) == L"1" && RainAmount(0.0, true) == L"0");
}
void TheWindAndTheDew() {
    using namespace IslandWeather;
    CHECK(Read(R"(, "winddirDegree": "220")").windFromDeg == 220 && Read("").windFromDeg < 0);
    CHECK(std::string(WindFrom(220)) == "SW" && std::string(WindFrom(350)) == "N" && std::string(WindFrom(360)) == "N");
    CHECK(std::string(WindFrom(22)) == "N" && std::string(WindFrom(23)) == "NE" && std::string(WindFrom(-1)).empty());
    CHECK(std::fabs(DewPointC(20, 50) - 9.3) < 0.1 && std::fabs(DewPointC(12, 100) - 12) < 0.01);
    CHECK(DewPointC(5, 0) < -30);   // no reading is too dry for it
}

// What comes from the web may be anything.
void OnlyGoodJsonIsRead() {
    using SharedJson::ParseJson;
    const auto json = ParseJson(R"( {"a": [1, "2", {"b": true}], "text": "\ud83d\ude00\n", "half": "\ud83d"} )");
    CHECK(json && json->Items("a").size() == 3 && json->Items("a")[2].True("b") && json->Str("text") == "\xF0\x9F\x98\x80\n");
    CHECK(json->Str("half") == "\xEF\xBF\xBD" && !json->Get("none") && json->Str("a").empty() && json->Items("text").empty());
    for (const char* bad : {"", "{", "[1,]", "{\"a\"}", "[1] 2", "\"\\x\"", "\"open", "1.2.3", "-", "tru", "{a: 1}"}) CHECK(!ParseJson(bad));
    CHECK(ParseJson(std::string(16, '[') + std::string(16, ']')) && !ParseJson(std::string(40, '[') + std::string(40, ']')));
    const auto numbers = ParseJson(R"({"plain": 5, "text": "5.5", "words": "5 km", "huge": 1e999})");
    CHECK(numbers->Number("plain", 0, 10) == 5.0 && numbers->Number("text", 0, 10) == 5.5 && !numbers->Number("plain", 6, 10));
    CHECK(!numbers->Number("words", 0, 10) && !numbers->Number("huge", 0, 1e308) && !numbers->Number("none", 0, 10));
}
// The sun doesn't keep to the same times, and some days have no sunrise or sunset.
void EachDayHasItsOwnSun() {
    Weather::Snapshot w;
    CHECK(Weather::Wttr::Parse(R"({"current_condition": [{"temp_C": "1", "weatherCode": "113"}], "weather": [
        {"astronomy": [{"sunrise": "02:00 AM", "sunset": "11:50 PM"}]}, {"astronomy": [{"sunrise": "01:40 AM", "sunset": "No sunset"}]}, {"astronomy": [{"sunrise": "No sunrise", "sunset": "No sunset"}]}]})", 0, &w));
    CHECK(w.sun[0].rise == 120 && w.sun[0].set == 1430 && w.sun[1].rise == 100 && w.sun[1].set == -1 && w.sun[2].rise == -1 && w.sun[2].set == -1);
    CHECK(w.SunOn(1439).rise == 120 && w.SunOn(1440).rise == 100 && w.SunOn(99999).rise == -1);
}
void AstronomyTimesAreRead() {
    using Weather::Wttr::ClockMinutes;
    CHECK(ClockMinutes("06:25 AM") == 385 && ClockMinutes("06:25 pm") == 1105);
    CHECK(ClockMinutes("12:00 AM") == 0 && ClockMinutes("12:00 PM") == 720);
    CHECK(ClockMinutes("19:08") == 1148 && ClockMinutes(" +6:\t+25 am") == 385);
    CHECK(ClockMinutes("0:00 AM") == -1 && ClockMinutes("6:60 PM") == -1);
    CHECK(ClockMinutes("06:") == -1 && ClockMinutes("4294967302:25 AM") == -1);
}
void ThePlaceTellsItsClock() {
    // 19 March 2025, with the time the sun rose in each place.
    const auto zone = [](double lat, double lon, int sunrise) { return Weather::Wttr::ZoneOf(sunrise, lat, lon, 1742342400.0); };
    CHECK(zone(35.7, 139.7, 5 * 60 + 49) == 9 * 60);
    CHECK(zone(51.5, -0.1, 6 * 60 + 7) == 0 && zone(40.7, -74.0, 7 * 60 + 2) == -4 * 60 && zone(27.7, 85.3, 6 * 60 + 9) == 5 * 60 + 45);
    CHECK(zone(-36.8, 174.8, 7 * 60 + 29) == 13 * 60);   // Auckland, in summer time
    CHECK(Weather::Wttr::ZoneOf(60, 69.6, 18.9, 1750507200.0) == INT_MIN);   // Tromso in June, where the sun stays up
}
void TheRestOfTheDayIsAhead() {
    const auto day = SharedJson::ParseJson(R"([{"hourly": [{"time": "0", "WindGustKmph": "10"}, {"time": "1200", "WindGustKmph": "20", "tempC": "8"},
        {"time": "2100", "WindGustKmph": "30"}]}, {"hourly": [{"time": "0"}, {"time": "300"}]}])");
    Weather::Snapshot w;
    Weather::Wttr::ReadHours(day->Items(), 13 * 60, w);
    CHECK(w.gustKmph == 20 && w.hourCount == 3 && w.hours[0].minutes == 21 * 60 && w.hours[2].minutes == 27 * 60);
}

Outcome Send(AppState& app, StateEvent e, double now) {
    return std::visit([&](auto& ev) { return Reducer::Apply(app, std::move(ev), now); }, e);
}
void OldAnswersAreDropped() {
    AppState app;
    Send(app, Weather::Reset{2}, 0);
    CHECK(!Send(app, Weather::Fetched{1, {.hasData = true}}, 1).changed && !app.weather->hasData);
    CHECK(!Send(app, Weather::Failed{1}, 1).changed && !app.weather->requestFailed);
    CHECK(Send(app, Weather::Fetched{2, {.hasData = true}}, 2).changed && app.weather->hasData);
}
void AFailureKeepsTheLastReading() {
    AppState app;
    Send(app, Weather::Fetched{0, {.hasData = true, .temperature = {7.0f}}}, 1);
    CHECK(Send(app, Weather::Failed{0}, 2).changed);
    CHECK(app.weather->hasData && app.weather->temperature.celsius == 7.0f && app.weather->requestFailed);
    CHECK(!Send(app, Weather::Failed{0}, 3).changed);
}

// It only tells that it is asking again after it failed. Whether the place is unknown goes by the last answer.
void TheReasonIsTold() {
    AppState app;
    CHECK(!Send(app, Weather::Asked{0}, 1).changed && !app.weather->checking);
    CHECK(Send(app, Weather::Failed{0, true}, 2).changed && app.weather->unknownPlace);
    CHECK(Send(app, Weather::Asked{0}, 3).changed && app.weather->checking);
    CHECK(Send(app, Weather::Failed{0, true}, 4).changed && !app.weather->checking && app.weather->unknownPlace && app.weather->failures == 2);
    CHECK(Send(app, Weather::Failed{0}, 5).changed && !app.weather->unknownPlace);
    Send(app, Weather::Asked{0}, 6);
    CHECK(Send(app, Weather::Fetched{0, {.hasData = true}}, 7).changed && !app.weather->checking && !app.weather->requestFailed);
}
// Three days, each with its weather around noon and the most likely rain or snow of all its hours.
void TheDaysAreRead() {
    Weather::Snapshot w;
    CHECK(Weather::Wttr::Parse(R"({"current_condition": [{"temp_C": "1", "weatherCode": "113"}], "weather": [{"maxtempC": "9", "mintempC": "2", "hourly": [
        {"time": "300", "weatherCode": "113", "chanceofrain": "10"}, {"time": "1200", "weatherCode": "296", "chanceofrain": "80"}, {"time": "2100", "weatherCode": "122", "chanceofsnow": "90"}]}, {}]})", 0, &w));
    CHECK(w.dayCount == 2 && w.days[0].code == 296 && w.days[0].chance == 90 && w.days[0].high.celsius == 9.0f && w.days[0].low.celsius == 2.0f);
    CHECK(!w.days[1].high.Known() && w.days[1].chance == -1);
}
// What an old reading said of the hours that have passed since no longer counts.
void PassedHoursAreForgotten() {
    Weather::Snapshot w;
    w.hourCount = 4;
    for (int i = 0; i < 4; ++i) w.hours[static_cast<size_t>(i)] = {.minutes = 180 * (i + 1), .precipMm = i + 1.0};
    w.ForgetHoursUntil(100);
    CHECK(w.hourCount == 4);
    w.ForgetHoursUntil(360);
    CHECK(w.hourCount == 2 && w.hours[0].minutes == 540 && w.hours[1].minutes == 720 && w.ExpectedMm() == 21.0);
    w.ForgetHoursUntil(5000);
    CHECK(w.hourCount == 0 && w.ExpectedMm() < 0);
}

// The reading from before the PC slept is still good for a while. How old it is, whoever shows it asks for itself.
void SleepKeepsTheReading() {
    AppState app;
    Send(app, Weather::Fetched{0, {.hasData = true, .lastUpdated = 100.0}}, 100);
    CHECK(Send(app, Weather::Awake{}, 700).changed && app.weather->lastUpdated == 100.0);
}
void TheCityIsWrittenProperly() {
    using Weather::ShownCity;
    CHECK(ShownCity(L"new york", L"Elsewhere") == L"New York" && ShownCity(L"New%20York", L"") == L"New York" && ShownCity(L" rio de janeiro ", L"") == L"Rio de Janeiro");
    CHECK(ShownCity(L"sao paulo", L"S\u00e3o Paulo") == L"S\u00e3o Paulo" && ShownCity(L"S%C3%A3o Paulo", L"") == L"S\u00e3o Paulo");
    CHECK(ShownCity(L"NYC", L"") == L"NYC" && ShownCity(L"100% city", L"") == L"100% City" && ShownCity(L"48.85,2.35", L"Paris") == L"Paris");
    CHECK(ShownCity(L"", L"Paris") == L"Paris" && ShownCity(L"\u6771\u4eac", L"Tokyo") == L"\u6771\u4eac");
}

int main() {
    SleepKeepsTheReading();
    TheCityIsWrittenProperly();
    OldAnswersAreDropped();
    AFailureKeepsTheLastReading();
    TheReasonIsTold();
    TheDaysAreRead();
    PassedHoursAreForgotten();
    EachDayHasItsOwnSun();
    TheWindAndTheDew();
    TheRainAddsUp();
    TheReadingsComeThrough();
    WhatIsMissingIsUnknown();
    OnlyGoodJsonIsRead();
    AstronomyTimesAreRead();
    ThePlaceTellsItsClock();
    TheRestOfTheDayIsAhead();
    std::printf(g_failures ? "%d check(s) failed\n" : "all weather tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
