// Figures and graphs
//
// For the pages with a large figure: numbers that count to the next one, graphs that bend into each other, and the
// switch at the top right.
namespace FigureUI {
using namespace IslandUI;

// How high the line and the area are at even steps from left to right, in design pixels above the bottom of the band,
// and the line's colors from the bottom up.
struct GraphShape {
    static constexpr int kSteps = 336, kColors = 21;
    float shift = 0.0f;   // its points sit this much of a step to the left, to stay on the same spots of a line that moves
    std::array<float, kSteps + 1> line{}, area{};
    std::array<D2D1_COLOR_F, kColors> colors{};
    float alpha = 0.0f, areaAlpha = 0.34f;   // alpha: 0 when there is none
};
// `t` of the way from one to the other, and `colored` for the colors. A graph with nothing before it rises from the bottom, and sinks when nothing
// comes after it. `still`: it only fades.
GraphShape Between(GraphShape from, GraphShape to, float t, float colored, bool still) {
    const auto borrow = [still](GraphShape& none, const GraphShape& other) {
        if (none.alpha > 0.0f) return;
        none.colors = other.colors, none.areaAlpha = other.areaAlpha;
        if (still) none.line = other.line, none.area = other.area;
    };
    borrow(from, to), borrow(to, from);
    if (still && from.alpha > 0.0f && to.alpha > 0.0f) from = to, from.alpha = 0.0f;
    const auto mix = [t](float a, float b) { return a + (b - a) * t; };
    for (size_t i = 0; i < to.line.size(); ++i) to.line[i] = mix(from.line[i], to.line[i]), to.area[i] = mix(from.area[i], to.area[i]);
    for (size_t i = 0; i < to.colors.size(); ++i) to.colors[i] = IslandUI::Mix(from.colors[i], to.colors[i], colored);
    to.alpha = mix(from.alpha, to.alpha), to.areaAlpha = mix(from.areaAlpha, to.areaAlpha);
    return to;
}

// One page's figures and graph turning into another's. `mix`: how much of kSec has gone by, 0..1.
struct Change {
    static constexpr float kSec = 0.48f;
    static constexpr Spring kSpring{0.34f, 1.0f};   // a number that went past its end would count back
    static float MovedAt(float mix) {
        if (mix >= 1.0f) return 1.0f;
        return ReduceMotion() ? SmoothStep01(mix) : SpringCurve(mix * kSec, kSpring);
    }
    // Changed again on the way, it keeps its speed: from the last two frames, `frame` seconds apart, it goes on in the
    // same direction.
    static float Onward(float mix, float frame) {
        const float sec = mix * kSec;
        return frame > 0.0f && !ReduceMotion() ? sec / (1.0f + kTau / kSpring.response * sec) / frame : 0.0f;
    }
};
// The graph to go on from, for that.
GraphShape Further(GraphShape last, const GraphShape& before, float onward) {
    if (onward <= 0.0f || last.alpha <= 0.0f || before.alpha <= 0.0f || std::fabs(last.shift - before.shift) > 0.5f) return last;
    for (size_t i = 0; i < last.line.size(); ++i) {
        last.line[i] += (last.line[i] - before.line[i]) * onward;
        last.area[i] += (last.area[i] - before.area[i]) * onward;
    }
    return last;
}

// Where the number at the start of a text ends, and its sign (%, a degree) begins. 0: it doesn't start with one.
size_t NumberEnd(const std::wstring& s) {
    const auto digit = [&](size_t i) { return i < s.size() && s[i] >= L'0' && s[i] <= L'9'; };
    size_t i = !s.empty() && s[0] == L'-' ? 1 : 0;
    if (!digit(i)) return 0;
    while (digit(i) || (i < s.size() && (s[i] == L',' || s[i] == L'.') && digit(i + 1))) ++i;
    return i;
}
// `t` of the way from one number to another, without a sign. Decimals count by themselves and come and go one by one:
// "9" on its way to "0.57" is "7.1" and "2.43", and never "2.99". Empty if either isn't a number.
std::wstring Counted(const std::wstring& from, const std::wstring& to, float t) {
    struct Number { double value = 0.0; int decimals = 0; };
    const auto read = [](std::wstring s) -> std::optional<Number> {
        s.resize(NumberEnd(s));
        if (s.empty()) return {};
        std::erase(s, L',');
        const size_t point = s.find(L'.');
        return Number{std::wcstod(s.c_str(), nullptr), point == s.npos ? 0 : static_cast<int>(s.size() - point - 1)};
    };
    const auto a = read(from), b = read(to);
    if (!a || !b) return {};
    t = std::clamp(t, 0.0f, 1.0f);
    const int decimals = static_cast<int>(std::lround(std::lerp(static_cast<float>(a->decimals), static_cast<float>(b->decimals), t)));
    double value = std::lerp(a->value, b->value, static_cast<double>(t));
    if (a->decimals + b->decimals > 0 && a->value >= 0.0 && b->value >= 0.0) {
        const double whole = std::round(std::lerp(std::floor(a->value), std::floor(b->value), static_cast<double>(t))), steps = std::pow(10.0, decimals);
        const double part = std::lerp(a->value - std::floor(a->value), b->value - std::floor(b->value), static_cast<double>(t));
        value = whole + std::floor(part * steps + 1e-6) / steps;   // cut off rather than rounded, or .97 would add one to the whole
    }
    std::wstring out = std::format(L"{:.{}f}", std::fabs(value) < 0.5 * std::pow(10.0, -decimals) ? 0.0 : value, decimals);
    const size_t whole = std::min(out.find(L'.'), out.size());
    if (whole > (out[0] == L'-' ? 4u : 3u)) out.insert(whole - 3, L",");
    return out;
}
// The same for the numbers in two texts, while each keeps its own words: "Gusts 28 km/h" and "Gusts 17 mph". Those with
// another count of numbers stay as they are.
void CountNumbers(std::wstring& from, std::wstring& to, float t) {
    struct Place { size_t at, length; };
    const auto numbersIn = [](const std::wstring& text) {
        std::vector<Place> out;
        for (size_t i = 0; i < text.size();) {
            const size_t length = NumberEnd(text.substr(i));
            if (length) out.push_back({i, length});
            i += std::max<size_t>(length, 1);
        }
        return out;
    };
    const std::vector<Place> a = numbersIn(from), b = numbersIn(to);
    if (from == to || a.size() != b.size()) return;
    for (size_t i = a.size(); i-- > 0;) {   // from the end, so the places before it stay right
        const std::wstring now = Counted(from.substr(a[i].at, a[i].length), to.substr(b[i].at, b[i].length), t);
        from.replace(a[i].at, a[i].length, now), to.replace(b[i].at, b[i].length, now);
    }
}

// The unit after a number that counts to another. Moving with the digits, it would look jumpy, so it doesn't move: the
// new one comes up where it belongs once the digits are clear of that, and the old one goes where it was. A number that
// gets longer waits for that (WaitsForUnit). Places are from the number's start.
struct UnitPlace {
    static constexpr float kGoes = 0.10f;   // seconds, for the one before
    // `same`: the next unit is the same one. If its place is as well, it stays.
    void Changes(bool same = false) { fresh_ = true, same_ = same; }
    // Without a number that counts: there at once.
    void Put(float place) {
        at_ = place;
        fresh_ = false;
        since_ = -10.0;
    }
    // `end`: where it belongs. `lengthIn(sec)`: how long the number will be that much later.
    template <class LengthIn>
    void Step(float end, const LengthIn& lengthIn, float soonest = 0.07f) {
        soonest_ = soonest;
        if (std::exchange(fresh_, false) && !(same_ && std::fabs(end - at_) < 0.1f)) {
            goneFrom_ = Comes();
            before_ = at_;
            at_ = end;
            since_ = g_frame.now;
            // A number can be longer on its way than where it ends. A little is fine, and is drawn narrower then.
            clearAt_ = 0.0f;
            // One that gets longer has to be about there first: "5" on its way to "1,030" would be far from its "hPa".
            for (float sec = 0.0f; sec < kLooks; sec += 0.01f) {
                const float length = lengthIn(sec);
                if (length > end + 1.5f || (end >= before_ && length < 0.85f * end)) clearAt_ = sec + 0.01f;
            }
        }
        at_ = end;
        if (Comes() < 1.0f) KeepAnimating();
    }
    float At() const { return at_; }
    float Before() const { return before_; }
    // In seconds after the change.
    float StartsAfter() const { return std::max(clearAt_, soonest_); }
    // How much there is to see of the new one, and of the one before.
    float Comes() const { return FadeIn(MotionSince(since_, g_frame.now) - StartsAfter(), Fades::kOut); }
    float Goes() const { return goneFrom_ * FadeOut(MotionSince(since_, g_frame.now), Fades::kGone); }
    float ComingFor() const { return std::max(0.0f, MotionSince(since_, g_frame.now) - StartsAfter()); }

