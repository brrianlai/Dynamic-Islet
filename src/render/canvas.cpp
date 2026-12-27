// The light over the button that the keys are on. Not orange: that already means that something is picked.
namespace KeyLight { constexpr float kReach = 4.0f, kStrength = 0.26f; }

// What everything on the island is drawn with: brushes, layers, and shapes that are kept between frames, the island's
// own surface, and the click areas.
class Canvas : public GpuSurface, public Fonts {
   public:
    // The tabs are laid out on a card of 380 by 184. While one of these is alive, that card fills `rect`.
    struct CardSpace : Transformed {
        CardSpace(ID2D1RenderTarget* target, const D2D1_RECT_F& rect)
            : Transformed(target, D2D1::Matrix3x2F::Scale((rect.right - rect.left) / kIslandWidth, (rect.bottom - rect.top) / kIslandHeight) *
                                      D2D1::Matrix3x2F::Translation(rect.left, rect.top)) {}
    };
    // While one of these is alive, what is drawn is that much see-through, as a whole.
    class Fade {
       public:
        Fade(Canvas& canvas, float alpha) : target_(canvas.target_.Get()), layer_(alpha < 0.999f ? canvas.AcquireLayer() : nullptr) {
            if (!layer_) return;
            target_->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(),
                                                     std::clamp(alpha, 0.0f, 1.0f), nullptr, D2D1_LAYER_OPTIONS_NONE), layer_);
        }
        ~Fade() {
            if (layer_) target_->PopLayer();
        }
        Fade(const Fade&) = delete;
        Fade& operator=(const Fade&) = delete;

       private:
        ID2D1RenderTarget* target_;
        ID2D1Layer* layer_;
    };

    // The same for what takes over from something that fades out as much at the same time: the two add up, so what both of
    // them show stays as it is.
    class FadeOver {
       public:
        FadeOver(Canvas& canvas, float alpha) : target_(canvas.target_.Get()) {
            target_->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_ADD);   // for the layer as a whole
            fade_.emplace(canvas, alpha);
            target_->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
        }
        ~FadeOver() {
            target_->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_ADD);
            fade_.reset();
            target_->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
        }
        FadeOver(const FadeOver&) = delete;
        FadeOver& operator=(const FadeOver&) = delete;

       private:
        ID2D1DeviceContext* target_;
        std::optional<Fade> fade_;
    };

    static D2D1_COLOR_F WithAlpha(D2D1_COLOR_F c, float alpha) {
        c.a = std::clamp(alpha, 0.0f, 1.0f);
        return c;
    }

    // Cached Direct2D resources
    //
    // Nothing below is created per frame once it has warmed up. Window thread only.
    struct LinearGradientSlot { ComPtr<ID2D1LinearGradientBrush> brush; uint64_t key = 0; };
    struct ShapeKey {
        float l = 0, t = 0, r = 0, b = 0, radius = 0;
        bool operator==(const ShapeKey& o) const {
            return l == o.l && t == o.t && r == o.r && b == o.b &&
                   radius == o.radius;
        }
    };
    struct ShapeEntry {
        ShapeKey key;
        ComPtr<ID2D1Geometry> geom;
        uint64_t lastUsed = 0;
    };
    static constexpr size_t kShapeCacheSize = 32;
    static uint32_t PackColor8(const D2D1_COLOR_F& c) {
        auto q = [](float v) { return static_cast<uint32_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
        return (q(c.a) << 24) | (q(c.r) << 16) | (q(c.g) << 8) | q(c.b);
    }

    static uint64_t HashStops(const D2D1_GRADIENT_STOP* s, UINT32 n) {
        uint64_t h = 14695981039346656037ull;
        for (UINT32 i = 0; i < n; ++i) {
            h = (h ^ PackColor8(s[i].color)) * 1099511628211ull;
            h = (h ^ static_cast<uint64_t>(s[i].position * 1000.0f + 0.5f)) * 1099511628211ull;
        }
        return h;
    }

    // Once per frame, right after BeginDraw().
    void BeginFrameResources() {
        brushPoolUsed_ = 0;
        layerPoolUsed_ = 0;
    }

    // A brush that is unique for the rest of this frame. Color and opacity are reset, so a previous SetOpacity() can't
    // leak.
    ID2D1SolidColorBrush* AcquireBrush(const D2D1_COLOR_F& color) {
        if (brushPoolUsed_ >= brushPool_.size()) {
            ComPtr<ID2D1SolidColorBrush> b;
            if (FAILED(target_->CreateSolidColorBrush(color, &b)) || !b) {
                return nullptr;
            }
            brushPool_.push_back(std::move(b));
        }
        ID2D1SolidColorBrush* brush = brushPool_[brushPoolUsed_++].Get();
        brush->SetColor(color);
        brush->SetOpacity(1.0f);
        return brush;
    }

    // The same for layers. Each Acquire is distinct within a frame, so nested PushLayer calls are safe.
    ID2D1Layer* AcquireLayer() {
        if (layerPoolUsed_ >= layerPool_.size()) {
            ComPtr<ID2D1Layer> l;
            if (FAILED(target_->CreateLayer(&l)) || !l) {
                return nullptr;
            }
            layerPool_.push_back(std::move(l));
        }
        return layerPool_[layerPoolUsed_++].Get();
    }

    // Rebuilt only when the stops change; start/end move per call.
    ID2D1LinearGradientBrush* UseLinearGradient(LinearGradientSlot& slot,
                                                const D2D1_GRADIENT_STOP* stops, UINT32 count,
                                                D2D1_POINT_2F start, D2D1_POINT_2F end) {
        const uint64_t key = HashStops(stops, count);
        if (!slot.brush || slot.key != key) {
            slot.brush.Reset();
            ComPtr<ID2D1GradientStopCollection> coll;
            if (FAILED(target_->CreateGradientStopCollection(stops, count, D2D1_GAMMA_2_2,
                                                             D2D1_EXTEND_MODE_CLAMP, &coll)) || !coll) {
                return nullptr;
            }
            if (FAILED(target_->CreateLinearGradientBrush(
                    D2D1::LinearGradientBrushProperties(start, end), coll.Get(), &slot.brush)) ||
                !slot.brush) {
                slot.brush.Reset();
                return nullptr;
            }
            slot.key = key;
        }
        slot.brush->SetStartPoint(start);
        slot.brush->SetEndPoint(end);
        return slot.brush.Get();
    }

    // While it is alive, nothing is drawn in `hole`, so what is behind shows through it. A gap is cut out like this and not
    // painted black, as what is behind it may be something else, or be fading. `at` moves or turns the hole.
    class CutOut {
       public:
        CutOut(Canvas& canvas, const D2D1_RECT_F& hole, float radius, const D2D1_MATRIX_3X2_F& at = D2D1::IdentityMatrix()) {
            constexpr float kFar = 4096.0f;
            ComPtr<ID2D1RectangleGeometry> all;
            ComPtr<ID2D1RoundedRectangleGeometry> inside;
            ComPtr<ID2D1GeometryGroup> around;
            ID2D1Factory* factory = canvas.d2dFactory_.Get();
            if (!factory || hole.right <= hole.left || hole.bottom <= hole.top ||
                FAILED(factory->CreateRectangleGeometry(D2D1::RectF(-kFar, -kFar, kFar, kFar), &all)) ||
                FAILED(factory->CreateRoundedRectangleGeometry(D2D1::RoundedRect(hole, radius, radius), &inside))) return;
            ID2D1Geometry* both[] = {all.Get(), inside.Get()};
            if (FAILED(factory->CreateGeometryGroup(D2D1_FILL_MODE_ALTERNATE, both, 2, &around))) return;
            ID2D1Layer* layer = canvas.AcquireLayer();
            if (!layer) return;
            target_ = canvas.target_.Get();
            target_->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), around.Get(), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, at), layer);
        }
        ~CutOut() {
            if (target_) target_->PopLayer();
        }
        CutOut(const CutOut&) = delete;
        CutOut& operator=(const CutOut&) = delete;

       private:
        ID2D1RenderTarget* target_ = nullptr;
    };

    // While it is alive, what is drawn is cut to `area`, and fades out toward its two ends: left and right, or top and
    // bottom. `before` and `after`, 0..1: how much, as there is only more to see behind an end now and then.
    class SoftEnds {
       public:
        enum class Along { X, Y };
        SoftEnds(Canvas& canvas, LinearGradientSlot& slot, const D2D1_RECT_F& area, Along along, float before, float after, float length)
            : target_(canvas.target_.Get()) {
            target_->PushAxisAlignedClip(area, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            if (std::max(before, after) <= 0.01f) return;
            const bool x = along == Along::X;
            const float share = std::min(length / std::max(x ? area.right - area.left : area.bottom - area.top, 1.0f), 0.5f);
            const D2D1_GRADIENT_STOP stops[] = {{0.0f, IslandUI::White(1.0f - before)}, {share, IslandUI::White(1.0f)},
                                                {1.0f - share, IslandUI::White(1.0f)}, {1.0f, IslandUI::White(1.0f - after)}};
            ID2D1Brush* mask = canvas.UseLinearGradient(slot, stops, 4, {area.left, area.top}, x ? D2D1::Point2F(area.right, area.top) : D2D1::Point2F(area.left, area.bottom));
            layer_ = mask ? canvas.AcquireLayer() : nullptr;
            if (layer_) target_->PushLayer(D2D1::LayerParameters(area, nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), 1.0f, mask), layer_);
        }
        ~SoftEnds() {
            if (layer_) target_->PopLayer();
            target_->PopAxisAlignedClip();
        }
        SoftEnds(const SoftEnds&) = delete;
        SoftEnds& operator=(const SoftEnds&) = delete;

       private:
        ID2D1RenderTarget* target_;
        ID2D1Layer* layer_ = nullptr;
    };

    // Cached by rect + radius. Ref-counted, so a caller holding it is safe even if the entry is evicted meanwhile.
    ComPtr<ID2D1Geometry> GetShapeGeometry(D2D1_RECT_F rect, float radius) {
        const ShapeKey key{rect.left, rect.top, rect.right, rect.bottom, radius};
        ShapeEntry* victim = &shapeCache_[0];
        for (ShapeEntry& e : shapeCache_) {
            if (e.geom && e.key == key) {
                e.lastUsed = ++shapeClock_;
                return e.geom;
            }
            if (e.lastUsed < victim->lastUsed) {
                victim = &e;  // empty entries have lastUsed == 0, so they go first
            }
        }

        ComPtr<ID2D1Geometry> geom;
        if (ComPtr<ID2D1PathGeometry> path = CreateContinuousShape(rect, radius)) path.As(&geom);
        if (!geom) {  // path creation failed: plain rounded rect
            ComPtr<ID2D1RoundedRectangleGeometry> rr;
            if (SUCCEEDED(d2dFactory_->CreateRoundedRectangleGeometry(
                    D2D1::RoundedRect(rect, radius, radius), &rr)) && rr) {
                rr.As(&geom);
            }
        }
        if (!geom) return nullptr;

        victim->key = key;
        victim->geom = geom;
        victim->lastUsed = ++shapeClock_;
        return geom;
    }

    // `smooth`: from a circular corner (0) to a continuous one (1), which a capsule has no room for.
    static void AddContinuousCorner(ID2D1GeometrySink* sink, D2D1_POINT_2F c, D2D1_POINT_2F u,
                                    D2D1_POINT_2F v, float r, float smooth) {
        static const float kCont[10][2] = {
            {1.52866483f, 0.0f}, {1.08849323f, 0.0f}, {0.86840689f, 0.0f}, {0.66993427f, 0.06549600f},
            {0.37282150f, 0.15470054f}, {0.15470054f, 0.37282150f}, {0.06549600f, 0.66993427f},
            {0.0f, 0.86840689f}, {0.0f, 1.08849323f}, {0.0f, 1.52866483f}};
        static const float kCirc[10][2] = {
            {1.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 0.0f},
            {0.44771525f, 0.0f}, {0.0f, 0.44771525f}, {0.0f, 1.0f},
            {0.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 1.0f}};
        D2D1_POINT_2F p[10];
        for (int i = 0; i < 10; ++i) {
            const float a = kCirc[i][0] + (kCont[i][0] - kCirc[i][0]) * smooth;
            const float b = kCirc[i][1] + (kCont[i][1] - kCirc[i][1]) * smooth;
            p[i] = D2D1::Point2F(c.x + (u.x * a + v.x * b) * r, c.y + (u.y * a + v.y * b) * r);
        }
        sink->AddLine(p[0]);
        sink->AddBezier(D2D1::BezierSegment(p[1], p[2], p[3]));
        sink->AddBezier(D2D1::BezierSegment(p[4], p[5], p[6]));
        sink->AddBezier(D2D1::BezierSegment(p[7], p[8], p[9]));
    }

    ComPtr<ID2D1PathGeometry> CreateContinuousShape(D2D1_RECT_F rect, float radius) {
        ComPtr<ID2D1PathGeometry> geom;
        if (!d2dFactory_ || FAILED(d2dFactory_->CreatePathGeometry(&geom))) return nullptr;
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

    void FillIslandShape(D2D1_RECT_F rect, float radius, ID2D1Brush* brush) {
        if (!brush) return;
        if (ComPtr<ID2D1Geometry> geom = GetShapeGeometry(rect, radius)) {
            target_->FillGeometry(geom.Get(), brush);
        }
    }

    std::optional<DrawnSize> scaling_;   // from IslandSprings. Without it, the island is as large as it is set to be
    float DrawnScale(const Settings& settings) const { return scaling_ ? scaling_->now : SizeScale(settings); }

    // Once a frame. The border fades as it comes and goes; to another thickness, out as it was and then in.
    void StepBorder(const Settings& settings) {
        // In whole pixels, as the screen is scaled, rounded down: 2 px at 125% would be thick as 3.
        const float wanted = std::floor(static_cast<float>(settings.borderPx) * ScreenScale());
        if (borderShown_.value <= 0.0f) borderWidth_ = wanted;
        const float to = borderWidth_ == wanted && wanted > 0.0f ? 1.0f : 0.0f;
        borderShown_.Ramp(to, (to > borderShown_.value ? Fades::kIn : Fades::kOut).sec);
        if (borderWidth_ != wanted) KeepAnimating();
    }

    void DrawPillSurface(D2D1_RECT_F rect, float radius, const Settings& settings) {
        // One soft shadow a little below the island.
        if (rect.right - rect.left > 4.0f && rect.bottom - rect.top > 4.0f) {
            shadow_.Draw(target_.Get(), rect, radius, std::min(DrawnScale(settings), 1.5f));
        }

        if (ID2D1SolidColorBrush* fillBrush = AcquireBrush(SystemColor::kBackground)) {
            FillIslandShape(rect, radius, fillBrush);
        }
        // Inside the edge, so the island is no larger with it.
        const float width = borderWidth_, inset = width * 0.5f;
        if (borderShown_.value > 0.0f && rect.right - rect.left > 4.0f && rect.bottom - rect.top > 4.0f) {
            const ComPtr<ID2D1Geometry> edge = GetShapeGeometry(D2D1::RectF(rect.left + inset, rect.top + inset, rect.right - inset, rect.bottom - inset), radius - inset);
            if (ID2D1SolidColorBrush* brush = edge ? AcquireBrush(IslandUI::White(Fill::kBorder * borderShown_.value)) : nullptr) target_->DrawGeometry(edge.Get(), brush, width);
        }
    }

    Animated borderShown_{0.0f};   // how far it has faded in
    float borderWidth_ = 0.0f;     // of the one that shows, in screen px
    IslandUI::Ui islandUi_;
    // At the island's own scale, for a view that isn't handed the settings.
    IslandUI::Ui& Kit() {
        islandUi_.rt = target_.Get();
        islandUi_.factory = d2dFactory_.Get();
        islandUi_.dw = dwriteFactory_.Get();
        islandUi_.scale = 1.0f;
        return islandUi_;
    }
    IslandUI::Ui& IslandUiFor(const Settings& settings, float scale) {
        Kit();
        islandUi_.family = settings.fontFamily;
        islandUi_.size = settings.baseSizeScale;
        islandUi_.scale = scale;
        return islandUi_;
    }
    void FillRound(D2D1_RECT_F r, float radius, D2D1_COLOR_F color) {
        if (ID2D1SolidColorBrush* b = AcquireBrush(color)) target_->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), b);
    }
    // For lines with round ends.
    ID2D1StrokeStyle* RoundEnds() {
        islandUi_.factory = d2dFactory_.Get();
        return islandUi_.Round();
    }
    // Clockwise from `from`. Both in turns: 0 is at the top, and a `length` of 1 is all of it.
    void DrawArc(D2D1_POINT_2F c, float r, float stroke, float from, float length, D2D1_COLOR_F color) {
        if (length <= 0.004f) return;
        ID2D1SolidColorBrush* brush = AcquireBrush(color);
        if (!brush || !d2dFactory_) return;
        if (length >= 0.999f) {
            target_->DrawEllipse(D2D1::Ellipse(c, r, r), brush, stroke);
            return;
        }
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(d2dFactory_->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
        const auto at = [&](float turns) {
            const float a = turns * kTau;
            return D2D1::Point2F(c.x + r * std::sin(a), c.y - r * std::cos(a));
        };
        sink->BeginFigure(at(from), D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddArc(D2D1::ArcSegment(at(from + length), D2D1::SizeF(r, r), 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE,
                                      length > 0.5f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        sink->Close();
        target_->DrawGeometry(path.Get(), brush, stroke, RoundEnds());
    }
    void FillCircle(D2D1_POINT_2F c, float radius, D2D1_COLOR_F color) {
        if (ID2D1SolidColorBrush* b = AcquireBrush(color)) target_->FillEllipse(D2D1::Ellipse(c, radius, radius), b);
    }

    // Recorded while this frame draws, published once it is presented.
    std::vector<HitRegion> frameHits_;
    float frameScrubL_ = 0.0f, frameScrubR_ = 0.0f;
    bool frameScrubValid_ = false;
    // What could be clicked by some point in the frame, to go back to when what was drawn since is on its way out.
    struct HitMark { size_t count; bool scrubValid; };
    HitMark MarkHits() const { return {frameHits_.size(), frameScrubValid_}; }
    void ForgetHitsSince(const HitMark& mark) {
        frameHits_.resize(mark.count);
        frameScrubValid_ = mark.scrubValid;
    }
    bool hitsEnabled_ = true;   // off while the expanded content is too small or faded to click

    D2D1_POINT_2F ToClient(float x, float y) const {
        D2D1_MATRIX_3X2_F m;
        target_->GetTransform(&m);
        return D2D1::Point2F(x * m._11 + y * m._21 + m._31, x * m._12 + y * m._22 + m._32);
    }
    // A page that may give way to another, as it is in this frame. The keyboard light is drawn after all pages, and
    // moves and fades by this. 0: on no page.
    struct Page { int id = 0; D2D1::Matrix3x2F place = D2D1::Matrix3x2F::Identity(); float alpha = 1.0f; };
    std::vector<Page> framePages_{1};
    int page_ = 0;
    const Page* PageOf(int id) const {
        const auto page = std::ranges::find(framePages_, id, &Page::id);
        return page == framePages_.end() ? nullptr : &*page;
    }
    // While one of these is alive, what is drawn is on that page, which can be one inside another. `alpha`: how much there is to see of it.
    class OnPage {
       public:
        OnPage(Canvas& canvas, int number, float alpha = 1.0f) : canvas_(canvas), outer_(canvas.page_) {
            const Page* outer = canvas.PageOf(outer_);
            Page page{.id = outer_ * kMostPages + number + 1, .alpha = alpha * (outer ? outer->alpha : 1.0f)};
            canvas.target_->GetTransform(&page.place);
            canvas.framePages_.push_back(page);
            canvas.page_ = page.id;
        }
        ~OnPage() { canvas_.page_ = outer_; }
        OnPage(const OnPage&) = delete;
        OnPage& operator=(const OnPage&) = delete;

       private:
        static constexpr int kMostPages = 100;
        Canvas& canvas_;
        int outer_;
    };
    // The shape of a button, for the keyboard light. Without one: a circle in a square area, else the area with round
    // corners.
    struct Outline { D2D1_RECT_F box; float radius; int page = 0; };   // `page`: as in HitRegion
    static Outline Round(D2D1_POINT_2F c, float r) { return {D2D1::RectF(c.x - r, c.y - r, c.x + r, c.y + r), r}; }
    static Outline Pill(const Box& box) { return {box, std::min(box.W(), box.H()) * 0.5f}; }
    // For what fills all of its area, like a card.
    static Outline Whole(const Box& box, float r) { return {box.Inset(KeyLight::kReach, KeyLight::kReach), std::max(0.0f, r - KeyLight::kReach)}; }
    Outline InClient(const Outline& o) const {
        const D2D1_POINT_2F from = ToClient(o.box.left, o.box.top), to = ToClient(o.box.right, o.box.bottom);
        return {{from.x, from.y, to.x, to.y}, o.radius * (o.box.right > o.box.left ? (to.x - from.x) / (o.box.right - o.box.left) : 1.0f), page_};
    }
    // A form's button that the keys are on. (Elsewhere that is one of the click areas.)
    void KeysAreOn(const Outline& outline) {
        if (hitsEnabled_ && target_) frameKeys_ = InClient(outline);
    }
    std::optional<Outline> frameKeys_;
    // Records `local` (in the current drawing space) as a click area.
    // Returns it, for what else there is to say about it, or nullptr while nothing can be clicked.
    HitRegion* AddHit(HitKind kind, int index, D2D1_RECT_F local, int priority = 0, std::optional<Outline> outline = {}) {
        if (!hitsEnabled_ || !target_) return nullptr;
        const D2D1_POINT_2F a = ToClient(local.left, local.top), b = ToClient(local.right, local.bottom);
        HitRegion r;
        r.kind = kind;
        r.index = index;
        r.priority = priority;
        r.l = std::min(a.x, b.x);
        r.t = std::min(a.y, b.y);
        r.r = std::max(a.x, b.x);
        r.b = std::max(a.y, b.y);
        if (!outline) {
            const float w = local.right - local.left, h = local.bottom - local.top;
            outline = std::fabs(w - h) < 2.0f && h < 50.0f ? Round({(local.left + local.right) * 0.5f, (local.top + local.bottom) * 0.5f}, h * 0.5f - 4.0f) : Outline{local, 9.0f};
        }
        const Outline shape = InClient(*outline);
        r.outline = shape.box;
        r.radius = shape.radius;
        r.page = shape.page;
        return &frameHits_.emplace_back(r);
    }
    void BeginHits() {
        frameHits_.clear();
        frameKeys_.reset();
        framePages_.assign(1, {});
        frameScrubValid_ = false;
        hitsEnabled_ = true;
    }
    void PublishHits() {
        g_store.hits.regions.swap(frameHits_);
        g_store.hits.scrubL = frameScrubL_;
        g_store.hits.scrubR = frameScrubR_;
        g_store.hits.scrubValid = frameScrubValid_;
    }

    // In *content* space: DrawPill scales it afterward, so this must not be scaled.
    static constexpr float kMaxRadius = 44.0f;
    float ContentIslandRadius(float contentHeight) const {
        return std::min(contentHeight * 0.5f, kMaxRadius);
    }

    // Clips content to the island. The shape mask (an offscreen layer) is only needed while the island resizes, a tab
    // slides, or the content fades; at rest a plain rectangle is enough. Returns true if a layer was pushed.
    bool PushContentClip(D2D1_RECT_F rect, ID2D1Geometry* mask, float alpha, ID2D1Layer* layer) {
        if (alpha < 0.999f || islandResizing_ || tabAnimating_) {
            target_->PushLayer(D2D1::LayerParameters(rect, mask, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                                     D2D1::IdentityMatrix(), alpha, nullptr, D2D1_LAYER_OPTIONS_NONE),
                               layer);
            return true;
        }
        target_->PushAxisAlignedClip(rect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        return false;
    }

    void PopContentClip(bool wasLayer) {
        if (wasLayer) target_->PopLayer();
        else target_->PopAxisAlignedClip();
    }

    bool islandResizing_ = true;    // in this frame: size or hover-grow still moving
    bool         tabAnimating_ = false;
    // Cached resources
    std::vector<ComPtr<ID2D1SolidColorBrush>> brushPool_;
    size_t brushPoolUsed_ = 0;
    std::vector<ComPtr<ID2D1Layer>> layerPool_;
    size_t layerPoolUsed_ = 0;
    ShapeEntry shapeCache_[kShapeCacheSize];
    uint64_t shapeClock_ = 0;
    IslandShadow shadow_;
};
