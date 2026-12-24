// The island's size, and the small pill beside it. Growing is a touch bouncy, so it blooms open; shrinking settles
// without going past, so the pill never dips below its resting size.
class IslandSprings {
   public:
    void Aim(D2D1_SIZE_F main, const std::optional<Activity>& side, float scale) {
        width_.target = main.width;
        height_.target = main.height;
        // Closing, the small pill waits for the main one to be nearly down before it comes out again.
        // Opening it goes at once, or the main one would give way to it first and then come back.
        opening_ = main.height >= 76.0f * scale;
        sideWanted_ = side && !opening_ && height_.value < 76.0f * scale;
        if (sideWanted_) {
            // It turns into the next thing from the size it has.
            if (side_ && out_.value > 0.0f) {
                const D2D1_SIZE_F was = side_->Rest();
                const bool other = side_->kind != side->kind;
                moreW_.value += was.width - side->width;
                if (other || ProviderFor(side->kind).place != Place::Beside) moreH_.value += was.height - (ProviderFor(side->kind).place == Place::Beside ? height_.value : side->height);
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
            for (SpringValue* s : {&width_, &height_, &out_, &moreW_, &moreH_, &drop_}) s->Reset(s->target);
        }
        for (SpringValue* s : {&width_, &height_}) {
            const bool growing = s->target > s->value;
            s->StepSpring(dt, growing ? Springs::kGrow.response : 0.36f, growing ? Springs::kGrow.damping : 0.94f);
            if (s->value < 0.0f) s->value = s->velocity = 0.0f;
        }
        for (SpringValue* s : {&moreW_, &moreH_}) s->StepSpring(dt, 0.40f, 0.94f);
        drop_.StepSpring(dt, 0.32f, 0.55f);
        // Out of the way of an opening island it is quick. A wide alert that has had its time takes longer to go in.
        out_.StepSpring(dt, sideWanted_ ? 0.46f : opening_ ? 0.20f : 0.32f, sideWanted_ ? 0.78f : 1.0f);
        if (!sideWanted_ && out_.value < 0.001f) {   // any sooner and the last of its width goes in one step
            out_.Reset(0.0f);
            side_.reset();
        }
        if (side_) {
            D2D1_SIZE_F rest = side_->Rest();
            if (ProviderFor(side_->kind).place == Place::Beside) {
                // As tall as the main pill, on the same spring, so the two grow and shrink together. While the island is
                // open it stops at the height it had, and slides in behind.
                rest.height = sideHeight_ = sideWanted_ ? height_.value : std::min(height_.value, sideHeight_);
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
        constexpr float kPush = 150.0f;   // px a second, for some 4 px
        drop_.velocity = way * std::max(way * drop_.velocity, kPush);
    }
    // From nothing: at the start, and after being hidden.
    void Bloom() {
        width_.Reset(0.0f);
        height_.Reset(0.0f);
        out_.Reset(0.0f);
    }
    bool Moving() const { return Moving(width_, 0.01f) || Moving(height_, 0.01f) || Moving(moreW_, 0.01f) || Moving(moreH_, 0.01f) || Moving(drop_, 0.01f) || out_.value != out_.target; }
    bool Gone() const { return width_.value < 0.5f && height_.value < 0.5f && std::fabs(width_.velocity) < 0.5f && std::fabs(height_.velocity) < 0.5f; }
    D2D1_SIZE_F Size() const { return {width_.value, height_.value}; }
    float Drop() const { return drop_.value; }                        // how far the push has it from its place, down
    float Side() const { return out_.value; }                         // how far the small pill is out, 0..1
    const std::optional<Activity>& Beside() const { return side_; }   // kept while it leaves

   private:
    static bool Moving(const SpringValue& s, float by) { return std::fabs(s.velocity) > by || std::fabs(s.target - s.value) > by; }
    SpringValue width_, height_, out_, drop_;
    SpringValue moreW_, moreH_;   // how much larger the small pill still is than what it shows now
    bool opening_ = false;
    std::optional<Activity> side_;
    bool sideWanted_ = false;
    float sideHeight_ = 0.0f;
};
