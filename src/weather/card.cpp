// The weather card, drawn from a prepared view whose texts are already formatted.
namespace Weather {
using namespace IslandUI;
using namespace FigureUI;

struct Reading { std::wstring text = L"--"; float level = -1.0f; };   // level: 0..1 up its graph; < 0: unknown
struct HourView {
    std::wstring time, temp, chance, amount;   // chance: "40%" or empty. amount: of rain or snow in its three hours, "3.6"
    IslandWeather::Look look;
    int minutes = 0;                   // local minutes after today's midnight (tomorrow: + 1440)
    int chanceRain = -1, chanceSnow = -1;
    double precipMm = -1, windKmph = -1, gustKmph = -1;
    int event = 0;                     // 1 sunrise, 2 sunset: time, symbol and the word instead of a forecast
    std::array<Reading, 4> readings;   // UV index, humidity, visibility, pressure
};

struct Card {
    bool hasData = false;
    bool imperial = false;   // wind in mph
    std::wstring city, temp, headline, highLow, loading;
    std::wstring age;        // "Updated 2h ago" for an old reading, or empty
    IslandWeather::Look look;
    std::vector<HourView> hours;
    // What the modes after the first are about now: "Wind", "15" "km/h" "SW", "Gusts 28 km/h".
    struct Detail { std::wstring name, value, unit, aside, note; };
    std::array<Detail, 6> details;   // precipitation, wind, then in the order of HourView::readings
};

// What the card's numbers say: the large one, then the hours'. Empty where there is none in that place.
using Figures = std::array<std::wstring, 7>;
// Where sunrise and sunset are in the strip, below its top. They stay from mode to mode and move to their new place.
struct EventSpot {
    Animated y, half, wordY, wordPx;   // the middle of the symbol, half its size, the middle of the word under it and that word's size
};

// The switch above the hourly strip: conditions, precipitation, wind, then a graph for each of HourView::readings.
struct Chrome {
    std::vector<int> tabs;        // the modes on the switch. One alone needs no switch
    int mode = 0, prevMode = 0;   // 0 conditions, 1 precipitation, 2 wind, 3.. the graphs
    float mix = 1.0f;             // 0..1: how far the strip has crossed from prevMode to mode
    float selPos = 0.0f;          // the selected capsule, in segments (springs between them)
    float hover[kModes] = {};     // by mode, like press
    float press[kModes] = {};
    GraphShape graphFrom;         // what the graph looked like when the mode changed
    GraphShape graph;             // out: what it looks like now
    Figures figuresFrom, figures;   // the same for the numbers
    UnitPlace* unit = nullptr;      // of the sign or unit after the large number
    Decimals* decimals = nullptr;   // of the large number
    std::array<Animated, 6>* hourEnds = nullptr;   // how far right of its column's middle each hour's number ends
    EventSpot* eventAt = nullptr;
    D2D1_RECT_F switchRect{};     // out: where the switch was drawn
};

// Wind teal.
const D2D1_COLOR_F kWindTeal = Rgb(0x14BCC8);

// Rain intensity to the precipitation bar's height, on three bands:
// light (< 2.5 mm/h), moderate (< 7.6), heavy.
inline float PrecipLevel(double mm) {
    if (!(mm > 0.05)) return 0.0f;
    const float v = float(mm);
    const float f = v < 2.5f ? v / 2.5f / 3.0f : v < 7.6f ? (1.0f + (v - 2.5f) / 5.1f) / 3.0f : (2.0f + std::min(1.0f, (v - 7.6f) / 12.4f)) / 3.0f;
    return std::clamp(f, 0.08f, 1.0f);
}

constexpr float kGraphBand = 29.0f;
constexpr float kChangeSec = 0.48f;   // from one mode to another

// The graph of a mode: wind has the speed over the gusts, the others an area under a line, both coloured by height.
GraphShape GraphOf(const Card& v, int mode) {
    GraphShape out;
    if (mode < 2) return out;
    const size_t n = std::min<size_t>(v.hours.size(), 6);
    float fastest = 10.0f;
    for (size_t i = 0; i < n; ++i) fastest = std::max({fastest, float(v.hours[i].windKmph), float(v.hours[i].gustKmph)});
    std::vector<D2D1_POINT_2F> line, area;
    for (size_t i = 0; i < n; ++i) {
        const HourView& h = v.hours[i];
        const float at = (float(i) + 0.5f) / float(n);
        if (mode == 2) {
            if (h.windKmph < 0) continue;
            line.push_back({at, 1.0f + (kGraphBand - 1.0f) * float(h.windKmph) / fastest});
            area.push_back({at, 1.0f + (kGraphBand - 1.0f) * float(std::max(h.gustKmph, h.windKmph)) / fastest});
        } else if (const float level = h.event ? -1.0f : h.readings[mode - 3].level; level >= 0.0f) {
            line.push_back({at, 1.0f + (kGraphBand - 1.0f) * level});
        }
    }
    if (line.size() < 2) return out;
    out.alpha = 1.0f;
    out.areaAlpha = mode == 2 ? 0.28f : 0.34f;
    out.line = CurveThrough(line, 1.0f);
    out.area = area.empty() ? out.line : CurveThrough(area, 1.0f);

    struct Stop { float at; D2D1_COLOR_F color; };
    const std::vector<Stop> stops =
        mode == 2   ? std::vector<Stop>{{0.0f, kWindTeal}}
        : mode == 3 ? std::vector<Stop>{{0.0f, Rgb(0x30D158)}, {0.18f, Rgb(0x8FDB3F)}, {0.36f, Rgb(0xFFD60A)}, {0.6f, Rgb(0xFF9F0A)}, {0.8f, Rgb(0xFF453A)}, {1.0f, Rgb(0xBF5AF2)}}
        : mode == 4 ? std::vector<Stop>{{0.0f, Rgb(0x30B14C)}, {0.25f, Rgb(0x35B0C4)}, {0.7f, Rgb(0x2F8CFF)}, {1.0f, Rgb(0xB26BFF)}}
        : mode == 5 ? std::vector<Stop>{{0.0f, White(1)}}
                    : std::vector<Stop>{{0.0f, Rgb(0xDA3BF0)}};
    for (size_t i = 0; i < out.colors.size(); ++i) {
        const float at = static_cast<float>(i) / (GraphShape::kColors - 1);
        size_t k = 0;
        while (k + 1 < stops.size() && stops[k + 1].at <= at) ++k;
        out.colors[i] = k + 1 < stops.size() ? Mix(stops[k].color, stops[k + 1].color, (at - stops[k].at) / (stops[k + 1].at - stops[k].at)) : stops[k].color;
    }
    return out;
}

// Draws the card in the island's open content, 380 x 184 at a scale of 1. At the left the place and a large temperature,
// at the right the switch, the weather in words and the high and low, below them the coming hours. In a mode after the
// first, the left has its name and reading, and the right what to make of it.
//
// An hour's cloud is about twice as wide as the temperature's digits are tall. The other symbols share its scale.
class CardPainter {
   public:
    CardPainter(Ui& ui, D2D1_RECT_F rect, const Card& card, Chrome& chrome)
        : ui_(ui), v_(card), c_(chrome),
          left_(rect.left + ui.S(IslandSpacing::kEdge)), right_(rect.right - ui.S(IslandSpacing::kEdge)), middle_((rect.left + rect.right) * 0.5f),
          top_(rect.top + ui.S(IslandSpacing::kEdge - IslandSpacing::kTextLead)),
          rowTop_(rect.bottom - ui.S(IslandSpacing::kEdge - IslandSpacing::kTextLead) - ui.S(70)),
          hours_(std::span(card.hours).first(std::min<size_t>(card.hours.size(), 6))),
          changing_(chrome.mix < 1.0f && chrome.prevMode != chrome.mode),
          moved_(MovedAt(chrome.mix)),
          leaving_(1.0f - SmoothStep01(chrome.mix * 2.4f)), arriving_(changing_ ? SmoothStep01((chrome.mix - 0.25f) * 2.0f) : 1.0f),
          unitLeaving_(1.0f - SmoothStep01(chrome.mix * 5.0f)), unitArriving_(changing_ ? SmoothStep01((chrome.mix - 0.15f) * 2.5f) : 1.0f) {}

