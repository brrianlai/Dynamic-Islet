// The words of a page that a setting puts in another place. What stays glides there, and what comes, goes, or changes fades.
// So does what would have a long way to go, from the one place to the other.
struct GlidingText {
    int key = 0;   // the same one before and after
    std::wstring text;
    D2D1_POINT_2F at{};   // its middle, and where its page has it from top to bottom
    float px = 0.0f;
    DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_SEMI_BOLD;
    D2D1_COLOR_F ink{};
    bool ticks = false;                            // its digits are all as wide
    D2D1_POINT_2F longest{kIslandWidth, kIslandHeight};   // further than this, it fades
    float room = TextCache::kNoEnd;                // a longer one fades out at the end
    bool rolls = false;                            // another text rolls in, as in RollingText, and doesn't only fade
    float aside = 0.0f;                            // it glides this jumps as it does, along with the others
};

class GlidingTexts {
   public:
    // Once a frame. `changed`: by a setting. Otherwise, they are at once where they belong. Says whether anything is on its way.
    bool Step(std::vector<GlidingText> texts, bool changed) {
        const bool here = seen_.Here(), starts = here && changed, moves = starts || (here && moving_);
        if (!moves) shown_.clear(), leaving_.clear();
        std::map<int, Shown> before = std::exchange(shown_, {});
        for (GlidingText& text : texts) {
            const auto was = before.find(text.key);
            Shown next;
            if (was == before.end()) {
                next.Put(text.at, text.px);
                if (moves) next.since = g_frame.now;
            } else {
                next = was->second;
                const bool rewritten = starts && text.text != next.goal.text;
                if (rewritten) next.goal.rolls = text.rolls;
                else text.rolls = next.goal.rolls;   // it may still be on its way in
                const float dx = text.at.x - next.goal.at.x, dy = text.at.y - next.goal.at.y;
                const bool jumps = ReduceMotion() ? dx != 0.0f || dy != 0.0f || text.px != next.goal.px : std::fabs(dx) > text.longest.x || std::fabs(dy) > text.longest.y;
                const float aside = Shift(dx < 0.0f ? -text.aside : text.aside);
                if (starts && jumps) {
                    Leave(next, {next.goal.at.x - aside, next.goal.at.y}, next.goal.px);
                    next.Put({text.at.x + aside, text.at.y}, text.px);
                } else if (rewritten) {
                    Leave(next, text.at, text.px);
                }
                if (rewritten || (starts && jumps)) next.since = g_frame.now;
                before.erase(was);
            }
            next.goal = std::move(text);
            shown_.emplace(next.goal.key, std::move(next));
        }
        for (const auto& [key, gone] : before) Leave(gone, gone.goal.at, gone.goal.px);

        moving_ = false;
        for (auto& [key, one] : shown_) moving_ |= one.Move() || one.Alpha() < 1.0f || one.Rise() != 0.0f;
        for (Shown& one : leaving_) one.Move();
        std::erase_if(leaving_, [](const Shown& one) { return one.Alpha() <= 0.003f; });
        moving_ |= !leaving_.empty();
        if (moving_) KeepAnimating();
        return moving_;
    }
    // `draw(text, at, px, alpha)`: each as it is now.
    template <class DrawOne>
    void Draw(ID2D1RenderTarget* target, const DrawOne& draw) const {
        D2D1_MATRIX_3X2_F place;
        target->GetTransform(&place);
        const auto one = [&](const Shown& shown) {
            const float alpha = shown.Alpha();
            if (alpha <= 0.003f) return;
            const TextCache::Ahead rest({(shown.goal.at.y - shown.y - shown.Rise()) * place._22}, true);
            draw(shown.goal, D2D1_POINT_2F{shown.x, shown.y + shown.Rise()}, static_cast<float>(shown.px), alpha);
        };
        for (const Shown& shown : leaving_) one(shown);
        for (const auto& [key, shown] : shown_) one(shown);
    }

   private:
    struct Shown {
        GlidingText goal;
        Animated x, y, px;
        double since = -10.0;   // when it came, or began to leave
        bool leaves = false;
        float from = 1.0f;      // how much there was to see of it then
        void Put(D2D1_POINT_2F at, float size) { x = at.x, y = at.y, px = size; }
        bool Move() {
            x.To(goal.at.x, Springs::kSlide, 0.05f), y.To(goal.at.y, Springs::kSlide, 0.05f), px.To(goal.px, Springs::kSlide, 0.05f);
            return x.Moving() || y.Moving() || px.Moving();
        }
        float Alpha() const {
            const float sec = MotionSince(since, g_frame.now);
            return leaves ? from * FadeOut(sec, Fades::kOut) : FadeIn(sec, Fades::kFollow);
        }
        float Rise() const {
            const float sec = MotionSince(since, g_frame.now);
            if (!goal.rolls || sec >= TextTurn::kSec) return 0.0f;
            const TextTurn turn = TextTurn::At(sec, goal.px);
            return leaves ? turn.goneDy : turn.dy;
        }
    };
    void Leave(Shown one, D2D1_POINT_2F to, float px) {
        one.from = one.Alpha();
        one.since = g_frame.now;
        one.leaves = true;
        one.goal.at = to, one.goal.px = px;
        leaving_.push_back(std::move(one));
    }

    std::map<int, Shown> shown_;
    std::vector<Shown> leaving_;
    Presence seen_;
    bool moving_ = false;
};
