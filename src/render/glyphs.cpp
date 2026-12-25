// Icons, built from their outlines.
class Glyphs {
   public:
    explicit Glyphs(Canvas& canvas) : canvas_(canvas) {}

    // A glyph from a Fluent icon in its 24-unit grid (y up, as svg2glyph writes it), centered on the grid's center
    // rather than its own bounds, so pieces of one icon (a speaker's body and its waves) line up when drawn apart.
    ComPtr<ID2D1PathGeometry> BuildGridGlyph(const char* d, float pxPerUnit) {
        const SvgPath path = ParseSvgPath(d);
        return EmitSvgGlyph(path.cmds.data(), path.cmds.size(), 12.0f, -12.0f, pxPerUnit, 0.0f);
    }
    // One of FluentGlyphs' 24-unit icons, `size` px across its grid, with what the eye takes for its middle on `c`.
    // Built on first use and kept.
    // `rim`: the width of a black line around it, in grid units, to keep it clear of what is behind.
    void DrawIcon(const char* glyph, D2D1_POINT_2F c, float size, D2D1_COLOR_F color, float rim = 0.0f) {
        ComPtr<ID2D1PathGeometry>& shape = icons_[glyph];
        if (!shape) shape = BuildGridGlyph(glyph, 1.0f);
        ID2D1SolidColorBrush* b = canvas_.AcquireBrush(color);
        if (!shape || !b) return;
        const FluentGlyphs::Fit fit = FluentGlyphs::FitOf(glyph);
        const float scale = size / 24.0f * fit.scale;
        const Transformed placed(canvas_.target_.Get(), D2D1::Matrix3x2F::Translation(12.0f - fit.x, 12.0f - fit.y) * D2D1::Matrix3x2F::Scale(scale, scale) *
                                    D2D1::Matrix3x2F::Translation(c.x, c.y));
        if (rim > 0.0f) {
            b->SetColor(IslandUI::Black(1.0f));
            canvas_.target_->DrawGeometry(shape.Get(), b, rim);
            b->SetColor(color);
        }
        canvas_.target_->FillGeometry(shape.Get(), b);
    }
    // Green while plugged in, yellow in low power mode and red when it is low.
    static D2D1_COLOR_F BatteryColor(int percent, bool plugged, bool saver, const D2D1_COLOR_F& otherwise) {
        return plugged ? SystemColor::kGreen : saver ? SystemColor::kYellow : percent <= 20 ? SystemColor::kRed : otherwise;
    }
    // A battery filled in to its charge, 0..1. The bolt has a black rim, which keeps it clear of the fill.
    void DrawBattery(D2D1_POINT_2F c, float size, float level, bool plugged, D2D1_COLOR_F color) {
        const float unit = size / 24.0f;
        const float w = std::max(12.0f * level, 1.6f) * unit, r = std::min(unit, w * 0.5f);
        const float left = c.x - 7.0f * unit;
        if (ID2D1SolidColorBrush* b = canvas_.AcquireBrush(color); b && level > 0.0f) {
            canvas_.target_->FillRoundedRectangle(D2D1::RoundedRect({left, c.y - 3.0f * unit, left + w, c.y + 3.0f * unit}, r, r), b);
        }
        DrawIcon(plugged ? FluentGlyphs::kBatteryPlugged : FluentGlyphs::kBattery, c, size, color);
        if (plugged) DrawIcon(FluentGlyphs::kBatteryBolt, c, size, color, 2.4f);
    }
    std::unordered_map<const char*, ComPtr<ID2D1PathGeometry>> icons_;

    // Centered on its bounds and scaled, then nudged right by dx: a triangle's mass sits left of its middle.
    ComPtr<ID2D1PathGeometry> BuildSvgGlyph(const char* d, float scale, float dx) {
        const SvgPath path = ParseSvgPath(d);
        return EmitSvgGlyph(path.cmds.data(), path.cmds.size(), path.cx, path.cy, scale, dx);
    }
    ComPtr<ID2D1PathGeometry> EmitSvgGlyph(const SvgCmd* cmds, size_t count, float cx, float cy, float scale, float dx) {
        return BuildSvg(canvas_.d2dFactory_.Get(), std::span(cmds, count), cx, cy, scale, dx);
    }

    // Fills a transport glyph centered on `center`, shrunk by `sf`.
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
