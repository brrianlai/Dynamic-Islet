// The drawing toolkit every card shares: fonts, text, colors, spacing, and the weather glyphs.

// Shared spacing for the expanded cards, in content units. Everything sits kEdge in from the island's edges; text boxes
// start kTextLead higher so the visible glyph tops, not the line boxes, land on that line. The page dots are inside the
// right-hand margin.
namespace IslandSpacing {
    constexpr float kEdge = 22.0f;
    constexpr float kTextLead = 3.0f;
    constexpr float kInlineGap = 16.0f; // cover to title, title to bars
}

// For every lyric view.
namespace LyricsMotion {
    constexpr float kResponse = Springs::kLyrics.response;
    constexpr float kDamping = Springs::kLyrics.damping;
}

// How strongly things are filled is in tokens.cpp.
namespace SystemColor {
    inline D2D1_COLOR_F A(D2D1_COLOR_F c, float a) { c.a *= a; return c; }
    const D2D1_COLOR_F kLabel = D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f);
    const D2D1_COLOR_F kSecondaryLabel = D2D1::ColorF(235 / 255.0f, 235 / 255.0f, 245 / 255.0f, 0.60f);
    const D2D1_COLOR_F kFaintLabel = D2D1::ColorF(0x636366);   // a hint in an empty field, a day gone by
    const D2D1_COLOR_F kSeparator = D2D1::ColorF(84 / 255.0f, 84 / 255.0f, 88 / 255.0f, 0.60f);
    const D2D1_COLOR_F kRed = D2D1::ColorF(0xFF4245);
    const D2D1_COLOR_F kSoftRed = D2D1::ColorF(0xFF6165);   // for small icons and text
    const D2D1_COLOR_F kBlue = D2D1::ColorF(0x0091FF);
    const D2D1_COLOR_F kGreen = D2D1::ColorF(0x30D158);
    const D2D1_COLOR_F kCyan = D2D1::ColorF(0x3CD3FE);
    const D2D1_COLOR_F kPurple = D2D1::ColorF(0xDB34F2);
    const D2D1_COLOR_F kYellow = D2D1::ColorF(0xFFD600);
    const D2D1_COLOR_F kOrange = D2D1::ColorF(0xFF9230);
    const D2D1_COLOR_F kBackground = D2D1::ColorF(0.0f, 0.0f, 0.0f, 1.0f);
}
// One per reading with a graph: the system's and the weather's.
namespace Accent {
    const D2D1_COLOR_F kCpu = D2D1::ColorF(0x60AFFF);
    const D2D1_COLOR_F kGpu = D2D1::ColorF(0xBF92FF);
    const D2D1_COLOR_F kMemory = D2D1::ColorF(0xFFD35A);
    const D2D1_COLOR_F kDisk = D2D1::ColorF(0xFF983F);
    const D2D1_COLOR_F kNetwork = D2D1::ColorF(0x58D9EE);
    const D2D1_COLOR_F kBattery = D2D1::ColorF(0x63DC88);
    const D2D1_COLOR_F kPrecipitation = D2D1::ColorF(0x79BEFF);
    const D2D1_COLOR_F kWind = D2D1::ColorF(0x9ADECD);
    const D2D1_COLOR_F kUv = D2D1::ColorF(0xFBD477);
    const D2D1_COLOR_F kHumidity = D2D1::ColorF(0x88C9FF);
    const D2D1_COLOR_F kVisibility = D2D1::ColorF(0xAECFFF);
    const D2D1_COLOR_F kPressure = D2D1::ColorF(0xC6ACFF);
}

