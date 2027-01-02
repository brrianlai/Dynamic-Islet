// What the weather page shows, already put into words and numbers, and the parts that it draws with.
namespace Weather {
using namespace IslandUI;
using namespace FigureUI;

// The large number, and what comes after it: "15" "km/h" "SW". Its value can end in a sign.
struct Figure {
	std::wstring value, unit, aside;
	bool operator==(const Figure&) const = default;
	std::wstring Sign() const { return value.substr(NumberEnd(value)); }
};
// A page's reading, now or at one of the hours.
struct Detail {
	Figure figure;
	std::wstring over, note;             // the quiet line and the one under it: "9 PM", "Gusts 33 km/h"
	float level = -1.0f, area = -1.0f;   // 0..1 up its graph, and that of the gusts; < 0: unknown
	bool snow = false;
};
// An hour of the forecast, or a sunrise or sunset between two.
struct HourView {
	std::wstring time, temp, chance, words;   // chance: "40%" or empty. An event has its name for a temperature
	IslandWeather::Look look;
	int minutes = 0;                   // local minutes after today's midnight (tomorrow: + 1440)
	int event = 0;                     // 1 sunrise, 2 sunset
};
struct DayView {
	std::wstring name, low, high, chance;
	IslandWeather::Look look;
	float from = 0.0f, to = 1.0f;      // on the scale of all the days
};

constexpr int kColumns = 6;
constexpr float kLeft = IslandSpacing::kEdge, kRight = kIslandWidth - IslandSpacing::kEdge;
// The same width for each, so what is in them is evenly spaced.
constexpr float ColumnMiddle(size_t i, size_t count) { return kLeft + (kRight - kLeft) * (static_cast<float>(i) + 0.5f) / static_cast<float>(count); }

// The sun over the whole of today.
struct SunView {
	static constexpr int kSteps = 96, kHours = 24;
	Detail now;                        // its next rise or set
	std::vector<Detail> hours;         // from midnight to midnight. Empty where the place isn't known
	std::array<float, kSteps + 1> heights{};   // 0..1 up its graph, from 0 at midnight to 0 at the next
	float horizon = 0.0f;              // how high that is there
	float place = 0.0f;                // of the time, 0..1 through the day
	std::array<std::wstring, 5> times; // under it, every six hours
};

struct Card {
	bool hasData = false;
	std::wstring city, headline, highLow;
	std::wstring age;                  // "Updated 2h ago" for an old reading, or empty
	Figure temp;
	IslandWeather::Look look;
	std::vector<HourView> hours;       // as they show on the first page
	std::vector<DayView> days;
	std::vector<std::wstring> times;   // under the graphs: "Now", and the hours after
	std::vector<std::pair<int, size_t>> suns;    // the events (as in HourView) and the column they come after
	std::array<std::vector<Detail>, kModes> details;   // by page, for each of the times
	SunView sun;
	Detail expected;                   // of rain or snow in all of them, while none is pointed at
};

// On three bands: light (< 2.5 mm/h), moderate (< 7.6), heavy.
constexpr double kModerate = 2.5, kHeavy = 7.6;
inline float PrecipLevel(double mm) {
	if (!(mm > 0.05)) return 0.0f;
	const float v = static_cast<float>(mm);
	const float f = mm < kModerate ? v / 2.5f / 3.0f : mm < kHeavy ? (1.0f + (v - 2.5f) / 5.1f) / 3.0f : (2.0f + std::min(1.0f, (v - 7.6f) / 12.4f)) / 3.0f;
	return std::clamp(f, 0.08f, 1.0f);
}

D2D1_COLOR_F AccentOf(int page) {
	static const D2D1_COLOR_F kColors[kModes] = {White(1.0f), Accent::kPrecipitation, Accent::kWind, Accent::kUv, Accent::kHumidity, Accent::kVisibility, Accent::kPressure, Accent::kSun};
	return kColors[page];
}

// The graph stands on this line, and is so high.
constexpr float kFootY = 146.0f, kGraphHigh = 41.0f;
constexpr float HeightOf(float level) { return 1.0f + (kGraphHigh - 1.0f) * level; }

// Wind has the speed over the gusts, the others an area under a line.
GraphShape GraphOf(const Card& v, int page) {
	GraphShape out;
	if (page < 2) return out;
	if (page == kSunPage) {
		if (v.sun.hours.empty()) return out;
		std::vector<D2D1_POINT_2F> day;
		for (size_t i = 0; i < v.sun.heights.size(); ++i) day.push_back({static_cast<float>(i) / SunView::kSteps, HeightOf(v.sun.heights[i])});
		out.alpha = 1.0f, out.areaAlpha = 0.3f;
		out.foot = v.sun.horizon > 0.0f ? HeightOf(v.sun.horizon) : 0.0f;
		out.line = CurveThrough(day, 1.0f);
		for (size_t i = 0; i < out.line.size(); ++i) out.area[i] = std::max(out.line[i], out.foot);
		for (size_t i = 0; i < out.colors.size(); ++i) {
			const bool night = static_cast<float>(i) / (GraphShape::kColors - 1) * kGraphHigh < out.foot;
			out.colors[i] = night ? White(0.35f) : Accent::kSun;
		}
		return out;
	}
	const std::vector<Detail>& all = v.details[static_cast<size_t>(page)];
	std::vector<D2D1_POINT_2F> line, area;
	for (size_t i = 0; i < all.size(); ++i) {
		if (all[i].level < 0.0f) continue;
		const float at = (static_cast<float>(i) + 0.5f) / static_cast<float>(all.size());
		line.push_back({at, HeightOf(all[i].level)});
		area.push_back({at, HeightOf(std::max(all[i].level, all[i].area))});
	}
	if (line.size() < 2) return out;
	out.alpha = 1.0f;
	out.areaAlpha = 0.3f;
	out.even = page == 2 ? 1.0f : 0.0f;   // that of the gusts has an edge of its own, above the line
	out.line = CurveThrough(line, 1.0f);
	out.area = CurveThrough(area, 1.0f);
	out.colors.fill(AccentOf(page));
	return out;
}

// A graph that bends into the next one, from wherever it is.
class BendingGraph {
   public:
	void Step(const GraphShape& to) {
		const double now = g_frame.now;
		if (!seen_.Here()) {
			shape = goal_ = last_ = to;
			at_ = -10.0;
		} else if (to.line != goal_.line || to.area != goal_.area || to.alpha != goal_.alpha || to.colors[0].r != goal_.colors[0].r) {
			frame_ = Mix(now) < 1.0f ? drawnFor_ : 0.0f;   // at rest there is no speed to keep
			before_ = last_, from_ = shape, goal_ = to;
			at_ = now;
		}
		const float mix = Mix(now);
		last_ = shape;
		shape = mix < 1.0f ? Between(Further(from_, before_, Change::Onward(mix, frame_)), goal_, Change::MovedAt(mix), SmoothStep01(mix * 1.6f), ReduceMotion()) : goal_;
		drawnFor_ = g_frame.dt;
		if (mix < 1.0f) KeepAnimating();
	}
	// The next one rises from nothing.
	void Clear() {
		shape = goal_ = last_ = {};
		at_ = -10.0;
	}
	GraphShape shape;   // as drawn last