    void Draw() {
        DrawModes();
        StepLargeNumber();
        if (changing_) DrawNow(c_.prevMode, leaving_);
        DrawNow(c_.mode, arriving_);

        for (size_t i = 0; i < hours_.size(); ++i) hourCounts_[i] = Counts(i + 1, HourFigure(hours_[i], c_.mode), moved_);
        if (changing_) DrawHours(c_.prevMode, leaving_);
        DrawHours(c_.mode, arriving_);
        DrawEvents();

        // The graph bends from one mode's shape into the next.
        c_.graph = GraphOf(v_, c_.mode);
        if (changing_) c_.graph = Between(c_.graphFrom, c_.graph, moved_, SmoothStep01(c_.mix * 1.6f), ReduceMotion());
        DrawGraph(ui_, c_.graph, D2D1::RectF(left_, rowTop_ + S(70) - S(kGraphBand), right_, rowTop_ + S(70)));
    }

   private:
    using Id = WeatherSymbols::Id;
    static constexpr DWRITE_FONT_WEIGHT kBold = DWRITE_FONT_WEIGHT_SEMI_BOLD;
    // How far the numbers and the graph have come at a point of the change.
    static float MovedAt(float mix) { return 1.0f - std::pow(1.0f - std::min(mix, 1.0f), 3.0f); }
    static int Symbol(Id id) { return static_cast<int>(id); }
    float S(float x) const { return ui_.S(x); }

