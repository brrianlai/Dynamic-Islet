// The timer's or stopwatch's small pill. `rest`: its height at rest. `centered`: 0 level with the end of the main pill
// that stays put .. 1 in its middle.
struct SidePill { float width = 0.0f, height = 0.0f, rest = 0.0f, centered = 0.0f; };

// How large everything is drawn, as in SizeScale. `most`: the larger of two sizes on the way from one to the other, which
// the window has to hold.
struct DrawnSize { float now = 1.0f, most = 1.0f; };

// The size of the island and the small pill beside it. Growing bounces a little; shrinking doesn't, so the pill never
// dips below its resting size.
class IslandSprings {
   public:
    static constexpr float kClosedMost = 76.0f;   // px. From this height on, the island opens
    void Aim(D2D1_SIZE_F main, const std::optional<Activity>& side, float scale) {
        if (!std::exchange(sized_, true)) {   // nothing to grow from
            scale_.Reset(scale * kIslandWidth);
            most_ = scale, sideMost_ = kPillHeight * scale;
        }
        if (std::exchange(goal_, scale) != scale) most_ = std::max(most_, scale);
        scale_.target = scale * kIslandWidth;
        width_.target = main.width;
        height_.target = main.height;
        // The small pill waits until the main one is nearly closed before it comes out again, and goes at once when it
        // opens.
        opening_ = main.height >= kClosedMost * scale;
        const bool wasWanted = std::exchange(sideWanted_, side && !opening_ && height_.value < kClosedMost * scale);
        if (side && ProviderFor(side->kind).place == Place::Beside) {
            sideWidth_ = side->width;
            if (sideHeight_ <= 0.0f) sideHeight_ = side->height;
            // It comes out with the height it went in with, and changes to the main pill's from there.
            if (sideWanted_ && !wasWanted) {
                const bool taller = height_.value > sideHeight_;
                behind_.value = taller ? sideHeight_ - height_.value : 0.0f;
                behind_.velocity = taller ? -height_.velocity : 0.0f;
            }
        }
        // In the middle beside a taller alert, else at the end that stays put.
        centered_.target = !opening_ && main.height > kPillHeight * scale + 0.5f ? 1.0f : 0.0f;
        if (sideWanted_) {
            // It turns into the next thing from the size it has.
            if (side_ && out_.value > 0.0f) {
                const D2D1_SIZE_F was = side_->Rest();
                const bool other = side_->kind != side->kind;
                moreW_.value += was.width - side->width;
                if (other || ProviderFor(side->kind).place != Place::Beside) moreH_.value += was.height - (ProviderFor(side->kind).place == Place::Beside ? std::min(height_.value + behind_.value, sideMost_) : side->height);
            } else {
                moreW_.Reset(0.0f);
                moreH_.Reset(0.0f);
            }
            side_ = side;
        }
        out_.target = sideWanted_ ? 1.0f : 0.0f;
    }
    // True while anything moves, and for the step that lands: after a slow frame, that one can still be seen.
    bool Step(float dt) {
        const bool moved = Moving();
        dt = std::clamp(dt, 0.0f, 0.050f) * MotionSpeed();   // real time: a fast frame must not step the springs further
        if (ReduceMotion()) {
            for (SpringValue* s : {&width_, &height_, &scale_, &out_, &moreW_, &moreH_, &drop_, &behind_, &centered_, &asideX_, &asideY_}) s->Reset(s->target);
        }
        for (SpringValue* s : {&width_, &height_, &scale_}) {
            const bool growing = s->target > s->value;
            s->StepSpring(dt, growing ? Springs::kGrow.response : Springs::kShrink.response, growing ? Springs::kGrow.damping : Springs::kShrink.damping);
            if (s->value < 0.0f) s->value = s->velocity = 0.0f;
        }
        for (SpringValue* s : {&moreW_, &moreH_}) s->StepSpring(dt, 0.40f, 0.94f);
        behind_.StepSpring(dt, Springs::kShrink.response, Springs::kShrink.damping);
        centered_.StepSpring(dt, Springs::kShrink.response, 1.0f);
        drop_.StepSpring(dt, Springs::kPush.response, Springs::kPush.damping);
        for (SpringValue* s : {&asideX_, &asideY_}) {
            s->StepSpring(dt, Springs::kMove.response, Springs::kMove.damping);
            // On the last pixel, and slow: nothing more to see.
            if (std::fabs(s->target - s->value) < 0.5f && std::fabs(s->velocity) < 10.0f) s->Reset(s->target);
        }
        // Quick when the island opens, slower after a wide alert.
        out_.StepSpring(dt, sideWanted_ ? Springs::kSidePill.response : opening_ ? 0.20f : 0.32f, sideWanted_ ? Springs::kSidePill.damping : 1.0f);
        if (!sideWanted_ && out_.value < 0.001f) {   // any sooner and the last of its width goes in one step
            out_.Reset(0.0f);
            side_.reset();
        }
        for (SpringValue* s : {&width_, &height_, &scale_, &moreW_, &moreH_, &drop_, &behind_, &asideX_, &asideY_}) Land(*s, 0.01f);
        Land(centered_, 0.001f);
        if (scale_.value == scale_.target) most_ = goal_;
        sideMost_ = kPillHeight * Scale().now;
        if (side_) {
            D2D1_SIZE_F rest = side_->Rest();
            if (ProviderFor(side_->kind).place == Place::Beside) {
                // On the same spring as the main pill, so the two grow and shrink together, but no taller than music.
                // While the island is open, it keeps its height and slides in behind.
                rest.height = sideHeight_ = std::min(sideWanted_ ? height_.value + behind_.value : std::min(height_.value, sideHeight_), sideMost_);
            }
            side_->rest = rest;
            side_->width = rest.width + moreW_.value;
            side_->height = rest.height + moreH_.value;
        }
        return moved || Moving();
    }
    // A push of a few pixels when something arrives. `way`: 1 down, -1 up. Pushed again meanwhile, it goes on from
    // where it is.
    void Bounce(float way) {
        constexpr float kPush = 170.0f;   // px a second, for some 4 px
        drop_.velocity = way * std::max(way * drop_.velocity, kPush);
    }
    // Its offset on the screen, in px. It glides there, or is there at once if nobody sees it.
    void MoveAside(POINT to, bool atOnce) {
        asideX_.target = static_cast<float>(to.x);
        asideY_.target = static_cast<float>(to.y);
        if (atOnce || Gone()) asideX_.Reset(asideX_.target), asideY_.Reset(asideY_.target);
    }
    POINT Aside() const { return {std::lround(asideX_.value), std::lround(asideY_.value)}; }   // whole pixels: the window itself moves
    // At the start, and after being hidden.
    void Bloom() {
        width_.Reset(0.0f);
        height_.Reset(0.0f);
        out_.Reset(0.0f);
        sized_ = false;
    }
    bool Moving() const {
        const auto moves = [](const SpringValue* s) { return s->value != s->target || s->velocity != 0.0f; };
        return std::ranges::any_of(std::initializer_list<const SpringValue*>{&width_, &height_, &scale_, &out_, &moreW_, &moreH_, &drop_, &behind_, &centered_, &asideX_, &asideY_}, moves);
    }
    bool Gone() const { return width_.value < 0.5f && height_.value < 0.5f && std::fabs(width_.velocity) < 0.5f && std::fabs(height_.velocity) < 0.5f; }
    D2D1_SIZE_F Size() const { return {width_.value, height_.value}; }
    // Of what is on it, which grows and shrinks along with it.
    DrawnSize Scale() const { return {scale_.value == scale_.target ? goal_ : scale_.value / kIslandWidth, most_}; }
    float Drop() const { return drop_.value; }                        // how far down the push has it
    float Side() const { return out_.value; }                         // how far the small pill is out, 0..1
    const std::optional<Activity>& Beside() const { return side_; }   // kept while it leaves
    // The timer's or stopwatch's pill, also while it is hidden: its time needs a place to fly to.
    SidePill LivePill() const {
        const bool there = side_ && ProviderFor(side_->kind).place == Place::Beside;
        return there ? SidePill{side_->width, side_->height, side_->Rest().height, centered_.value} : SidePill{sideWidth_, sideHeight_, sideHeight_, centered_.value};
    }

   private:
    // As good as there, and slow: it is there. Otherwise, it would set off again whenever the loop next wakes.
    static void Land(SpringValue& s, float by) {
        if (std::fabs(s.velocity) <= by && std::fabs(s.target - s.value) <= by) s.Reset(s.target);
    }
    SpringValue width_, height_, out_, drop_, asideX_, asideY_;
    SpringValue scale_;           // as the width of the open island
    float goal_ = 1.0f, most_ = 1.0f;
    bool sized_ = false;          // it has had a size since it bloomed
    SpringValue moreW_, moreH_;   // how much larger the small pill still is than what it shows now
    bool opening_ = false;
    std::optional<Activity> side_;
    bool sideWanted_ = false;
    float sideWidth_ = 0.0f, sideHeight_ = 0.0f, sideMost_ = kPillHeight;
    SpringValue behind_;    // how much taller the small pill is than the main one, while that still closes: less than 0
    SpringValue centered_;   // as in SidePill
};