   private:
	float Mix(double now) const { return std::clamp(MotionSince(at_, now) / Change::kSec, 0.0f, 1.0f); }
	Presence seen_;
	GraphShape goal_, from_, last_, before_;   // the last two: one frame earlier, for how fast it was going
	float drawnFor_ = 0.0f, frame_ = 0.0f;     // how long the last frame was, and what it was when the goal changed on the way
	double at_ = -10.0;
};

// The large number at the left. It counts to the next one in its place; its sign and unit go, and the new ones come up
// where they belong. Without a number to count to, or without motion, it fades.
class BigFigure {
   public:
	LargeNumber number;
	std::wstring shown;   // as drawn last

	// `of`: the page and the reading. Within one, what comes after the number changes at once.
	void Step(Ui& ui, const Figure& to, int of) {
		const bool same = std::exchange(of_, of) == of;
		if (!seen_.Here()) {
			now_ = before_ = to;
			at_ = -10.0;
		} else if (to != now_) {
			from_ = shown, before_ = std::exchange(now_, to);
			at_ = g_frame.now;
			atOnce_ = same;
			number.Changes(to.Sign() == before_.Sign() && to.unit == before_.unit && to.aside == before_.aside);
		}
		mix_ = std::clamp(MotionSince(at_, g_frame.now) / Change::kSec, 0.0f, 1.0f);
		const bool changes = mix_ < 1.0f;
		if (changes) KeepAnimating();
		const auto width = [&](const std::wstring& text) { return WidthOf(ui, text, kFigurePx, kBold, true); };
		shown = changes && !ReduceMotion() ? LargeNumber::On(from_, now_.value, mix_, width) : std::wstring();
		counts_ = !shown.empty();
		if (!counts_) shown = now_.value;
		const float length = LengthOf(ui, now_.value);
		const std::wstring whole = number.Step(from_, now_.value, mix_, counts_, length, changes && (atOnce_ || !counts_) ? std::optional(LengthOf(ui, shown)) : std::nullopt, width);
		if (number.decimals.Apart()) counts_ = true, shown = whole + number.decimals.Now();
		glides_ = counts_ || (!changes && number.unit.Comes() < 1.0f);
	}
	// Returns where it ends.
	float Draw(Ui& ui, float y) const {
		const float start = kLeft - 2.0f;
		const auto figure = [&](const std::wstring& text, float at, float alpha) {
			Text(ui, text, kFigurePx, kBold, D2D1::RectF(at, y - 37.0f, kRight, y + 37.0f), White(alpha), DWRITE_TEXT_ALIGNMENT_LEADING,
				 DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);   // digits of one width, so it doesn't wobble as it counts
		};
		// What comes after the number.
		const auto tail = [&](const Figure& of, float at, float alpha) {
			const std::wstring sign = of.Sign();
			if (NumberEnd(of.value) && !sign.empty()) {
				figure(sign, at, alpha);
				at += WidthOf(ui, sign, kFigurePx, kBold, true);
			}
			const float low = y + BaselineFromMiddle(ui, kFigurePx, kBold) - BaselineFromMiddle(ui, kFigureUnitPx, kBold);
			for (const auto& [text, color] : {std::pair{&of.unit, White(alpha)}, {&of.aside, SystemColor::A(SystemColor::kSecondaryLabel, alpha)}}) {
				if (text->empty()) continue;
				at += 4.0f;
				Text(ui, *text, kFigureUnitPx, kBold, D2D1::RectF(at, low - 20.0f, kRight, low + 20.0f), color);
				at += WidthOf(ui, *text, kFigureUnitPx, kBold);
			}
			return at;
		};
		const auto all = [&](const Figure& of, float alpha) {
			const size_t end = NumberEnd(of.value);
			figure(end ? of.value.substr(0, end) : of.value, start, alpha);
			return tail(of, start + LengthOf(ui, of.value), alpha);
		};
		if (!glides_) {
			if (mix_ >= 1.0f || atOnce_) return all(now_, 1.0f);
			all(before_, Handover{}.Leaving(mix_));
			return all(now_, Handover{}.Arriving(mix_));
		}
		// On its way, a number can be a little wider than where it ends: "1,008" and "1,013". It is drawn that much
		// narrower then, so it stays clear of the unit.
		const UnitPlace& place = number.unit;
		const std::wstring digits = number.decimals.Apart() ? Decimals::Whole(shown) : shown.substr(0, NumberEnd(shown));
		{
			const float width = LengthOf(ui, digits), clear = place.Comes() > 0.0f ? place.At() : place.Goes() > 0.0f ? place.Before() : width, room = width < clear * 1.2f ? clear : width;
			const Transformed fits(ui.rt, D2D1::Matrix3x2F::Scale(std::min(1.0f, room / std::max(width, 1.0f)), 1.0f, {start, 0.0f}));
			figure(digits, start, 1.0f);
			number.decimals.Draw([&](const std::wstring& text, float at, float alpha) { figure(text, start + at, alpha); });
		}
		tail(before_, start + place.Before(), place.Goes());
		return tail(now_, start + place.At(), place.Comes());
	}

