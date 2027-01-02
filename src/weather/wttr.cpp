// Reads the answers of wttr.in (format=j1). They come from outside: every number has to be within reason, and every
// text is cut to a length.
namespace Weather::Wttr {

using SharedJson::Json;

// Out of reach or missing: `unknown`.
double Read(const Json& from, const char* name, double least, double most, double unknown = -1) {
	return from.Number(name, least, most).value_or(unknown);
}
std::wstring ReadText(const Json& root, const char* list, size_t longest) {
	const Json* first = root.First(list);
	std::wstring text = SharedJson::FromUtf8(first ? first->Str("value").substr(0, 4 * longest) : "");
	std::ranges::replace_if(text, [](wchar_t c) { return c < L' '; }, L' ');
	text.resize(std::min(text.size(), longest));
	text.erase(text.find_last_not_of(L' ') + 1);
	return text;
}

Temperature ReadTemperature(const Json& from, const char* celsius, const char* fahrenheit, double least, double most) {
	return {static_cast<float>(Read(from, celsius, least, most, NAN)), static_cast<float>(Read(from, fahrenheit, -200, 200, NAN))};
}

// Pages about too many requests and unknown places come without a usable one.
bool ReadNow(const Json& now, Snapshot& w) {
	w.weatherCode = static_cast<int>(Read(now, "weatherCode", 100, 999, 0));
	w.temperature = ReadTemperature(now, "temp_C", "temp_F", -90, 70);
	w.feelsLike = ReadTemperature(now, "FeelsLikeC", "FeelsLikeF", -120, 90);
	w.uvIndex = Read(now, "uvIndex", 0, 20);
	w.pressureHpa = Read(now, "pressure", 800, 1100);
	w.windKmph = Read(now, "windspeedKmph", 0, 400);
	w.windFromDeg = Read(now, "winddirDegree", 0, 360);
	w.humidityPct = Read(now, "humidity", 0, 100);
	w.visibilityKm = Read(now, "visibility", 0, 100);
	w.precipMm = Read(now, "precipMM", 0, 500);
	w.hasData = w.weatherCode != 0 && w.temperature.Known();
	return w.hasData;
}

Snapshot::Hour ReadHour(const Json& from, int minutes) {
	return {.minutes = minutes,
			.code = static_cast<int>(Read(from, "weatherCode", 100, 999, 113)),
			.temp = ReadTemperature(from, "tempC", "tempF", -90, 70),
			.feels = ReadTemperature(from, "FeelsLikeC", "FeelsLikeF", -120, 90),
			.chanceRain = static_cast<int>(Read(from, "chanceofrain", 0, 100)),
			.chanceSnow = static_cast<int>(Read(from, "chanceofsnow", 0, 100)),
			.precipMm = Read(from, "precipMM", 0, 500),
			.windKmph = Read(from, "windspeedKmph", 0, 400),
			.gustKmph = Read(from, "WindGustKmph", 0, 500),
			.windFromDeg = Read(from, "winddirDegree", 0, 360),
			.uvIndex = Read(from, "uvIndex", 0, 20),
			.humidityPct = Read(from, "humidity", 0, 100),
			.visibilityKm = Read(from, "visibility", 0, 100),
			.pressureHpa = Read(from, "pressure", 800, 1100)};
}

// "06:25 AM" -> 385 minutes after midnight.
int ClockMinutes(const std::string& clock) {
	std::string_view text(clock.c_str());
	const auto skipSpace = [&] { text.remove_prefix(std::min(text.find_first_not_of(" \t\n\r\f\v"), text.size())); };
	const auto readNumber = [&](int& value) {
		skipSpace();
		if (text.starts_with('+') && text.size() > 1 && text[1] >= '0' && text[1] <= '9') text.remove_prefix(1);
		const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
		text.remove_prefix(static_cast<size_t>(end - text.data()));
		return error == std::errc{};
	};
	int hour = 0, minute = 0;
	if (!readNumber(hour) || !text.starts_with(':')) return -1;
	text.remove_prefix(1);
	if (!readNumber(minute) || hour < 0 || hour > 23 || minute < 0 || minute > 59) return -1;
	skipSpace();
	if (!text.empty()) {
		const bool pm = text.front() == 'P' || text.front() == 'p', am = text.front() == 'A' || text.front() == 'a';
		if ((pm || am) && (hour < 1 || hour > 12)) return -1;
		if (pm && hour != 12) hour += 12;
		if (am && hour == 12) hour = 0;
	}
	return hour * 60 + minute;
}

// In minutes. wttr.in doesn't say it, but it does say when the sun rises there, by that clock; when it rises by UTC is
// math. The two may disagree by some minutes, and clocks go by quarters of an hour. INT_MIN: the math finds no sunrise,
// as on some days near the poles.
int ZoneOf(int sunriseMin, double lat, double lon, double nowUtc) {
	const IslandWeather::Sun sun = IslandWeather::SolarPosition(lat, lon, nowUtc);
	if (!sun.sunriseUtcMin) return INT_MIN;
	int zone = static_cast<int>(std::lround((sunriseMin - *sun.sunriseUtcMin) / 15.0)) * 15;
	zone = ((zone + kDayMin / 2) % kDayMin + kDayMin) % kDayMin - kDayMin / 2;
	return zone <= -10 * 60 && lon > 0 ? zone + kDayMin : zone;   // up to +14 in the far east
}

// Three days in steps of three hours: the gusts of the step it is now, and the steps that are still to come.
void ReadHours(std::span<const Json> days, int now, Snapshot& w) {
	std::optional<double> gusts;
	for (size_t day = 0; day < std::min<size_t>(days.size(), 3); ++day) {
		for (const Json& hour : days[day].Items("hourly")) {
			const double time = Read(hour, "time", 0, 2400);   // "300" is three o'clock
			if (time < 0) continue;
			const int minutes = static_cast<int>(time) / 100 * 60 + static_cast<int>(day) * kDayMin;
			if (day == 0 && (minutes <= now || !gusts)) gusts = Read(hour, "WindGustKmph", 0, 500);
			if (minutes > now && w.hourCount < static_cast<int>(w.hours.size())) w.hours[static_cast<size_t>(w.hourCount++)] = ReadHour(hour, minutes);
		}
	}
	w.gustKmph = gusts.value_or(-1);
}

Day ReadDay(const Json& from) {
	Day day{.high = ReadTemperature(from, "maxtempC", "maxtempF", -90, 70), .low = ReadTemperature(from, "mintempC", "mintempF", -90, 70)};
	for (const Json& hour : from.Items("hourly")) {
		const Snapshot::Hour h = ReadHour(hour, 0);
		day.chance = std::max({day.chance, h.chanceRain, h.chanceSnow});
		if (!day.code || Read(hour, "time", 0, 2400) <= 1200) day.code = h.code;
	}
	return day;
}

// `utcOffsetMin`: the place's zone as last known, for when the sun doesn't tell. False if the answer has no weather in
// it.
bool Parse(const std::string& body, int utcOffsetMin, Snapshot* w, double nowUtc = UnixNowUtc()) {
	constexpr size_t kLongest = 2 * 1024 * 1024;
	const auto root = body.size() <= kLongest ? SharedJson::ParseJson(body) : std::nullopt;
	const Json* now = root ? root->First("current_condition") : nullptr;
	if (!now || !ReadNow(*now, *w)) return false;

	if (const Json* area = root->First("nearest_area")) {
		w->city = ReadText(*area, "areaName", 40);
		w->lat = Read(*area, "latitude", -90, 90, NAN);
		w->lon = Read(*area, "longitude", -180, 180, NAN);
	}
	if (w->city.empty()) w->city = L"Local Weather";

	const std::span<const Json> days = root->Items("weather");
	if (days.empty()) return true;
	w->dayCount = static_cast<int>(std::min(days.size(), w->days.size()));
	for (size_t day = 0; day < static_cast<size_t>(w->dayCount); ++day) w->days[day] = ReadDay(days[day]);
	for (size_t day = 0; day < std::min(days.size(), w->sun.size()); ++day) {
		if (const Json* sun = days[day].First("astronomy")) w->sun[day] = {ClockMinutes(sun->Str("sunrise")), ClockMinutes(sun->Str("sunset"))};
	}
	if (w->sun[0].rise >= 0 && !std::isnan(w->lat) && !std::isnan(w->lon)) w->utcOffsetMin = ZoneOf(w->sun[0].rise, w->lat, w->lon, nowUtc);
	const PlaceTime there = TimeThere(w->utcOffsetMin != INT_MIN ? w->utcOffsetMin : utcOffsetMin);
	w->day = there.day;
	ReadHours(days, there.minutes, *w);
	return true;
}

}

