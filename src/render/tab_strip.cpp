// The open island's pages: how one gives way to the next, and the dots at the edge.
class TabStrip {
   public:
    explicit TabStrip(Canvas& canvas) : canvas_(canvas) {}

    // tabPos_ is which page is in view, whole or in between, and springs to the one that is picked. Each page is drawn by how
    // far it is from there, so turning back half way or going on fast never starts anything over.
    void Reset() {
        tabInit_ = false;
        canvas_.tabAnimating_ = false;
    }

    template <typename DrawFn>
    void Draw(int tabIdx, const std::vector<Tab>& tabs, D2D1_RECT_F rect, DrawFn&& drawTab) {
        const int count = static_cast<int>(tabs.size());
        if (count <= 0) return Reset();
        tabIdx = std::clamp(tabIdx, 0, count - 1);
        TurnTo(tabIdx, tabs);
        canvas_.tabAnimating_ = tabPos_.Moving();
        if (!canvas_.tabAnimating_) {
            standIn_ = kNone;
            const Canvas::OnPage page(canvas_, static_cast<int>(tabs[tabIdx]));
            drawTab(tabs[tabIdx]);
            return;
        }
        if (!tabLayer_) canvas_.target_->CreateLayer(&tabLayer_);
        const auto draw = [&](int place) {
            if ((place >= 0 && place < count) || place == standIn_) DrawPage(rect, TabAt(place), static_cast<float>(place) - tabPos_, drawTab);
        };
        // The nearer one last, on top.
        const int upper = static_cast<int>(std::floor(tabPos_)), nearer = tabPos_ - static_cast<float>(upper) < 0.5f ? upper : upper + 1;
        draw(2 * upper + 1 - nearer);
        draw(nearer);
    }

    // Whether that page is on its way out.
    bool Leaving(Tab tab) const { return canvas_.tabAnimating_ && standIn_ != kNone && leaving_ == tab; }

    // Vertical page dots on the right edge, like a widget stack: equal
    // round dots, the current page white and the rest dim. Brightness follows
    // the carousel spring, so mid-swipe it cross-fades between the two pages.
    // They fade away when nothing has happened for a few seconds, and inside a page of the control center, which has
    // its own way back.
    static bool HidesDots(const Settings& settings) {
        const TabProvider* tab = ProviderFor(CurrentTab(settings));
        return tab && tab->HidesDots();
    }
    static constexpr double kDotsRestSec = 3.0;
    Animated dotsShown_ = 1.0f;
    Animated dotCount_{0.0f, kForever};   // moves along when a tab comes or goes
    Presence dotsSeen_;
    double dotsWokenAt_ = 0.0;
    // The pointer moved on the island, or the wheel turned.
    void WakeDots(double now) {
        if (now - dotsWokenAt_ >= kDotsRestSec) RequestFrame();
        dotsWokenAt_ = now;
    }
    void DrawDots(D2D1_RECT_F rect, int tabCount, bool hide, double now) {
        if (tabCount <= 1) return;
        const bool here = dotsSeen_.Here();
        if (!here || tabPos_.Moving() || hide) dotsWokenAt_ = now;   // just opened, or on the way to another page
        if (!here) dotCount_ = static_cast<float>(tabCount);
        dotCount_.To(static_cast<float>(tabCount), Springs::kMark);
        const bool awake = now - dotsWokenAt_ < kDotsRestSec;
        if (awake && !hide) DrawAgainAt(dotsWokenAt_ + kDotsRestSec);
        if (dotsShown_.To(awake && !hide ? 1.0f : 0.0f, awake ? Springs::kChange : Springs::kRest) < 0.01f) return;
        constexpr float kDotR = 2.25f;
        constexpr float kPitch = 8.5f;
        constexpr float kEdgeInset = 9.0f; // dot center from the island edge
        const float dotX = rect.right - kEdgeInset;
        const float startY = (rect.top + rect.bottom) * 0.5f - kPitch * (dotCount_ - 1.0f) * 0.5f;
        const int left = standIn_ == kNone ? kNone : FindTab(tabs_, leaving_);
        for (int i = 0; static_cast<float>(i) < dotCount_; ++i) {
            const int place = standIn_ == kNone || i == goal_ ? i : i == left ? standIn_ : kNone;
            const float onPage = SmoothStep01(std::clamp(1.0f - std::fabs(tabPos_ - static_cast<float>(place)), 0.0f, 1.0f));
            const float a = (0.30f + 0.70f * onPage) * std::clamp<float>(dotsShown_, 0.0f, 1.0f) * std::min(1.0f, dotCount_ - static_cast<float>(i));
            canvas_.FillCircle(D2D1::Point2F(dotX, startY + kPitch * static_cast<float>(i)), kDotR, IslandUI::White(a));
        }
    }