   private:
	static constexpr DWRITE_FONT_WEIGHT kBold = DWRITE_FONT_WEIGHT_SEMI_BOLD;
	// Of its digits.
	static float LengthOf(Ui& ui, const std::wstring& text) {
		const size_t end = NumberEnd(text);
		return WidthOf(ui, end ? text.substr(0, end) : text, kFigurePx, kBold, true);
	}
	Presence seen_;
	Figure now_, before_;
	std::wstring from_;
	int of_ = -1;
	double at_ = -10.0;
	float mix_ = 1.0f;
	bool counts_ = false, glides_ = false, atOnce_ = false;
};

// The arrow of a button that asks again. It goes round while that takes, and always ends its turn.
class TurningArrow {
   public:
	// In degrees.
	float Step(bool turns) {
		constexpr float kPace = 400.0f, kPicksUp = 0.12f;   // degrees a second, and seconds
		if (ReduceMotion()) return angle_ = goal_ = 0.0f;
		if (turns) {
			angle_.velocity += (kPace - angle_.velocity) * (1.0f - std::exp(-g_frame.dt / kPicksUp));
			angle_.value += angle_.velocity * g_frame.dt;
			goal_ = 360.0f * std::ceil((angle_ + 90.0f) / 360.0f);   // far enough to slow down
		} else if (!angle_.Step(goal_, g_frame.dt, 0.55f, 1.0f, 0.1f)) {
			return angle_ = goal_ = 0.0f;
		}
		KeepAnimating();
		return angle_;
	}

   private:
	SpringFloat angle_;
	float goal_ = 0.0f;
};

}