   private:
    static constexpr float kLooks = 0.5f;   // a number counts for a little less
    float at_ = 0.0f, clearAt_ = 0.0f, soonest_ = 0.07f, goneFrom_ = 1.0f;   // the second and third in seconds after since_
    float before_ = 0.0f;
    double since_ = -10.0;
    bool fresh_ = false, same_ = false;
};

// How far along a number is, `mix` of the way through a change that takes `seconds`. One that gets longer starts when the unit
// before it has gone, since its digits go there.
float WaitsForUnit(float mix, bool longer, float seconds) {
    const float waits = longer ? UnitPlace::kGoes / seconds : 0.0f;
    return std::max(0.0f, (mix - waits) / (1.0f - waits));
}

// The decimals of a large number that counts to one with others: "9" to "0.57". Digit by digit, they would look jumpy,
// so only the whole number counts. The old decimals fade where they were, and the new ones come up where they belong
// and count from .00.
struct Decimals {
    static std::wstring Whole(const std::wstring& s) { return s.substr(0, std::min(s.find(L'.'), NumberEnd(s))); }
    static std::wstring Part(const std::wstring& s) {
        const size_t end = NumberEnd(s), point = std::min(s.find(L'.'), end);
        return s.substr(point, end - point);
    }
    void Changes() { fresh_ = true; }
    // `counts`: the number is on its way. `wholeAt(sec)`: the whole number that much later. Says whether they are on their own.
    template <class Width, class WholeAt>
    bool Step(const std::wstring& from, const std::wstring& to, bool counts, const Width& width, const WholeAt& wholeAt) {
        const float place = width(to.substr(0, NumberEnd(to))) - width(Part(to));
        if (std::exchange(fresh_, false)) {
            before_ = Part(from), after_ = Part(to);
            apart_ = counts && NumberEnd(from) && NumberEnd(to) &&
                     (before_.size() != after_.size() || (!after_.empty() && Whole(from).size() != Whole(to).size()));
            if (apart_) place_.Changes();
        }
        apart_ = apart_ && (counts || place_.Comes() < 1.0f || (!after_.empty() && place_.ComingFor() < kCounts));
        if (apart_) KeepAnimating();
        if (apart_) place_.Step(place, [&](float sec) { return width(wholeAt(sec)); }, UnitPlace::kGoes);   // the unit before may have been there
        else place_.Put(place);
        return apart_;
    }
    bool Apart() const { return apart_; }
    // Empty until there is something to see of them.
    std::wstring Now() const {
        if (after_.empty() || place_.Comes() <= 0.0f) return {};
        const float left = 1.0f - std::min(1.0f, place_.ComingFor() / kCounts);
        return Counted(L"0" + std::wstring(1, L'.') + std::wstring(after_.size() - 1, L'0'), L"0" + after_, 1.0f - left * left).substr(1);
    }
    const UnitPlace& Place() const { return place_; }
    // While they are on their own: draw(text, place, alpha) for the old ones and the new.
    template <class Text>
    void Draw(const Text& draw) const {
        if (!apart_) return;
        draw(before_, place_.Before(), place_.Goes());
        draw(Now(), place_.At(), place_.Comes());
    }
    // `sec` from the change on.
    template <class Width>
    float LengthAt(float sec, float whole, const Width& width) const {
        if (sec < UnitPlace::kGoes && !before_.empty()) whole = std::max(whole, place_.Before() + width(before_));
        if (sec >= place_.StartsAfter() && !after_.empty()) whole = std::max(whole, place_.At() + width(after_));
        return whole;
    }

