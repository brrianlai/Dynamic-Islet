class Glyphs {
   public:
    explicit Glyphs(Canvas& canvas) : canvas_(canvas) {}

    // From a Fluent icon in its 24-unit grid (y up, as svg2glyph writes it), centered on the grid's center rather than
    // its own bounds, so pieces of one icon line up when drawn apart.
    ComPtr<ID2D1PathGeometry> BuildGridGlyph(const char* d, float pxPerUnit) {
        const SvgPath path = ParseSvgPath(d);
        return EmitSvgGlyph(path.cmds.data(), path.cmds.size(), 12.0f, -12.0f, pxPerUnit, 0.0f);
    }
    // One of FluentGlyphs' icons, `size` px across its grid, with its visual middle on `c`.
    void DrawIcon(const char* glyph, D2D1_POINT_2F c, float size, D2D1_COLOR_F color) {
        ComPtr<ID2D1PathGeometry>& shape = icons_[glyph];
        if (!shape) shape = BuildGridGlyph(glyph, 1.0f);
        ID2D1SolidColorBrush* b = canvas_.AcquireBrush(color);
        if (!shape || !b) return;
        const Transformed placed(canvas_.target_.Get(), OnGrid(glyph, c, size));
        canvas_.target_->FillGeometry(shape.Get(), b);
    }
    // From the icon's grid to where it goes.
    static D2D1::Matrix3x2F OnGrid(const char* glyph, D2D1_POINT_2F c, float size) {
        const FluentGlyphs::Fit fit = FluentGlyphs::FitOf(glyph);
        const float scale = size / 24.0f * fit.scale;
        return D2D1::Matrix3x2F::Translation(12.0f - fit.x, 12.0f - fit.y) * D2D1::Matrix3x2F::Scale(scale, scale) * D2D1::Matrix3x2F::Translation(c.x, c.y);
    }
    static D2D1_COLOR_F BatteryColor(int percent, bool plugged, bool saver, const D2D1_COLOR_F& otherwise) {
        return plugged ? SystemColor::kGreen : saver ? SystemColor::kYellow : percent <= 20 ? SystemColor::kRed : otherwise;
    }
    // Filled in to its charge, 0..1. A gap keeps it clear of the bolt. That is cut out and not painted over, as there may
    // be something behind it, and it may be fading.
    void DrawBattery(D2D1_POINT_2F c, float size, float level, bool plugged, D2D1_COLOR_F color) {
        if (!plugged) return DrawBatteryBody(FluentGlyphs::kBattery, c, size, level, color);
        ID2D1Layer* layer = canvas_.AcquireLayer();
        if (!aroundBolt_) aroundBolt_ = BuildAroundBolt();
        if (layer && aroundBolt_) {
            canvas_.target_->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), aroundBolt_.Get(), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                                             OnGrid(FluentGlyphs::kBatteryBolt, c, size)), layer);
        }
        DrawBatteryBody(FluentGlyphs::kBatteryPlugged, c, size, level, color);
        if (layer && aroundBolt_) canvas_.target_->PopLayer();
        DrawIcon(FluentGlyphs::kBatteryBolt, c, size, color);
    }
    void DrawBatteryBody(const char* outline, D2D1_POINT_2F c, float size, float level, D2D1_COLOR_F color) {
        const float unit = size / 24.0f;
        const float w = std::max(12.0f * level, 1.6f) * unit, r = std::min(unit, w * 0.5f);
        const float left = c.x - 7.0f * unit;
        if (ID2D1SolidColorBrush* b = canvas_.AcquireBrush(color); b && level > 0.0f) {
            canvas_.target_->FillRoundedRectangle(D2D1::RoundedRect({left, c.y - 3.0f * unit, left + w, c.y + 3.0f * unit}, r, r), b);
        }
        DrawIcon(outline, c, size, color);
    }
    // All of the icon's grid but the bolt and the gap around it.
    ComPtr<ID2D1Geometry> BuildAroundBolt() {
        constexpr float kGap = 1.2f;   // grid units
        const ComPtr<ID2D1PathGeometry> bolt = BuildGridGlyph(FluentGlyphs::kBatteryBolt, 1.0f);
        ComPtr<ID2D1RectangleGeometry> grid;
        ComPtr<ID2D1PathGeometry> rim, clear, around;
        ComPtr<ID2D1GeometrySink> sink;
        ID2D1Factory* factory = canvas_.d2dFactory_.Get();
        if (!bolt || !factory || FAILED(factory->CreateRectangleGeometry(D2D1::RectF(-24.0f, -24.0f, 24.0f, 24.0f), &grid))) return nullptr;
        const auto build = [&](ComPtr<ID2D1PathGeometry>& out, const auto& write) {
            return SUCCEEDED(factory->CreatePathGeometry(&out)) && SUCCEEDED(out->Open(&sink)) && SUCCEEDED(write(sink.Get())) && SUCCEEDED(sink->Close());
        };
        const bool built = build(rim, [&](ID2D1GeometrySink* to) { return bolt->Widen(2.0f * kGap, nullptr, nullptr, to); }) &&
                           build(clear, [&](ID2D1GeometrySink* to) { return bolt->CombineWithGeometry(rim.Get(), D2D1_COMBINE_MODE_UNION, nullptr, to); }) &&
                           build(around, [&](ID2D1GeometrySink* to) { return grid->CombineWithGeometry(clear.Get(), D2D1_COMBINE_MODE_EXCLUDE, nullptr, to); });
        return built ? around : nullptr;
    }
    ComPtr<ID2D1Geometry> aroundBolt_;
    std::unordered_map<const char*, ComPtr<ID2D1PathGeometry>> icons_;

    // Centered on its bounds and scaled, then nudged right by dx: a triangle's mass sits left of its middle.
    ComPtr<ID2D1PathGeometry> BuildSvgGlyph(const char* d, float scale, float dx) {
        const SvgPath path = ParseSvgPath(d);
        return EmitSvgGlyph(path.cmds.data(), path.cmds.size(), path.cx, path.cy, scale, dx);
    }
    ComPtr<ID2D1PathGeometry> EmitSvgGlyph(const SvgCmd* cmds, size_t count, float cx, float cy, float scale, float dx) {
        return BuildSvg(canvas_.d2dFactory_.Get(), std::span(cmds, count), cx, cy, scale, dx);
    }

    // Centered on `center`, shrunk by `sf`.
    void FillTransportGlyph(ID2D1Geometry* glyph, D2D1_POINT_2F center, float sf, float opacity, const D2D1_COLOR_F& color = IslandUI::White(1.0f)) {
        if (!glyph || opacity <= 0.0f) return;
        ID2D1SolidColorBrush* ink = canvas_.AcquireBrush(SystemColor::A(color, std::clamp(opacity, 0.0f, 1.0f)));
        if (!ink) return;
        const Transformed placed(canvas_.target_.Get(), D2D1::Matrix3x2F::Scale(sf, sf) *
                              D2D1::Matrix3x2F::Translation(center.x, center.y));
        canvas_.target_->FillGeometry(glyph, ink);
    }
    Canvas& canvas_;
};