    void DrawModes() {
        const int segments = c_.tabs.size() > 1 ? static_cast<int>(c_.tabs.size()) : 0;
        if (!segments) return;
        switchWidth_ = SwitchSegment(segments) * static_cast<float>(segments) + 10.0f;
        // Box sizes give the glyph sizes on a 24 px capsule (its 70 px one scaled).
        static constexpr std::pair<Id, float> kGlyphs[kModes] = {{Id::CloudSunPlain, 15.6f}, {Id::Drop, 12.3f}, {Id::Wind, 12.0f}, {Id::SunMax, 15.2f},
                                                                 {Id::Humidity, 14.0f}, {Id::Eye, 15.6f}, {Id::Gauge, 13.6f}};
        const auto modeAt = [&](int i) { return c_.tabs[static_cast<size_t>(i)]; };
        c_.switchRect = DrawSwitch(ui_, right_, top_ + S(10.5f), segments, c_.selPos, [&](int i) { return c_.hover[modeAt(i)]; }, [&](int i, D2D1_POINT_2F at, float ink) {
            const auto& [glyph, box] = kGlyphs[modeAt(i)];
            const D2D1_COLOR_F white = White(ink);   // the switch's glyphs are plain white
            const float half = S(box * kSwitchHeight / 24.0f) * 0.5f * (1.0f - PointerMotion::kSink * c_.press[modeAt(i)]);
            SymbolById(ui_, Around(at, half, half), Symbol(glyph), 1.0f, &white);
        });
    }

    // On a change of mode a number counts to the next one in its place. Without one there, or without motion, it fades.
    bool Counts(size_t place, const std::wstring& to, float moved) {
        c_.figures[place] = changing_ && !ReduceMotion() ? Counted(c_.figuresFrom[place], to, moved) : std::wstring();
        if (!c_.figures[place].empty()) return true;
        c_.figures[place] = to;
        return false;
    }
    float LengthOf(const std::wstring& text) {
        const size_t end = NumberEnd(text);
        return WidthOf(ui_, end ? text.substr(0, end) : text, kFigurePx, kBold, true);
    }
    void StepLargeNumber() {
        const std::wstring& goal = c_.mode > 0 ? v_.details[c_.mode - 1].value : v_.temp;
        const float length = LengthOf(goal);
        const std::wstring& from = c_.figuresFrom[0];
        const bool longer = length > LengthOf(from) + 1.0f;
        const auto movedAt = [&](float mix) { return MovedAt(WaitsForUnit(mix, longer, kChangeSec)); };
        valueCounts_ = Counts(0, goal, movedAt(c_.mix));
        const auto width = [&](const std::wstring& text) { return WidthOf(ui_, text, kFigurePx, kBold, true); };
        const std::wstring wholeFrom = Decimals::Whole(from), wholeTo = Decimals::Whole(goal);
        const bool wider = width(wholeTo) > width(wholeFrom) + 1.0f;
        const auto wholeAt = [&](float sec) { return Counted(wholeFrom, wholeTo, MovedAt(WaitsForUnit(c_.mix + sec / kChangeSec, wider, kChangeSec))); };
        if (c_.decimals->Step(from, goal, valueCounts_, width, wholeAt)) {
            valueCounts_ = true;
            c_.figures[0] = wholeAt(0.0f) + c_.decimals->Now();
            c_.unit->Step(length, [&](float sec) { return c_.decimals->LengthAt(sec, width(wholeAt(sec)), width); });
        } else if (changing_ && !valueCounts_) c_.unit->Put(length);
        else c_.unit->Step(length, [&](float sec) { return valueCounts_ ? LengthOf(Counted(c_.figuresFrom[0], goal, movedAt(c_.mix + sec / kChangeSec))) : length; });
        glides_ = valueCounts_ || (!changing_ && c_.unit->Comes() < 1.0f);
    }