   private:
    void TurnTo(int tabIdx, const std::vector<Tab>& tabs) {
        const int count = static_cast<int>(tabs.size());
        // At once if the island has only just opened.
        if (!std::exchange(tabInit_, true)) {
            tabs_ = tabs;
            tabPos_ = static_cast<float>(tabIdx);
            goal_ = tabIdx;
            standIn_ = kNone;
        } else if (tabs != tabs_) {
            // A tab has come or gone. The page in view stays, wherever it is now; if it is the one that has gone, it gives way
            // to the new one from the side it was on.
            const int nearest = static_cast<int>(std::lround(tabPos_)), at = FindTab(tabs, TabAt(nearest));
            const bool below = FindTab(tabs_, tabs[tabIdx]) < nearest;
            leaving_ = TabAt(nearest);
            tabs_ = tabs;
            standIn_ = at >= 0 ? kNone : tabIdx + (below ? 1 : -1);
            goal_ = at >= 0 ? at : tabIdx;
            tabPos_ = static_cast<float>(at >= 0 ? at : standIn_);
        }
        // Straight to a tab further away: the one it leaves takes the place next to it, so none of those in between go by.
        if (tabIdx != goal_) {
            const Tab seen = TabAt(static_cast<int>(std::lround(tabPos_)));
            const int from = FindTab(tabs_, seen);
            const bool jump = std::abs(tabIdx - goal_) > 1 && std::abs(tabIdx - from) > 1;
            standIn_ = kNone;
            if (jump) {
                leaving_ = seen;
                standIn_ = tabIdx + (tabIdx > from ? -1 : 1);
                tabPos_ = static_cast<float>(standIn_);
            }
            goal_ = tabIdx;
        }
        tabPos_.To(static_cast<float>(tabIdx), Springs::kSlide.response, ReduceMotion() ? 1.0f : Springs::kSlide.damping, 0.0008f);
        // The first and the last are where it ends, with no bump.
        const float within = std::clamp(tabPos_.value, standIn_ == -1 ? -1.0f : 0.0f, static_cast<float>(std::max(count - 1, standIn_)));
        if (within != tabPos_.value) {
            tabPos_.value = within;
            tabPos_.velocity = 0.0f;
        }
    }
    // `away`: how far from the middle it is, in pages; below if it is more than 0.
    template <typename DrawFn>
    void DrawPage(const D2D1_RECT_F& rect, Tab tab, float away, const DrawFn& drawTab) {
        const float gone = SmoothStep01(std::fabs(away));
        const float alpha = std::pow(1.0f - gone, 1.4f);   // a little fainter half way, so two texts never mix
        if (alpha <= 0.004f) return;
        // Full size a little before it stops, so its letters take their last height while they still move (TextCache::CleanScale).
        const float scale = 1.0f - (ReduceMotion() ? 0.0f : 0.035f) * std::max(0.0f, (gone - 0.02f) / 0.98f);
        const D2D1_POINT_2F center = {(rect.left + rect.right) * 0.5f, (rect.top + rect.bottom) * 0.5f};
        const float down = away * Shift(34.0f);
        const float middle = canvas_.ToClient(center.x, center.y).y, moved = canvas_.ToClient(center.x, center.y + down).y;
        const TextCache::Ahead rest({middle - moved / scale, 1.0f / scale}, true);
        const Transformed placed(canvas_.target_.Get(), D2D1::Matrix3x2F::Scale(scale, scale, center) * D2D1::Matrix3x2F::Translation(0.0f, down));
        const Canvas::OnPage page(canvas_, static_cast<int>(tab), alpha);
        const bool fades = alpha < 0.995f && tabLayer_;
        if (fades) {
            canvas_.target_->PushLayer(D2D1::LayerParameters(rect, nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), alpha), tabLayer_.Get());
        }
        drawTab(tab);
        if (fades) canvas_.target_->PopLayer();
    }
    static constexpr int kNone = -100;
    std::vector<Tab> tabs_;             // as of the last frame
    bool         tabInit_ = false;      // false = next draw snaps to the selected tab
    Animated     tabPos_{0.0f, kForever};   // continuous position the spring moves
    int          goal_ = 0;             // the tab it is on its way to
    int          standIn_ = kNone;      // during a jump: the place where the tab it leaves is drawn,
    Tab          leaving_ = Tab::Clock; // and that tab
    Tab TabAt(int place) const { return place == standIn_ ? leaving_ : tabs_[std::clamp(place, 0, static_cast<int>(tabs_.size()) - 1)]; }
    ComPtr<ID2D1Layer> tabLayer_;       // reused layer for the tab fade
    Canvas& canvas_;
};