   private:
    static constexpr float kCounts = 0.34f;   // seconds
    UnitPlace place_;
    std::wstring before_, after_;
    bool fresh_ = false, apart_ = false;
};

// A page's large number on its way to another, and the place of the unit or sign after it. `width(text)`: how wide
// digits are in its font.
struct LargeNumber {
    UnitPlace unit;
    Decimals decimals;
    // Another number is next. `sameUnit`: with the same unit after it.
    void Changes(bool sameUnit = false) { unit.Changes(sameUnit), decimals.Changes(); }

    // The number `mix` of the way there, without its sign. Empty if either isn't a number.
    template <class Width>
    static std::wstring On(const std::wstring& from, const std::wstring& to, float mix, const Width& width) {
        const bool longer = width(to.substr(0, NumberEnd(to))) > width(from.substr(0, NumberEnd(from))) + 1.0f;
        return Counted(from, to, Change::MovedAt(WaitsForUnit(mix, longer, Change::kSec)));
    }
    // `counts`: the number is on its way. `end`: where the unit belongs. `put`: the unit is there at once, at this place.
    // While the decimals are on their own, returns the whole number that far, which is what to draw beside them.
    template <class Width>
    std::wstring Step(const std::wstring& from, const std::wstring& to, float mix, bool counts, float end, std::optional<float> put, const Width& width) {
        const std::wstring wholeFrom = Decimals::Whole(from), wholeTo = Decimals::Whole(to);
        const auto wholeAt = [&](float sec) { return On(wholeFrom, wholeTo, mix + sec / Change::kSec, width); };
        if (decimals.Step(from, to, counts, width, wholeAt)) unit.Step(end, [&](float sec) { return decimals.LengthAt(sec, width(wholeAt(sec)), width); });
        else if (put) unit.Put(*put);
        else unit.Step(end, [&](float sec) { return counts ? width(On(from, to, mix + sec / Change::kSec, width)) : end; });
        return decimals.Apart() ? wholeAt(0.0f) : std::wstring();
    }
};

// 0..1. The first and the last stay at the ends.
float PlaceOf(size_t step, float shift) {
    return step >= GraphShape::kSteps ? 1.0f : std::max(0.0f, static_cast<float>(step) - shift) / GraphShape::kSteps;
}

// A smooth curve through the points (Catmull-Rom), held flat to both ends and never under `least`. x runs from 0 to 1.
std::array<float, GraphShape::kSteps + 1> CurveThrough(std::vector<D2D1_POINT_2F> p, float least, float shift = 0.0f) {
    std::array<float, GraphShape::kSteps + 1> out;
    if (p.front().x > 0.0f) p.insert(p.begin(), D2D1::Point2F(0.0f, p.front().y));
    if (p.back().x < 1.0f) p.push_back(D2D1::Point2F(1.0f, p.back().y));
    size_t i = 0;
    for (size_t step = 0; step < out.size(); ++step) {
        const float at = PlaceOf(step, shift);
        while (i + 2 < p.size() && at > p[i + 1].x) ++i;
        const D2D1_POINT_2F p0 = p[i ? i - 1 : i], p1 = p[i], p2 = p[i + 1], p3 = p[i + 2 < p.size() ? i + 2 : i + 1];
        const auto bezier = [](float a, float b, float c, float d, float t) {
            const float u = 1.0f - t;
            return u * u * u * a + 3.0f * u * u * t * b + 3.0f * u * t * t * c + t * t * t * d;
        };
        // The curve only runs to the right. Points that are evenly apart make it run evenly, so the first guess is right;
        // others take a few steps along its slope, or halving where that leads out of what is left.
        const float x1 = p1.x + (p2.x - p0.x) / 6, x2 = p2.x - (p3.x - p1.x) / 6;
        float low = 0.0f, high = 1.0f, t = p2.x > p1.x ? std::clamp((at - p1.x) / (p2.x - p1.x), 0.0f, 1.0f) : 1.0f;
        for (int k = 0; k < 14; ++k) {
            const float off = bezier(p1.x, x1, x2, p2.x, t) - at;
            if (std::fabs(off) < 1e-6f) break;
            (off < 0.0f ? low : high) = t;
            const float u = 1.0f - t, slope = 3.0f * (u * u * (x1 - p1.x) + 2.0f * u * t * (x2 - x1) + t * t * (p2.x - x2));
            const float next = slope > 0.0f ? t - off / slope : low;
            t = next > low && next < high ? next : (low + high) * 0.5f;
        }
        out[step] = bezier(p1.y, std::max(least, p1.y + (p2.y - p0.y) / 6), std::max(least, p2.y - (p3.y - p1.y) / 6), p2.y, t);
    }
    return out;
}

// One page's texts giving way to another's. Changed again on the way, whichever of the two shows more is the one that
// leaves.
struct Handover {
    int before = 0;                          // the one that leaves
    float beforeFrom = 1.0f, nowFrom = 0.0f; // how much there was to see of each as it began
    // `mix`: how far it has come, 0..1.
    float Leaving(float mix) const { return beforeFrom * (1.0f - SmoothStep01(mix * 2.4f)); }
    float Arriving(float mix) const { return nowFrom + (1.0f - nowFrom) * SmoothStep01((mix - 0.25f) * 2.0f); }
    // From `now`, `mix` of the way there, on to `next`.
    void Turn(int now, int next, float mix) {
        const float seen = mix < 1.0f ? Arriving(mix) : 1.0f, old = mix < 1.0f ? Leaving(mix) : 0.0f;
        if (mix < 1.0f && next == before) *this = {now, seen, old};
        else if (seen >= old) *this = {now, seen, 0.0f};
        else *this = {before, old, 0.0f};
    }
};

void DrawGraph(Ui& ui, const GraphShape& g, const D2D1_RECT_F& band) {
    if (g.alpha <= 0.003f || !ui.factory) return;
    std::array<D2D1_GRADIENT_STOP, GraphShape::kColors> stops;
    for (size_t i = 0; i < stops.size(); ++i) stops[i] = {static_cast<float>(i) / (GraphShape::kColors - 1), SystemColor::A(g.colors[i], g.alpha)};
    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> colors;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> brush;
    if (FAILED(ui.rt->CreateGradientStopCollection(stops.data(), UINT32(stops.size()), &colors)) ||
        FAILED(ui.rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(band.left, band.bottom), D2D1::Point2F(band.left, band.top)),
                                                colors.Get(), &brush))) return;
    for (const bool area : {true, false}) {
        std::array<D2D1_POINT_2F, GraphShape::kSteps + 1> points;
        for (size_t i = 0; i < points.size(); ++i) {
            points[i] = {band.left + (band.right - band.left) * PlaceOf(i, g.shift), band.bottom - ui.S((area ? g.area : g.line)[i])};
        }
        Microsoft::WRL::ComPtr<ID2D1PathGeometry> shape;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(ui.factory->CreatePathGeometry(&shape)) || FAILED(shape->Open(&sink))) continue;
        sink->BeginFigure(area ? D2D1::Point2F(band.left, band.bottom) : points[0], area ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddLines(points.data(), UINT32(points.size()));
        if (area) sink->AddLine(D2D1::Point2F(band.right, band.bottom));
        sink->EndFigure(area ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
        if (FAILED(sink->Close())) continue;
        brush->SetOpacity(area ? g.areaAlpha : 1.0f);
        if (area) ui.rt->FillGeometry(shape.Get(), brush.Get());
        else ui.rt->DrawGeometry(shape.Get(), brush.Get(), ui.S(2));
    }
}

