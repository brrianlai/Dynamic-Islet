// Scrolling list
//
// Where a list taller than its space has got to. Plain logic, no drawing (tests/tools_test.cpp).
struct ScrollList {
    float content = 0.0f, view = 0.0f;   // the heights, set each time it is drawn
    float target = 0.0f;                 // where the wheel has sent it
    SpringFloat at;                      // where it is on the way there

    float Max() const { return std::max(0.0f, content - view); }
    void Lay(float contentHeight, float viewHeight) {
        content = contentHeight;
        view = viewHeight;
        target = std::clamp(target, 0.0f, Max());
    }
    // Scrolls no further than it takes to have all of a row in sight, and a little of the one beyond it.
    void Show(float top, float bottom) {
        constexpr float kBeyond = 12.0f;
        target = std::clamp(std::clamp(target, bottom + kBeyond - view, std::max(bottom + kBeyond - view, top - kBeyond)), 0.0f, Max());
    }
    void By(float distance) { target = std::clamp(target + distance, 0.0f, Max()); }
    bool Step(float dt) { return at.Step(target, dt, 0.26f, 1.0f, 0.05f); }
    // Something came in above what is being looked at: that stays where it is on screen. At the top, the list shows
    // the new row, moving down to make room.
    void Insert(float height) {
        content += height;
        if (target > 0.5f) target += height;
        at.value += height;
    }
    // How strongly each end fades out: only where there is more to see.
    float FadeAbove() const { return std::clamp(at.value / 14.0f, 0.0f, 1.0f); }
    float FadeBelow() const { return std::clamp((Max() - at.value) / 14.0f, 0.0f, 1.0f); }
};