namespace Weather {

// "New%20York" is how some people typed it when only spaces were taken care of.
bool IsEscaped(const std::wstring& city, size_t at) {
	return at < city.size() && city.size() - at > 2 && city[at] == L'%' && iswxdigit(city[at + 1]) && iswxdigit(city[at + 2]);
}
std::wstring CityInAddress(const std::wstring& city) {
	return IsEscaped(city, city.find(L'%')) ? city : UrlEncode(city);
}

// As it was typed, but tidied up. `found` is what wttr.in calls it.
std::wstring ShownCity(const std::wstring& typed, const std::wstring& found) {
	std::string bytes;
	for (size_t at = 0; at < typed.size();) {
		if (IsEscaped(typed, at)) {
			bytes.push_back(static_cast<char>(wcstol(typed.substr(at + 1, 2).c_str(), nullptr, 16)));
			at += 3;
		} else {
			const size_t next = std::min(typed.find(L'%', at + 1), typed.size());
			bytes += SharedJson::ToUtf8(typed.substr(at, next - at));
			at = next;
		}
	}
	std::wstring city = TrimmedSetting(SharedJson::FromUtf8(bytes));
	if (std::ranges::none_of(city, iswalpha)) return found;   // coordinates, or nothing
	if (SameName(city, found.c_str())) return found;          // "sao paulo": São Paulo
	if (std::ranges::any_of(city, iswupper)) return city;
	static constexpr std::wstring_view kSmall[] = {L"am", L"da", L"de", L"del", L"der", L"do", L"of", L"on", L"sur", L"the", L"upon"};
	for (size_t at = 0; at < city.size();) {
		const size_t end = std::min(city.find_first_of(L" -,", at), city.size());
		if (end > at && (at == 0 || !std::ranges::contains(kSmall, std::wstring_view(city).substr(at, end - at)))) city[at] = static_cast<wchar_t>(towupper(city[at]));
		at = end + 1;
	}
	return city;
}

// Without a city, it is where wttr.in thinks that the PC is. Nothing else in the mod knows where the weather comes
// from.
enum class NoWeather { Unreachable, UnknownPlace };
using Answer = std::expected<Snapshot, NoWeather>;
Task<Answer> Fetch(const Settings& settings, int utcOffsetMin) {
	const HttpResult answer = co_await HttpGet(L"wttr.in", L"/" + CityInAddress(settings.weatherCity) + L"?format=j1");
	Snapshot fresh;
	if (!answer.ok || answer.status != 200 || !Wttr::Parse(answer.body, utcOffsetMin, &fresh)) {
		Wh_Log(L"Weather: no answer that can be used (%s, status %lu, %zu bytes). The last one stays.", answer.ok ? L"connected" : L"not connected",
			   answer.status, answer.body.size());
		// It says so with a 404, or with an error of its own and these words.
		const bool unknown = answer.ok && !settings.weatherCity.empty() && (answer.status == 404 || answer.body.starts_with("location not found"));
		co_return Answer(std::unexpected(unknown ? NoWeather::UnknownPlace : NoWeather::Unreachable));
	}
	fresh.city = ShownCity(settings.weatherCity, fresh.city);
	if (fresh.utcOffsetMin == INT_MIN) fresh.utcOffsetMin = utcOffsetMin;   // the sun doesn't rise or set there today
	fresh.lastUpdated = NowSeconds();
	Wh_Log(L"Weather: updated.");
	co_return fresh;
}

}