namespace IslandUI {

// The one place fonts are made. Segoe UI Variable comes in three cuts: Display from 20 px up, Text from 13 px, Small
// below, all by the size with the Size setting in it. A font chosen in settings is used for all three. Falls back to
// Segoe UI if the face can't be made.
constexpr const wchar_t* kDisplayFace = L"Segoe UI Variable Display";
constexpr const wchar_t* kTextFace = L"Segoe UI Variable Text";
constexpr const wchar_t* kSmallFace = L"Segoe UI Variable Small";
inline const wchar_t* FaceFor(float px, const std::wstring& custom) {
    if (!custom.empty()) return custom.c_str();
    return px >= 20.0f ? kDisplayFace : px >= 13.0f ? kTextFace : kSmallFace;
}
inline Microsoft::WRL::ComPtr<IDWriteTextFormat> MakeFormat(IDWriteFactory* dw, const wchar_t* face, float sizePx,
                                                            DWRITE_FONT_WEIGHT weight) {
    Microsoft::WRL::ComPtr<IDWriteTextFormat> f;
    if (!dw) return f;
    if (FAILED(dw->CreateTextFormat(face, nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, sizePx,
                                    L"", &f)) || !f) {
        f.Reset();
        dw->CreateTextFormat(L"Segoe UI", nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, sizePx, L"", &f);
    }
    if (f) f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    return f;
}

struct Ui {
    ID2D1RenderTarget* rt = nullptr;
    ID2D1Factory* factory = nullptr;
    IDWriteFactory* dw = nullptr;
    std::wstring family;   // empty = Segoe UI Variable by size
    float size = 1.0f;     // the Size setting, for the cut only
    float scale = 1.0f;
    float opacity = 1.0f;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;   // one brush, recolored per draw
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle> round;
    ID2D1RenderTarget* brushTarget = nullptr;
    struct Ramp { uint32_t rgb = 0; Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> brush; };
    std::vector<Ramp> fades;   // a color to clear, for text that is too long
    ID2D1RenderTarget* fadeTarget = nullptr;
    struct Format { std::array<int, 3> key{}; Microsoft::WRL::ComPtr<IDWriteTextFormat> f; std::optional<float> capHeight; };
    std::vector<Format> formats;   // by size, the size its cut is for, and weight
    std::wstring builtFamily;
    float builtSize = 0.0f;

    IDWriteTextFormat* Font(float px, DWRITE_FONT_WEIGHT weight) {
        if (!dw) return nullptr;
        if (builtFamily != family || builtSize != size) {
            formats.clear();
            builtFamily = family;
            builtSize = size;
        }
        const std::array key{int(px * scale * 10.0f), int(px * size * 10.0f), int(weight)};
        for (const Format& f : formats) {
            if (f.key == key) return f.f.Get();
        }
        Format f;
        f.key = key;
        f.f = MakeFormat(dw, FaceFor(px * size, family), px * scale, weight);
        if (!f.f) return nullptr;
        formats.push_back(f);
        return formats.back().f.Get();
    }

    ID2D1SolidColorBrush* Color(D2D1_COLOR_F c) {
        c.a *= opacity;
        if (!rt) return nullptr;
        if (brushTarget != rt) { brush.Reset(); brushTarget = rt; }
        c.a = c.a < 0 ? 0 : c.a > 1 ? 1 : c.a;
        if (!brush) rt->CreateSolidColorBrush(c, &brush);
        else brush->SetColor(c);
        return brush.Get();
    }
    ID2D1LinearGradientBrush* Fade(D2D1_COLOR_F c) {
        if (fadeTarget != rt || fades.size() > 16) { fades.clear(); fadeTarget = rt; }
        const auto byte = [](float v) { return static_cast<uint32_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
        const uint32_t rgb = byte(c.r) << 16 | byte(c.g) << 8 | byte(c.b);
        auto it = std::ranges::find(fades, rgb, &Ramp::rgb);
        if (it == fades.end()) {
            const D2D1_GRADIENT_STOP stops[2] = {{0.0f, {c.r, c.g, c.b, 1.0f}}, {1.0f, {c.r, c.g, c.b, 0.0f}}};
            Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> ramp;
            Ramp made{rgb, nullptr};
            if (!rt || FAILED(rt->CreateGradientStopCollection(stops, 2, &ramp)) ||
                FAILED(rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({}, {}), ramp.Get(), &made.brush))) {
                return nullptr;
            }
            it = fades.insert(fades.end(), std::move(made));
        }
        it->brush->SetOpacity(std::clamp(c.a * opacity, 0.0f, 1.0f));
        return it->brush.Get();
    }
    ID2D1StrokeStyle* Round() {
        if (!round && factory) {
            factory->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                                   D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND),
                                       nullptr, 0, &round);
        }
        return round.Get();
    }

    float S(float v) const { return v * scale; }
};

