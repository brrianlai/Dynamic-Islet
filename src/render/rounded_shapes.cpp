// The island's continuous corners and the cache of rounded shapes.
class RoundedShapes {
   public:
    // Cached by rect + radius. Ref-counted, so a caller holding it is safe even if the entry is evicted meanwhile.
    ComPtr<ID2D1Geometry> Get(ID2D1Factory* factory, D2D1_RECT_F rect, float radius) {
        const ShapeKey key{rect.left, rect.top, rect.right, rect.bottom, radius};
        const auto found = std::ranges::find_if(entries_, [&](const ShapeEntry& entry) { return entry.geom && entry.key == key; });
        if (found != entries_.end()) {
            found->lastUsed = ++clock_;
            return found->geom;
        }

        ComPtr<ID2D1Geometry> geom;
        if (ComPtr<ID2D1PathGeometry> path = CreateContinuousShape(factory, rect, radius)) path.As(&geom);
        if (!geom) {  // path creation failed: plain rounded rect
            ComPtr<ID2D1RoundedRectangleGeometry> rr;
            if (SUCCEEDED(factory->CreateRoundedRectangleGeometry(
                    D2D1::RoundedRect(rect, radius, radius), &rr)) && rr) {
                rr.As(&geom);
            }
        }
        if (!geom) return nullptr;

        // Empty entries have lastUsed == 0, so they go first.
        auto victim = std::ranges::min_element(entries_, {}, &ShapeEntry::lastUsed);
        *victim = {key, geom, ++clock_};
        return geom;
    }

   private:
    struct ShapeKey {
        float l = 0, t = 0, r = 0, b = 0, radius = 0;
        bool operator==(const ShapeKey&) const = default;
    };
    struct ShapeEntry {
        ShapeKey key;
        ComPtr<ID2D1Geometry> geom;
        uint64_t lastUsed = 0;
    };
    static constexpr size_t kShapeCacheSize = 32;

    // `smooth`: from a circular corner (0) to a continuous one (1), which a capsule has no room for.
    static void AddContinuousCorner(ID2D1GeometrySink* sink, D2D1_POINT_2F c, D2D1_POINT_2F u,
                                    D2D1_POINT_2F v, float r, float smooth) {
        static constexpr std::array<D2D1_POINT_2F, 10> kCont{{
            {1.52866483f, 0.0f}, {1.08849323f, 0.0f}, {0.86840689f, 0.0f}, {0.66993427f, 0.06549600f},
            {0.37282150f, 0.15470054f}, {0.15470054f, 0.37282150f}, {0.06549600f, 0.66993427f},
            {0.0f, 0.86840689f}, {0.0f, 1.08849323f}, {0.0f, 1.52866483f}}};
        static constexpr std::array<D2D1_POINT_2F, 10> kCirc{{
            {1.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 0.0f},
            {0.44771525f, 0.0f}, {0.0f, 0.44771525f}, {0.0f, 1.0f},
            {0.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 1.0f}}};
        std::array<D2D1_POINT_2F, kCont.size()> p;
        for (size_t i = 0; i < p.size(); ++i) {
            const float a = kCirc[i].x + (kCont[i].x - kCirc[i].x) * smooth;
            const float b = kCirc[i].y + (kCont[i].y - kCirc[i].y) * smooth;
            p[i] = D2D1::Point2F(c.x + (u.x * a + v.x * b) * r, c.y + (u.y * a + v.y * b) * r);
        }
        sink->AddLine(p[0]);
        sink->AddBezier(D2D1::BezierSegment(p[1], p[2], p[3]));
        sink->AddBezier(D2D1::BezierSegment(p[4], p[5], p[6]));
        sink->AddBezier(D2D1::BezierSegment(p[7], p[8], p[9]));
    }

    static ComPtr<ID2D1PathGeometry> CreateContinuousShape(ID2D1Factory* factory, D2D1_RECT_F rect, float radius) {
        ComPtr<ID2D1PathGeometry> geom;
        if (!factory || FAILED(factory->CreatePathGeometry(&geom))) return nullptr;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(geom->Open(&sink))) return nullptr;
        const float w = rect.right - rect.left;
        const float h = rect.bottom - rect.top;
        const float limit = std::max(0.0f, std::min(w * 0.5f, h * 0.5f));
        const float r = std::clamp(radius, 0.0f, limit);
        const float smooth = r > 0.01f ? std::clamp((limit / r - 1.0f) / 0.52866483f, 0.0f, 1.0f) : 0.0f;
        sink->BeginFigure(D2D1::Point2F(rect.left + r * (1.0f + 0.52866483f * smooth), rect.top),
                          D2D1_FIGURE_BEGIN_FILLED);
        AddContinuousCorner(sink.Get(), D2D1::Point2F(rect.right, rect.top), D2D1::Point2F(-1, 0), D2D1::Point2F(0, 1), r, smooth);
        AddContinuousCorner(sink.Get(), D2D1::Point2F(rect.right, rect.bottom), D2D1::Point2F(0, -1), D2D1::Point2F(-1, 0), r, smooth);
        AddContinuousCorner(sink.Get(), D2D1::Point2F(rect.left, rect.bottom), D2D1::Point2F(1, 0), D2D1::Point2F(0, -1), r, smooth);
        AddContinuousCorner(sink.Get(), D2D1::Point2F(rect.left, rect.top), D2D1::Point2F(0, 1), D2D1::Point2F(1, 0), r, smooth);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        if (FAILED(sink->Close())) return nullptr;
        return geom;
    }

    std::array<ShapeEntry, kShapeCacheSize> entries_{};
    uint64_t clock_ = 0;
};