    // What it is now: the name and the large value at the left, and what goes with them under the switch.
    void DrawNow(int mode, float alpha) {
        if (alpha <= 0.003f && !(valueCounts_ && mode == c_.mode)) return;
        const Card::Detail* detail = mode > 0 ? &v_.details[mode - 1] : nullptr;
        Text(ui_, detail ? detail->name : v_.city, 15, kBold, D2D1::RectF(left_, top_, right_ - S(switchWidth_), top_ + S(20)), White(alpha));
        const std::wstring& value = detail ? detail->value : v_.temp;
        const size_t end = NumberEnd(value);
        const std::wstring sign = end ? value.substr(end) : std::wstring();
        const float unitAlpha = !glides_ ? alpha : mode == c_.mode ? c_.unit->Comes() : c_.unit->Goes(), start = left_ - S(2);
        const float unit = mode == c_.mode ? c_.unit->At() : c_.unit->Before();
        const auto figure = [&](const std::wstring& text, float at, float a) {
            Text(ui_, text, kFigurePx, kBold, D2D1::RectF(at, top_ + S(6), right_, top_ + S(80)), White(a), DWRITE_TEXT_ALIGNMENT_LEADING,
                 DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);   // digits of one width, so it doesn't wobble as it counts
        };
        if (!glides_) {
            figure(value, start, alpha);
        } else {
            if (mode == c_.mode) {
                // On its way a number can be a little wider than where it ends: "1,008" and "1,013". It is drawn that much
                // narrower then, so it stays clear of the unit.
                const bool apart = c_.decimals->Apart();
                const std::wstring digits = apart ? Decimals::Whole(c_.figures[0]) : c_.figures[0].substr(0, NumberEnd(c_.figures[0]));
                const float width = LengthOf(digits), clear = c_.unit->Comes() > 0.0f ? unit : c_.unit->Goes() > 0.0f ? c_.unit->Before() : width, room = width < clear * 1.2f ? clear : width;
                const Transformed fits(ui_.rt, D2D1::Matrix3x2F::Scale(std::min(1.0f, room / std::max(width, 1.0f)), 1.0f, {start, 0.0f}));
                figure(digits, start, 1.0f);
                if (apart) {
                    const UnitPlace& place = c_.decimals->Place();
                    figure(c_.decimals->Before(), start + place.Before(), place.Goes());
                    figure(c_.decimals->Now(), start + place.At(), place.Comes());
                }
            }
            if (!sign.empty()) figure(sign, start + unit, unitAlpha);
        }
        if (!detail) return DrawInWords(alpha);
        const float valueEnd = glides_ ? unit + (sign.empty() ? 0.0f : WidthOf(ui_, sign, kFigurePx, kBold, true)) : WidthOf(ui_, value, kFigurePx, kBold, true);
        DrawAfterValue(*detail, start + valueEnd, unitAlpha, alpha);
    }
    // The unit, what comes after it and the note are smaller, on the value's baseline.
    void DrawAfterValue(const Card::Detail& detail, float at, float unitAlpha, float alpha) {
        constexpr float kUnit = 22.0f;
        const float base = top_ + S(43) + BaselineFromMiddle(ui_, kFigurePx, kBold), y = base - BaselineFromMiddle(ui_, kUnit, kBold);
        for (const auto& [text, color] : {std::pair{&detail.unit, White(unitAlpha)}, {&detail.aside, SystemColor::A(SystemColor::kSecondaryLabel, unitAlpha)}}) {
            if (text->empty()) continue;
            at += S(4);
            Text(ui_, *text, kUnit, kBold, D2D1::RectF(at, y - S(20), right_, y + S(20)), color);
            at += WidthOf(ui_, *text, kUnit, kBold);
        }
        const float noteY = base - BaselineFromMiddle(ui_, 13, kBold);
        Text(ui_, detail.note, 13, kBold, D2D1::RectF(at + S(10), noteY - S(9), right_, noteY + S(9)), White(alpha), DWRITE_TEXT_ALIGNMENT_TRAILING);
        Text(ui_, v_.age, 12, DWRITE_FONT_WEIGHT_MEDIUM, D2D1::RectF(at + S(10), noteY - S(27), right_, noteY - S(9)), SystemColor::A(SystemColor::kSecondaryLabel, alpha),
             DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
    // "Light rain" with its symbol, over the high and low. An old reading has its age there instead: that day may be over.
    void DrawInWords(float alpha) {
        const float from = middle_ - S(20);
        const auto line = [&](const std::wstring& text, float x, float y, const D2D1_COLOR_F& ink) {
            Text(ui_, text, 13, kBold, D2D1::RectF(x, top_ + S(y), right_, top_ + S(y + 17)), SystemColor::A(ink, alpha), DWRITE_TEXT_ALIGNMENT_TRAILING);
        };
        line(v_.headline, from, 34, White(1));
        if (v_.age.empty()) line(v_.highLow, middle_ - S(40), 51, White(1));
        else line(v_.age, middle_ - S(40), 51, SystemColor::kSecondaryLabel);
        const float words = std::min(WidthOf(ui_, v_.headline, 13, kBold), right_ - from), box = S(22);
        const int symbol = SymbolFor(v_.look);
        const float width = symbol >= 0 ? SymbolSize(symbol, box).width : box * 0.8f;
        SymbolById(ui_, Around({right_ - words - S(6) - width * 0.5f, top_ + S(42.5f)}, box * 0.5f, box * 0.5f), symbol, alpha);
    }

    // From the wind on, the hours have their number in the same place.
    std::wstring HourFigure(const HourView& h, int mode) const {
        if (mode < 2 || h.event) return {};
        if (mode > 2) return h.readings[mode - 3].text;
        return h.windKmph >= 0 ? std::to_wstring(static_cast<int>(std::lround(h.windKmph * (v_.imperial ? 0.621371 : 1.0)))) : L"--";
    }
    struct Column { float left, right, middle; };
    Column ColumnOf(size_t i) const {
        const float width = (right_ - left_) / static_cast<float>(hours_.size()), from = left_ + width * static_cast<float>(i);
        return {from, from + width, (from + from + width) * 0.5f};
    }
    void DrawHours(int mode, float alpha) {
        if (alpha <= 0.003f && mode != c_.mode) return;   // the current mode always draws the times
        for (size_t i = 0; i < hours_.size(); ++i) {
            const HourView& h = hours_[i];
            const Column at = ColumnOf(i);
            // The times are the same in every mode, so they stay put while the rest crossfades.
            if (alpha >= 0.999f || mode == c_.mode) InColumn(at, h.time, 11.5f, 0, 15, SystemColor::kSecondaryLabel);
            if (h.event) continue;   // DrawEvents
            if (mode >= 2 && (!hourCounts_[i] || mode == c_.mode)) DrawHourFigure(i, at, mode, alpha);
            if (mode == 0) DrawHourWeather(h, at, alpha);
            if (mode == 1) DrawHourRain(h, at, alpha);
        }
        ID2D1SolidColorBrush* line = mode >= 3 && !hours_.empty() ? ui_.Color(White(Fill::kLine * alpha)) : nullptr;
        for (int k = 0; line && k <= 2; ++k) {
            const float y = rowTop_ + S(70) - S(29) * static_cast<float>(k) * 0.5f;
            ui_.rt->FillRectangle(D2D1::RectF(left_, y - S(0.35f), right_, y + S(0.35f)), line);
        }
    }
    void InColumn(const Column& at, const std::wstring& text, float px, float from, float to, D2D1_COLOR_F color) {
        Text(ui_, text, px, kBold, D2D1::RectF(at.left, rowTop_ + S(from), at.right, rowTop_ + S(to)), color, DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    // The digits grow to the left of the last one. That glides to where it ends up, and the sign goes with it.
    void DrawHourFigure(size_t i, const Column& column, int mode, float alpha) {
        const std::wstring figure = HourFigure(hours_[i], mode), sign = figure.substr(NumberEnd(figure));
        bool glides = false;
        Animated& end = (*c_.hourEnds)[i];
        if (mode == c_.mode) {
            const float goal = WidthOf(ui_, figure, 13, kBold) * 0.5f - WidthOf(ui_, sign, 13, kBold);
            if (changing_ && !hourCounts_[i]) end = goal;
            else end.To(goal, 0.26f, 1.0f, 0.05f);
            glides = hourCounts_[i] || std::fabs(end - goal) > 0.05f;
        }
        if (!glides) return InColumn(column, figure, 13, 16, 33, White(alpha));
        const float split = column.middle + end;
        const auto part = [&](const std::wstring& text, float from, float to, float a, DWRITE_TEXT_ALIGNMENT side) {
            if (!text.empty()) Text(ui_, text, 13, kBold, D2D1::RectF(from, rowTop_ + S(16), to, rowTop_ + S(33)), White(a), side);
        };
        part(c_.figures[i + 1].substr(0, NumberEnd(c_.figures[i + 1])), column.left - S(10), split, 1.0f, DWRITE_TEXT_ALIGNMENT_TRAILING);
        part(sign, split, column.right + S(10), unitArriving_, DWRITE_TEXT_ALIGNMENT_LEADING);
        if (!changing_) return;
        const std::wstring before = HourFigure(hours_[i], c_.prevMode);
        part(before.substr(NumberEnd(before)), split, column.right + S(10), unitLeaving_, DWRITE_TEXT_ALIGNMENT_LEADING);
    }
    // The symbol centred between time and temperature, together with the chance of rain if there is one.
    void DrawHourWeather(const HourView& h, const Column& at, float alpha) {
        const float box = S(25);
        const int symbol = SymbolFor(h.look);
        const float height = symbol >= 0 ? SymbolSize(symbol, box).height : box * 0.6f;
        float y = rowTop_ + S(33.5f);
        if (!h.chance.empty()) {
            const float chanceHeight = S(7.5f), gap = S(3.5f), blockTop = y - (height + gap + chanceHeight) * 0.5f;
            y = blockTop + height * 0.5f;
            const float chanceY = blockTop + height + gap + chanceHeight * 0.5f;
            Text(ui_, h.chance, 10.5f, kBold, D2D1::RectF(at.left, chanceY - S(7), at.right, chanceY + S(7)), SystemColor::A(kRainBlue, alpha), DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        SymbolById(ui_, Around({at.middle, y}, box * 0.5f, box * 0.5f), symbol, alpha);
        InColumn(at, h.temp, 14, 52, 70, SystemColor::A(White(1), alpha));
    }
    // A bar on a track marked in thirds (light, moderate, heavy), white for snow and blue for rain, over how much it is.
    // The unit is beside the total. The chance is among the conditions.
    void DrawHourRain(const HourView& h, const Column& at, float alpha) {
        const bool snow = h.chanceSnow > std::max(h.chanceRain, 0);
        const D2D1_COLOR_F tint = snow ? White(1) : kRainBlue;
        const float round = S(5);
        const D2D1_RECT_F track = D2D1::RectF(at.middle - S(18) * 0.5f, rowTop_ + S(19), at.middle + S(18) * 0.5f, rowTop_ + S(51));
        const float height = track.bottom - track.top;
        if (ID2D1SolidColorBrush* b = ui_.Color(White(Fill::kLine * alpha))) ui_.rt->FillRoundedRectangle(D2D1::RoundedRect(track, round, round), b);
        ID2D1SolidColorBrush* dots = ui_.Color(White(0.26f * alpha));
        for (int k = 1; dots && k <= 2; ++k) {
            const float y = track.bottom - height * static_cast<float>(k) / 3.0f;
            for (float x = track.left + S(2.5f); x < track.right - S(2.5f); x += S(2.6f)) ui_.rt->FillRectangle(D2D1::RectF(x, y - S(0.4f), x + S(1.2f), y + S(0.4f)), dots);
        }
        if (const float level = PrecipLevel(h.precipMm); level > 0.0f) {
            const float bar = std::max(S(3), height * level * (ReduceMotion() ? 1.0f : alpha)), ends = std::min(round, bar * 0.5f);
            if (ID2D1SolidColorBrush* b = ui_.Color(SystemColor::A(tint, alpha)))
                ui_.rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(track.left, track.bottom - bar, track.right, track.bottom), ends, ends), b);
        }

        if (h.amount == L"0" || h.precipMm < 0) return InColumn(at, h.amount, 10.5f, 55, 69, SystemColor::A(SystemColor::kSecondaryLabel, alpha));
        // A snowflake (white) or drop (blue) leads the number, the pair centred.
        const int glyph = Symbol(snow ? Id::Snowflake : Id::Drop);
        const float box = S(snow ? 11.0f : 10.0f), width = SymbolSize(glyph, box).width, gap = S(2.5f), y = rowTop_ + S(62);
        const float x = at.middle - (width + gap + WidthOf(ui_, h.amount, 10.5f, kBold)) * 0.5f;
        SymbolById(ui_, Around({x + width * 0.5f, y}, box * 0.5f, box * 0.5f), glyph, alpha, &tint);
        Text(ui_, h.amount, 10.5f, kBold, D2D1::RectF(x + width + gap, y - S(7), at.right + S(20), y + S(7)), White(alpha));
    }

    // Sunrise and sunset have a symbol where the others have their reading, and a word under it. Both only move and
    // change size. Over a graph there is no room for the word, so there it fades.
    void DrawEvents() {
        const auto hasWord = [](int mode) { return mode < 2; };
        EventSpot& at = *c_.eventAt;
        at.y.To(c_.mode < 2 ? 33.5f : 25.0f, Springs::kSlide, 0.05f);
        at.half.To(c_.mode < 2 ? 12.5f : 9.0f, Springs::kSlide, 0.05f);
        const bool comes = changing_ && !hasWord(c_.prevMode), goes = changing_ && hasWord(c_.prevMode);
        if (hasWord(c_.mode)) {
            const float y = 61.5f, px = c_.mode == 0 ? kWord : kSmallWord;
            if (comes && arriving_ <= 0.003f) at.wordY = y, at.wordPx = px;   // out of sight: nothing to come from
            at.wordY.To(y, Springs::kSlide, 0.05f);
            at.wordPx.To(px, Springs::kSlide, 0.02f);
        }
        const float word = hasWord(c_.mode) ? (comes ? arriving_ : 1.0f) : goes ? leaving_ : 0.0f;
        for (size_t i = 0; i < hours_.size(); ++i) {
            const HourView& h = hours_[i];
            if (!h.event) continue;
            const Column column = ColumnOf(i);
            const float half = S(at.half);
            SymbolById(ui_, Around({column.middle, rowTop_ + S(at.y)}, half, half), Symbol(h.event == 1 ? Id::Sunrise : Id::Sunset), 1.0f);
            if (word > 0.003f) DrawEventWord(h.temp, column, at, word);
        }
    }
    // On its way it is the large word made smaller. At rest it is the font's own cut for that size.
    void DrawEventWord(const std::wstring& text, const Column& column, const EventSpot& at, float alpha) {
        const float y = rowTop_ + S(at.wordY), room = (column.right - column.left) * 0.5f + S(4), px = at.wordPx;
        const float cut = std::fabs(px - kSmallWord) < 0.03f ? kSmallWord : kWord, zoom = cut == kSmallWord ? 1.0f : px / kWord;
        const Transformed zoomed(ui_.rt, D2D1::Matrix3x2F::Scale(zoom, zoom, {column.middle, y}));
        Text(ui_, text, cut, kBold, D2D1::RectF(column.middle - room / zoom, y - S(9), column.middle + room / zoom, y + S(9)), White(alpha), DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    static constexpr float kWord = 14.0f, kSmallWord = 10.5f;
    Ui& ui_;
    const Card& v_;
    Chrome& c_;
    const float left_, right_, middle_, top_, rowTop_;   // rowTop_: the hours'. Their last line ends kEdge above the bottom
    const std::span<const HourView> hours_;
    const bool changing_;                                // from one mode to another
    const float moved_;                                  // sets off at once and eases into place
    const float leaving_, arriving_, unitLeaving_, unitArriving_;
    float switchWidth_ = 0.0f;                           // design px
    bool valueCounts_ = false, glides_ = false;          // the large number
    std::array<bool, 6> hourCounts_{};
};

void DrawCard(Ui& ui, D2D1_RECT_F rect, const Card& card, Chrome& chrome) {
    chrome.switchRect = D2D1::RectF();
    if (card.hasData) CardPainter(ui, rect, card, chrome).Draw();
    else Text(ui, card.loading, 15, DWRITE_FONT_WEIGHT_SEMI_BOLD, rect, SystemColor::kSecondaryLabel, DWRITE_TEXT_ALIGNMENT_CENTER);
}

}  // namespace Weather
