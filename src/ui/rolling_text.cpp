// A text that a setting writes in another way: "3 PM" and "15:00". The old one rolls out as the new one rolls in. Any
// other change is there at once.
class RollingText {
   public:
    // Once a frame. `written`: how the setting has it. Says whether it is on its way.
    bool Step(const std::wstring& to, int written) {
        const bool here = seen_.Here(), other = std::exchange(written_, written) != written;
        if (!here) {
            at_ = -10.0;
        } else if (other && to != text_) {
            from_ = Turn(0.0f).alpha;
            before_ = text_;
            at_ = g_frame.now;
        }
        text_ = to;
        if (Rolls()) KeepAnimating();
        return Rolls();
    }
    // Before a Step: whatever it says next rolls in, with nothing rolling out.
    void Enter() {
        text_.clear();
        written_ = -1;
        seen_.Arrive();
    }
    bool Rolls() const { return MotionSince(at_, g_frame.now) < TextTurn::kSec; }
    // `draw(text, alpha, dy)`: the old one, then the new one.
    template <class DrawOne>
    void Draw(float px, const DrawOne& draw) const {
        const TextTurn turn = Turn(px);
        if (from_ * turn.goneAlpha > 0.003f) draw(before_, from_ * turn.goneAlpha, turn.goneDy);
        if (turn.alpha > 0.003f) draw(text_, turn.alpha, turn.dy);
    }
    const std::wstring& Before() const { return before_; }
    // How far what is beside it has come to its new place, 0..1.
    float Slid() const { return ReduceMotion() ? 1.0f : SpringCurve(MotionSince(at_, g_frame.now), Springs::kSlide); }
    // The words that both begin with. They can stay where they are.
    std::wstring Kept() const {
        const auto differs = std::ranges::mismatch(text_, before_).in1;
        const size_t space = text_.substr(0, static_cast<size_t>(differs - text_.begin())).rfind(L' ');
        return space == std::wstring::npos ? std::wstring() : text_.substr(0, space + 1);
    }

   private:
    TextTurn Turn(float px) const { return TextTurn::At(MotionSince(at_, g_frame.now), px); }

    std::wstring text_, before_;
    int written_ = -1;
    double at_ = -10.0;
    float from_ = 1.0f;   // how much there was to see of the old one
    Presence seen_;
};
