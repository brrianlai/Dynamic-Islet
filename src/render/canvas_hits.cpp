// The light over the button that the keys are on. Not orange: that already means that something is picked.
namespace KeyLight { constexpr float kReach = 4.0f, kStrength = 0.26f; }

// The click areas and keyboard outlines recorded for a frame, in window coordinates.
class CanvasHits : public GpuSurface {
   public:
    // Recorded while this frame draws, published once it is presented.
    std::vector<HitRegion> frameHits_;
    float frameScrubL_ = 0.0f, frameScrubR_ = 0.0f;
    bool frameScrubValid_ = false;
    // What is drawn but can't be clicked, as while the island closes. The keyboard light still follows it.
    std::vector<HitRegion> fadingHits_;
    float alpha_ = 1.0f;   // of what is drawn now, through the fades around it
    // What could be clicked by some point in the frame, to go back to when what was drawn since is on its way out.
    struct HitMark { size_t count; bool scrubValid; };
    HitMark MarkHits() const { return {frameHits_.size(), frameScrubValid_}; }
    void ForgetHitsSince(const HitMark& mark) {
        fadingHits_.insert(fadingHits_.end(), frameHits_.begin() + static_cast<ptrdiff_t>(mark.count), frameHits_.end());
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
        OnPage(CanvasHits& canvas, int number, float alpha = 1.0f) : canvas_(canvas), outer_(canvas.page_) {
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
        CanvasHits& canvas_;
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
        if (!target_) return nullptr;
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
        r.alpha = alpha_;
        if (hitsEnabled_) return &frameHits_.emplace_back(r);
        fadingHits_.push_back(r);
        return nullptr;
    }
    void BeginHits() {
        frameHits_.clear();
        fadingHits_.clear();
        alpha_ = 1.0f;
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
};