inline D2D1_COLOR_F Rgb(uint32_t rgb, float a = 1.0f) {
    return D2D1::ColorF(float((rgb >> 16) & 0xFF) / 255.0f, float((rgb >> 8) & 0xFF) / 255.0f, float(rgb & 0xFF) / 255.0f, a);
}
inline D2D1_COLOR_F White(float a) { return D2D1::ColorF(1, 1, 1, a); }
inline D2D1_COLOR_F Black(float a) { return D2D1::ColorF(0, 0, 0, a); }
inline D2D1_COLOR_F Mix(D2D1_COLOR_F a, D2D1_COLOR_F b, float t) {
    return D2D1::ColorF(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
}
// Of the weather glyphs.
const D2D1_COLOR_F kRainBlue = SystemColor::kCyan;
const D2D1_COLOR_F kSunYellow = SystemColor::kYellow;

inline float LineWidth(IDWriteTextLayout* layout) {
    DWRITE_TEXT_METRICS m{};
    if (layout) layout->GetMetrics(&m);
    return m.widthIncludingTrailingWhitespace;
}

inline void Text(Ui& ui, const std::wstring& s, float px, DWRITE_FONT_WEIGHT weight, D2D1_RECT_F r, D2D1_COLOR_F color,
                 DWRITE_TEXT_ALIGNMENT a = DWRITE_TEXT_ALIGNMENT_LEADING,
                 DWRITE_PARAGRAPH_ALIGNMENT pa = DWRITE_PARAGRAPH_ALIGNMENT_CENTER, bool wrap = false,
                 bool tabular = false, TextCache::LineId line = std::source_location::current()) {
    if (s.empty() || r.right <= r.left || r.bottom <= r.top) return;
    IDWriteTextFormat* f = ui.Font(px, weight);
    ID2D1SolidColorBrush* b = ui.Color(color);
    if (!f || !b) return;
    f->SetTextAlignment(a);
    f->SetParagraphAlignment(pa);
    f->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    const auto lookUp = [&] { return TextCache::Get(ui.dw, s, f, r.right - r.left, r.bottom - r.top, tabular); };
    IDWriteTextLayout* layout = lookUp();
    const float over = wrap ? 0.0f : LineWidth(layout) - (r.right - r.left);
    if (over <= 0.5f) {
        TextCache::Draw(ui.rt, layout, s, f, r, b, D2D1_DRAW_TEXT_OPTIONS_CLIP, line);
        return;
    }
    // Too long: it starts at the left, whatever its place, and fades out at the right edge. The fade grows with what is
    // cut off, so it never pops in.
    ID2D1LinearGradientBrush* fade = ui.Fade(color);
    if (!fade) return;
    fade->SetStartPoint({r.right - std::min(26.0f, 2.0f * over), 0.0f});
    fade->SetEndPoint({r.right, 0.0f});
    if (a != DWRITE_TEXT_ALIGNMENT_LEADING) {
        f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        layout = lookUp();
    }
    TextCache::Draw(ui.rt, layout, s, f, r, fade, D2D1_DRAW_TEXT_OPTIONS_CLIP, line);
}

// For measuring one line, from its top left.
inline IDWriteTextFormat* LineFont(Ui& ui, float px, DWRITE_FONT_WEIGHT weight) {
    IDWriteTextFormat* f = ui.Font(px, weight);
    if (!f) return nullptr;
    f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    return f;
}

inline float WidthOf(Ui& ui, const std::wstring& s, float px, DWRITE_FONT_WEIGHT weight, bool tabular = false) {
    IDWriteTextFormat* f = LineFont(ui, px, weight);
    if (!f) return 0.0f;
    return LineWidth(TextCache::Get(ui.dw, s, f, TextCache::kNoEnd, 40.0f, tabular));
}

// To put two sizes of text on one baseline.
inline float BaselineFromMiddle(Ui& ui, float px, DWRITE_FONT_WEIGHT weight) {
    IDWriteTextFormat* f = LineFont(ui, px, weight);
    if (!f) return 0.0f;
    IDWriteTextLayout* layout = TextCache::Get(ui.dw, L"0", f, TextCache::kNoEnd, 40.0f);
    DWRITE_LINE_METRICS m{};
    UINT32 lines = 0;
    return layout && SUCCEEDED(layout->GetLineMetrics(&m, 1, &lines)) ? m.baseline - m.height * 0.5f : 0.0f;
}

// Of its figures and capitals.
inline float CapHeight(Ui& ui, float px, DWRITE_FONT_WEIGHT weight) {
    IDWriteTextFormat* f = ui.Font(px, weight);
    const auto known = std::ranges::find_if(ui.formats, [&](const Ui::Format& format) { return format.f.Get() == f; });
    if (!f || known == ui.formats.end()) return 0.0f;
    if (known->capHeight) return *known->capHeight;
    known->capHeight = 0.7f * f->GetFontSize();   // about what most fonts have
    Microsoft::WRL::ComPtr<IDWriteFontCollection> fonts;
    Microsoft::WRL::ComPtr<IDWriteFontFamily> family;
    Microsoft::WRL::ComPtr<IDWriteFont> font;
    std::wstring name(f->GetFontFamilyNameLength() + 1, L'\0');
    UINT32 index = 0;
    BOOL exists = FALSE;
    if (SUCCEEDED(f->GetFontFamilyName(name.data(), static_cast<UINT32>(name.size()))) && SUCCEEDED(f->GetFontCollection(&fonts)) && fonts &&
        SUCCEEDED(fonts->FindFamilyName(name.c_str(), &index, &exists)) && exists && SUCCEEDED(fonts->GetFontFamily(index, &family)) &&
        SUCCEEDED(family->GetFirstMatchingFont(weight, DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &font))) {
        DWRITE_FONT_METRICS m{};
        font->GetMetrics(&m);
        if (m.designUnitsPerEm && m.capHeight) known->capHeight = f->GetFontSize() * m.capHeight / m.designUnitsPerEm;
    }
    return *known->capHeight;
}
// How far below the middle of a line its figures sit: the line leaves more room above them than below.
inline float FiguresBelowMiddle(Ui& ui, float px, DWRITE_FONT_WEIGHT weight) {
    return BaselineFromMiddle(ui, px, weight) - CapHeight(ui, px, weight) * 0.5f;
}
// With its figures in the middle of the closed island. `ticks`: it changes every second, and its digits are all as
// wide, so that it stays in place.
inline void PillText(Ui& ui, const std::wstring& s, D2D1_RECT_F box, D2D1_COLOR_F color, bool ticks = false) {
    const float low = FiguresBelowMiddle(ui, kPillTextPx, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    box.top -= low, box.bottom -= low;
    Text(ui, s, kPillTextPx, DWRITE_FONT_WEIGHT_SEMI_BOLD, box, color, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, ticks);
}

// The name of a device in a pill with an icon at its left. The pill is as wide as the name needs, within reason.
constexpr float kPillNameLeft = 46.0f, kPillNameRight = 20.0f, kPillNameSize = 14.0f;
inline void NameInPill(Ui& ui, const std::wstring& name, D2D1_RECT_F pill, float down, float alpha) {
    const float cy = (pill.top + pill.bottom) * 0.5f + down;
    Text(ui, name, kPillNameSize, DWRITE_FONT_WEIGHT_SEMI_BOLD,
         D2D1::RectF(pill.left + kPillNameLeft, cy - 10.0f, pill.right - kPillNameRight, cy + 10.0f), White(alpha), DWRITE_TEXT_ALIGNMENT_CENTER);
}
inline float PillWidthFor(Ui& ui, const std::wstring& name) {
    return std::clamp(std::ceil(WidthOf(ui, name, kPillNameSize, DWRITE_FONT_WEIGHT_SEMI_BOLD)) + 1.0f + kPillNameLeft + kPillNameRight,
                      150.0f, 330.0f);
}

// -1: no symbol fits.
inline int SymbolFor(const IslandWeather::Look& in) {
    using IslandWeather::Scene;
    using Id = WeatherSymbols::Id;
    const IslandWeather::Condition& cond = in.condition;
    const bool night = IslandWeather::IsDark(in.phase);
    const bool freezing = cond.Has(IslandWeather::kFreezing);
    auto id = [](Id v) { return static_cast<int>(v); };
    switch (cond.scene) {
        case Scene::Clear:
            return id(night ? Id::Moon : Id::SunMax);
        case Scene::Haze:
            return id(night ? Id::MoonHaze : Id::SunHaze);
        case Scene::PartlyCloudy:
            return id(night ? Id::CloudMoon : Id::CloudSun);
        case Scene::Cloudy:
        case Scene::Overcast:
            switch (cond.nearby) {
                case Scene::Rain:
                case Scene::Drizzle:
                case Scene::Showers:
                    return id(night ? Id::CloudMoonRain : Id::CloudSunRain);
                case Scene::Snow:
                    return id(night ? Id::CloudSnow : Id::SunSnow);
                case Scene::Sleet:
                    return id(Id::CloudSleet);
                default:
                    return id(Id::Cloud);
            }
        case Scene::Fog:
        case Scene::Mist:
            return id(Id::CloudFog);
        case Scene::Drizzle:
            return id(freezing ? Id::CloudSleet : Id::CloudDrizzle);
        case Scene::Rain:
            if (freezing) return id(Id::CloudSleet);
            return id(cond.intensity >= 3 ? Id::CloudHeavyrain : Id::CloudRain);
        case Scene::Showers:
            if (cond.intensity >= 3) return id(Id::CloudHeavyrain);
            return id(night ? Id::CloudMoonRain : Id::CloudSunRain);
        case Scene::Thunderstorm:
            return id(Id::CloudBoltRain);
        case Scene::ThunderNearby:
            return id(night ? Id::CloudMoonBolt : Id::CloudSunBolt);
        case Scene::Snow:
            return id(night ? Id::CloudSnow : Id::Snowflake);   // the bare snowflake by day
        case Scene::Sleet:
            return id(Id::CloudSleet);
    }
    return id(Id::Cloud);
}

// One layer. One with a band of y (lo, hi in the data's units, up) keeps only that part of it.
inline Microsoft::WRL::ComPtr<ID2D1PathGeometry> BuildSymbolPath(ID2D1Factory* factory, const WeatherSymbols::Layer& layer) {
    const Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo = BuildSvg(factory, ParseSvgPath(layer.d).cmds, 0.0f, 0.0f, 1.0f, 0.0f);
    if (!geo) return nullptr;
    if (layer.lo > -1e8f || layer.hi < 1e8f) {
        Microsoft::WRL::ComPtr<ID2D1RectangleGeometry> band;
        Microsoft::WRL::ComPtr<ID2D1PathGeometry> cut;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> cutSink;
        const float top = layer.hi < 1e8f ? -layer.hi : -1e5f, bottom = layer.lo > -1e8f ? -layer.lo : 1e5f;
        if (FAILED(factory->CreateRectangleGeometry(D2D1::RectF(-1e5f, top, 1e5f, bottom), &band)) ||
            FAILED(factory->CreatePathGeometry(&cut)) || FAILED(cut->Open(&cutSink)) ||
            FAILED(geo->CombineWithGeometry(band.Get(), D2D1_COMBINE_MODE_INTERSECT, nullptr, 0.1f, cutSink.Get())) ||
            FAILED(cutSink->Close())) {
            return geo;
        }
        return cut;
    }
    return geo;
}

// How large a condition symbol is in a square box: they all share one scale, as the letters of a font do.
inline D2D1_SIZE_F SymbolSize(int which, float box) {
    if (which < 0) return D2D1::SizeF(box * 0.8f, box * 0.6f);
    const WeatherSymbols::Symbol& sym = WeatherSymbols::kSymbols[which];
    const float k = box / 80.0f;
    return D2D1::SizeF((sym.x1 - sym.x0) * k, (sym.y1 - sym.y0) * k);
}
// `tint`, if given, paints every layer that color. False when there is no such symbol.
inline bool SymbolById(Ui& ui, D2D1_RECT_F box, int which, float alpha = 1.0f, const D2D1_COLOR_F* tint = nullptr) {
    if (which < 0 || !ui.rt || !ui.factory) return false;
    constexpr int kCount = static_cast<int>(WeatherSymbols::Id::Count);
    struct Cache {
        ID2D1Factory* factory = nullptr;
        Microsoft::WRL::ComPtr<ID2D1PathGeometry> layers[kCount][3];
    };
    static Cache cache;
    if (cache.factory != ui.factory) {
        cache = Cache{};
        cache.factory = ui.factory;
    }
    const WeatherSymbols::Symbol& sym = WeatherSymbols::kSymbols[which];
    const float size = std::min(box.right - box.left, box.bottom - box.top);
    const float k = size / 80.0f;   // 80 symbol units across the box
    const float cx = (sym.x0 + sym.x1) * 0.5f, cy = -(sym.y0 + sym.y1) * 0.5f;
    D2D1_MATRIX_3X2_F saved;
    ui.rt->GetTransform(&saved);
    ui.rt->SetTransform(D2D1::Matrix3x2F::Translation(-cx, -cy) * D2D1::Matrix3x2F::Scale(k, k) *
                        D2D1::Matrix3x2F::Translation((box.left + box.right) * 0.5f, (box.top + box.bottom) * 0.5f) *
                        saved);
    for (int i = 0; i < sym.count && i < 3; ++i) {
        auto& geo = cache.layers[which][i];
        if (!geo) geo = BuildSymbolPath(ui.factory, sym.layers[i]);
        D2D1_COLOR_F color = tint ? *tint
                           : sym.layers[i].role == WeatherSymbols::kYellow ? kSunYellow
                           : sym.layers[i].role == WeatherSymbols::kBlue   ? kRainBlue
                                                                           : White(1);
        color.a *= alpha;
        if (geo) {
            if (ID2D1SolidColorBrush* b = ui.Color(color)) ui.rt->FillGeometry(geo.Get(), b);
        }
    }
    ui.rt->SetTransform(saved);
    return true;
}
inline bool Symbol(Ui& ui, D2D1_RECT_F box, const IslandWeather::Look& in) { return SymbolById(ui, box, SymbolFor(in)); }

// While one of these is alive, what is drawn goes through `matrix` first.
class Transformed {
   public:
    Transformed(ID2D1RenderTarget* target, const D2D1_MATRIX_3X2_F& matrix) : target_(target) {
        target_->GetTransform(&before_);
        target_->SetTransform(matrix * before_);
    }
    ~Transformed() { target_->SetTransform(before_); }
    Transformed(const Transformed&) = delete;
    Transformed& operator=(const Transformed&) = delete;

   private:
    ID2D1RenderTarget* target_;
    D2D1_MATRIX_3X2_F before_;
};

}
using IslandUI::Transformed;
