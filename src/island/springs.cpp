// The timer's or stopwatch's small pill. `rest`: its height, but for what it still has of the pill it was before.
// `centered`: 0 level with the end of the main pill that stays put .. 1 in its middle.
struct SidePill { float width = 0.0f, height = 0.0f, rest = 0.0f, centered = 0.0f; };

// The island's size, and the small pill beside it. Growing is a touch bouncy, so it blooms open; shrinking settles
// without going past, so the pill never dips below its resting size.
class IslandSprings {
   public:
    static constexpr float kClosedMost = 76.0f;   // px. An island that is to be this tall opens
    void Aim(D2D1_SIZE_F main, const std::optional<Activity>& side, float scale) {
        width_.target = main.width;
        height_.target = main.height;
        // Closing, the small pill waits for the main one to be nearly down before it comes out again.
        // Opening, it goes at once, or the main one would give way to it first and then come back.
        opening_ = main.height >= kClosedMost * scale;
        sideMost_ = kPillHeight * scale;
        const bool wasWanted = std::exchange(sideWanted_, side && !opening_ && height_.value < kClosedMost * scale);
        if (side && ProviderFor(side->kind).place == Place::Beside) {
            sideWidth_ = side->width;
            if (sideHeight_ <= 0.0f) sideHeight_ = side->height;
            // It comes out of an island that is still closing with the height it went in with, and from there to the main pill's.
            if (sideWanted_ && !wasWanted) {
                const bool taller = height_.value > sideHeight_;
                behind_.value = taller ? sideHeight_ - height_.value : 0.0f;
                behind_.velocity = taller ? -height_.velocity : 0.0f;
            }
        }
        // Beside a taller alert, it is in the middle. An island that opens has it at the end that stays put.
        centered_.target = !opening_ && main.height > sideMost_ + 0.5f ? 1.0f : 0.0f;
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
    // True while anything moves.
    bool Step(float dt) {
        dt = std::clamp(dt, 0.0f, 0.050f) * MotionSpeed();   // real time: a fast frame must not step the springs further
        if (ReduceMotion()) {
            for (SpringValue* s : {&width_, &height_, &out_, &moreW_, &moreH_, &drop_, &behind_, &centered_, &asideX_, &asideY_}) s->Reset(s->target);
        }
        for (SpringValue* s : {&width_, &height_}) {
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
            // It goes by whole pixels: on the last one, and slow, there is nothing more to see.
            if (std::fabs(s->target - s->value) < 0.5f && std::fabs(s->velocity) < 10.0f) s->Reset(s->target);
        }
        // Out of the way of an opening island it is quick. A wide alert that has had its time takes longer to go in.
        out_.StepSpring(dt, sideWanted_ ? Springs::kSidePill.response : opening_ ? 0.20f : 0.32f, sideWanted_ ? Springs::kSidePill.damping : 1.0f);
        if (!sideWanted_ && out_.value < 0.001f) {   // any sooner and the last of its width goes in one step
            out_.Reset(0.0f);
            side_.reset();
        }
        for (SpringValue* s : {&width_, &height_, &moreW_, &moreH_, &drop_, &behind_, &asideX_, &asideY_}) Land(*s, 0.01f);
        Land(centered_, 0.001f);
        if (side_) {
            D2D1_SIZE_F rest = side_->Rest();
            if (ProviderFor(side_->kind).place == Place::Beside) {
                // As tall as the main pill, on the same spring, so the two grow and shrink together, but no taller than
                // music. While the island is open, it stops at the height it had, and slides in behind.
                rest.height = sideHeight_ = std::min(sideWanted_ ? height_.value + behind_.value : std::min(height_.value, sideHeight_), sideMost_);
            }
            side_->rest = rest;
            side_->width = rest.width + moreW_.value;
            side_->height = rest.height + moreH_.value;
        }
        return Moving();
    }
    // Something arrives: a push of a few pixels, which it comes back from. `way`: 1 down, -1 up. Pushed again meanwhile, it
    // goes on from where it is.
    void Bounce(float way) {
        constexpr float kPush = 170.0f;   // px a second, for some 4 px
        drop_.velocity = way * std::max(way * drop_.velocity, kPush);
    }
    // How far it is to be from its place on the screen, in px. It glides there, or is there at once if nobody sees it.
    void MoveAside(POINT to, bool atOnce) {
        asideX_.target = static_cast<float>(to.x);
        asideY_.target = static_cast<float>(to.y);
        if (atOnce || Gone()) asideX_.Reset(asideX_.target), asideY_.Reset(asideY_.target);
    }
    POINT Aside() const { return {std::lround(asideX_.value), std::lround(asideY_.value)}; }   // whole pixels: the window itself moves
    // From nothing: at the start, and after being hidden.
    void Bloom() {
        width_.Reset(0.0f);
        height_.Reset(0.0f);
        out_.Reset(0.0f);
    }
    bool Moving() const {
        const auto moves = [](const SpringValue* s) { return s->value != s->target || s->velocity != 0.0f; };
        return std::ranges::any_of(std::initializer_list<const SpringValue*>{&width_, &height_, &out_, &moreW_, &moreH_, &drop_, &behind_, &centered_, &asideX_, &asideY_}, moves);
    }
    bool Gone() const { return width_.value < 0.5f && height_.value < 0.5f && std::fabs(width_.velocity) < 0.5f && std::fabs(height_.velocity) < 0.5f; }
    D2D1_SIZE_F Size() const { return {width_.value, height_.value}; }
    float Drop() const { return drop_.value; }                        // how far the push has it from its place, down
    float Side() const { return out_.value; }                         // how far the small pill is out, 0..1
    const std::optional<Activity>& Beside() const { return side_; }   // kept while it leaves
    // The timer's or stopwatch's pill, also while it is hidden: its time on the way to it or from it needs a place to aim at.
    SidePill LivePill() const {
        const bool there = side_ && ProviderFor(side_->kind).place == Place::Beside;
        return there ? SidePill{side_->width, side_->height, side_->Rest().height, centered_.value} : SidePill{sideWidth_, sideHeight_, sideHeight_, centered_.value};
    }

   private:
    // As good as there, and slow: it is there. Left a touch beside its place, it would set off again whenever the loop next wakes.
    static void Land(SpringValue& s, float by) {
        if (std::fabs(s.velocity) <= by && std::fabs(s.target - s.value) <= by) s.Reset(s.target);
    }
    SpringValue width_, height_, out_, drop_, asideX_, asideY_;
    SpringValue moreW_, moreH_;   // how much larger the small pill still is than what it shows now
    bool opening_ = false;
    std::optional<Activity> side_;
    bool sideWanted_ = false;
    float sideWidth_ = 0.0f, sideHeight_ = 0.0f, sideMost_ = kPillHeight;
    SpringValue behind_;    // how much taller the small pill is than the main one, while that still closes: less than 0
    SpringValue centered_;   // as in SidePill
};