// A bar that unfolds into a graph of one color, and folds up again. It is one shape all the way: the bar gets as thin
// as the line and bends, while its color fills it up as it would on the way to 100%.
struct Unfolding {
    static constexpr float kBar = 4.0f, kLine = 2.0f;
    float open = 1.0f;    // 0 the bar .. 1 the graph
    float level = 0.0f;   // how far the bar is filled, 0..1
    float track = 0.0f;   // how strong the rest of it is

    // In design pixels.
    static float BarEnd(float width, float level) { return level > 0.004f ? std::max(kBar, width * level) : 0.0f; }
    float Thickness() const { return std::lerp(kBar, kLine, SmoothStep01(open / 0.4f)); }
    // It starts gently, and lands along with what else is opening.
    float Bend() const {
        const float t = std::clamp((open - 0.2f) / 0.8f, 0.0f, 1.0f);
        return t * t * (2.0f - t);
    }
    float ColorEnd(float width) const { return std::lerp(BarEnd(width, level), width, open); }
    // The rest of the bar goes once there is little left of it.
    float Track() const { return track * (1.0f - SmoothStep01((open - 0.85f) / 0.15f)); }
};
// `overFill` draws what lies between the graph's fill and its line.
template <class OverFill>
void DrawUnfolding(Ui& ui, const GraphShape& g, const D2D1_RECT_F& band, const Unfolding& u, float alpha, const OverFill& overFill) {
    const float width = (band.right - band.left) / ui.S(1), thick = u.Thickness(), half = thick * 0.5f, bend = u.Bend();
    // A graph that isn't there yet is still a bar.
    const float line = alpha * std::lerp(1.0f, g.alpha, SmoothStep01(u.open * 4.0f));
    if (!ui.factory || width <= thick || line <= 0.003f) return;
    const D2D1_COLOR_F color = g.colors.front();
    const float end = u.ColorEnd(width);

    const auto heightOf = [&](size_t i) { return std::lerp(Unfolding::kBar * 0.5f, g.line[i], bend); };
    const auto at = [&](float x, float height) { return D2D1::Point2F(band.left + ui.S(x), band.bottom - ui.S(height)); };
    // In design pixels from the left, `under` the line.
    const auto points = [&](float from, float to, float under) {
        std::vector<D2D1_POINT_2F> out;
        out.reserve(GraphShape::kSteps + 1);
        const auto put = [&](float x, float height) { out.push_back(at(x, std::max(0.0f, height - under))); };
        for (size_t i = 0; i < GraphShape::kSteps; ++i) {
            const float x0 = PlaceOf(i, g.shift) * width, x1 = PlaceOf(i + 1, g.shift) * width;
            if (x1 <= x0 || x1 < from || x0 > to) continue;
            const float y0 = heightOf(i), y1 = heightOf(i + 1), a = std::max(x0, from), b = std::min(x1, to);
            if (out.empty()) put(a, std::lerp(y0, y1, (a - x0) / (x1 - x0)));
            put(b, std::lerp(y0, y1, (b - x0) / (x1 - x0)));
        }
        return out;
    };
    const auto shapeOf = [&](const std::vector<D2D1_POINT_2F>& p, bool filled) {
        Microsoft::WRL::ComPtr<ID2D1PathGeometry> shape;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        if (p.empty() || FAILED(ui.factory->CreatePathGeometry(&shape)) || FAILED(shape->Open(&sink))) return Microsoft::WRL::ComPtr<ID2D1PathGeometry>();
        sink->BeginFigure(filled ? D2D1::Point2F(p.front().x, band.bottom) : p.front(), filled ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddLines(p.data(), UINT32(p.size()));
        if (filled) sink->AddLine(D2D1::Point2F(p.back().x, band.bottom));
        sink->EndFigure(filled ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
        return SUCCEEDED(sink->Close()) ? shape : Microsoft::WRL::ComPtr<ID2D1PathGeometry>();
    };
    // Its ends are round, and lie within the band.
    const auto stroke = [&](float to, ID2D1Brush* brush) {
        if (const auto shape = shapeOf(points(half, std::max(half + 0.01f, std::min(to, width) - half), 0.0f), false)) {
            ui.rt->DrawGeometry(shape.Get(), brush, ui.S(thick), ui.Round());
        }
    };

    if (const float left = u.Track() * line; left > 0.003f) {
        if (ID2D1SolidColorBrush* b = ui.Color(White(left))) stroke(width, b);
    }
    // At 0%, there is no dot to start from: it comes along with the color.
    const float ink = line * std::clamp(end / Unfolding::kBar, 0.0f, 1.0f);
    if (ink <= 0.003f) return;
    ID2D1SolidColorBrush* brush = ui.Color(color);
    if (!brush) return;
    const float before = brush->GetOpacity(), area = g.areaAlpha * SmoothStep01(u.open * 6.0f) * alpha * g.alpha;
    if (area > 0.003f) {
        // Up to the lower edge of the line, and to where its round end begins, until it reaches the end of the band.
        const float to = std::lerp(std::max(0.01f, end - half), width, SmoothStep01((u.open - 0.9f) * 10.0f));
        if (const auto shape = shapeOf(points(0.0f, std::min(to, std::max(0.01f, end)), half - 0.2f), true)) {
            brush->SetOpacity(before * area);
            ui.rt->FillGeometry(shape.Get(), brush);
        }
    }
    overFill();
    brush->SetOpacity(before * ink);
    stroke(end, brush);
    brush->SetOpacity(before);
}

// The switch at the top right of a page.
constexpr float kSwitchHeight = 28.0f;
struct SwitchLook {   // in design px
    struct Segment { int key; float place, seen; };   // place: how far its middle is from the right end
    std::vector<Segment> segments;
    float width = 0.0f, segment = 0.0f;   // of all of it, and of one
    float lit = 0.0f;                     // the light's place
    float alpha = 0.0f;
};
float SwitchSegment(int segments) { return std::clamp(182.0f / static_cast<float>(std::max(segments, 1)), 26.0f, 28.0f); }
// `selected` is a place between two segments while it moves.
SwitchLook SwitchAtRest(const std::vector<int>& keys, float selected) {
    SwitchLook look;
    look.segment = SwitchSegment(static_cast<int>(keys.size()));
    look.width = look.segment * static_cast<float>(keys.size());
    look.alpha = 1.0f;
    const auto placeOf = [&](float at) { return look.width - look.segment * (at + 0.5f); };
    for (size_t i = 0; i < keys.size(); ++i) look.segments.push_back({keys[i], placeOf(static_cast<float>(i)), 1.0f});
    look.lit = placeOf(selected);
    return look;
}

// Its segments come and go with a setting: those that stay glide to their new places, and the others fade. With only one
// left there is no switch, and all of it fades as it was.
class GlidingSwitch {
   public:
    // Once a frame. `chosen`: one of `keys`.
    void Step(const std::vector<int>& keys, int chosen) {
        const bool shows = keys.size() > 1, fresh = !seen_.Here() || look_.alpha <= 0.0f;
        look_.alpha = std::clamp(alpha_.To(shows ? 1.0f : 0.0f, Springs::kChange), 0.0f, 1.0f);
        if (!shows) return;
        const SwitchLook goal = SwitchAtRest(keys, static_cast<float>(std::ranges::find(keys, chosen) - keys.begin()));
        const bool others = std::exchange(keys_, keys) != keys, picked = std::exchange(chosen_, chosen) != chosen;
        if (others) lightBy_ = Springs::kSlide;
        else if (picked) lightBy_ = Springs::kPick;
        const auto glide = [fresh](Animated& value, float to, Spring by) {
            if (fresh) value = to;
            return value.To(to, by);
        };
        look_.width = glide(width_, goal.width, Springs::kSlide);
        look_.segment = glide(segment_, goal.segment, Springs::kSlide);
        look_.lit = glide(lit_, goal.lit, lightBy_);

        if (fresh) parts_.clear();
        look_.segments.clear();
        for (const SwitchLook::Segment& segment : goal.segments) {
            const auto [at, comes] = parts_.try_emplace(segment.key);
            Part& part = at->second;
            if (comes) part.place = segment.place, part.seen = fresh ? 1.0f : 0.0f;
            part.place.To(segment.place, Springs::kSlide);
        }
        for (auto& [key, part] : parts_) {
            const float seen = part.seen.To(std::ranges::contains(keys, key) ? 1.0f : 0.0f, Springs::kChange);
            if (seen > 0.0f) look_.segments.push_back({key, part.place, std::min(seen, 1.0f)});
        }
        std::ranges::sort(look_.segments, std::ranges::greater(), &SwitchLook::Segment::place);   // from left to right, as Tab goes through them
        std::erase_if(parts_, [&](const auto& part) { return part.second.seen.value <= 0.0f && !std::ranges::contains(keys, part.first); });
    }
    const SwitchLook& Look() const { return look_; }

   private:
    struct Part { Animated place, seen; };
    std::map<int, Part> parts_;
    std::vector<int> keys_;
    int chosen_ = -1;
    Spring lightBy_ = Springs::kPick;
    Animated alpha_, width_, segment_, lit_;
    SwitchLook look_;
    Presence seen_;
};

// `hover` gives 0..1 for a segment's key, and `icon` draws it. Returns where it is.
template <class Hover, class Icon>
D2D1_RECT_F DrawSwitch(Ui& ui, float right, float middle, const SwitchLook& look, const Hover& hover, const Icon& icon) {
    const auto S = [&](float x) { return ui.S(x); };
    constexpr float kInset = 2.0f;
    const float segW = look.segment, insetY = (kSwitchHeight - segW) * 0.5f + kInset;   // the lit part is round
    const float l = right - S(look.width), top = middle - S(kSwitchHeight) * 0.5f;
    const auto fill = [&](const D2D1_RECT_F& r, float radius, float alpha) {
        if (ID2D1SolidColorBrush* b = ui.Color(White(alpha * look.alpha))) ui.rt->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), b);
    };
    const auto light = [&](float place, float alpha) {
        const float x = right - S(place + 0.5f * segW);
        fill(D2D1::RectF(x + S(kInset), top + S(insetY), x + S(segW - kInset), top + S(kSwitchHeight - insetY)), S(segW - 2.0f * kInset) * 0.5f, alpha);
    };
    const D2D1_RECT_F all = D2D1::RectF(l, top, right, top + S(kSwitchHeight));
    fill(all, S(kSwitchHeight) * 0.5f, Fill::kCard);
    const auto away = [&](const SwitchLook::Segment& one) { return std::fabs(look.lit - one.place) / segW; };   // from the light, in segments
    ui.rt->PushAxisAlignedClip(all, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);   // one that goes doesn't stick out of a shorter switch
    for (const SwitchLook::Segment& one : look.segments) {
        const float pointed = hover(one.key) * one.seen * std::min(1.0f, away(one));
        if (pointed > 0.003f) light(one.place, Fill::kHover * pointed);
    }
    light(look.lit, 0.22f);
    // The one that is on is bright, and so is one that is pointed at. It changes along with the light.
    constexpr float kOff = 0.60f;
    for (const SwitchLook::Segment& one : look.segments) {
        const float on = SmoothStep01(1.0f - away(one)), bright = kOff + (1.0f - kOff) * std::max(on, std::clamp(static_cast<float>(hover(one.key)), 0.0f, 1.0f));
        icon(one.key, D2D1::Point2F(right - S(one.place), middle), bright * one.seen * look.alpha);
    }
    ui.rt->PopAxisAlignedClip();
    return all;
}

}
