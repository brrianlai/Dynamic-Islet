constexpr float kTau = 6.2831853f;   // all the way round

// Windows' "Animation effects" setting. Off: whatever would slide, grow or bounce is simply where it belongs. Fades stay, and
// so does what shows something: the waveform, sliders and progress.
std::atomic<bool> g_reduceMotion{false};
bool ReduceMotion() { return g_reduceMotion.load(std::memory_order_relaxed); }
// True when it changed.
bool ReadReduceMotion() {
    BOOL animate = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
    return g_reduceMotion.exchange(!animate) != !animate;
}
std::atomic<float> g_motionSpeed{1.0f};   // the "Animation speed" setting: 2 is twice as fast
// @testing
std::atomic<float> g_testSpeed{1.0f};   // of the test menu, on top of the setting
// @end testing
float SpeedSet() { return g_motionSpeed.load(std::memory_order_relaxed); }
float MotionSpeed() {
    float speed = SpeedSet();
    // @testing
    speed *= g_testSpeed.load(std::memory_order_relaxed);
    // @end testing
    return speed;
}
// How far along something is that began at `at`, in seconds at the usual speed.
float MotionSince(double at, double now) { return static_cast<float>((now - at) * MotionSpeed()); }

// How far something slides while it fades in or out.
float Shift(float px) { return ReduceMotion() ? 0.0f : px; }

// A float that animates on a spring. Reads as a plain float; assigning
// snaps it. Step() returns true while it is still moving.
struct SpringFloat {
    float value = 0.0f;
    float velocity = 0.0f;
    SpringFloat() = default;
    SpringFloat(float v) : value(v) {}
    SpringFloat& operator=(float v) { value = v; velocity = 0.0f; return *this; }
    operator float() const { return value; }
    // Spring: `response` is the undamped period in seconds, `damping` 1.0 is
    // critically damped (no overshoot). Returns true while still moving; snaps to the
    // target once within `settle`.
    bool Step(float target, float dt, float response, float damping = 1.0f, float settle = 0.002f) {
        const float omega = kTau / std::max(response, 0.02f);
        const float k = omega * omega, c = 2.0f * damping * omega;
        for (float left = dt; left > 0.0f;) {
            const float h = std::min(left, 0.002f);
            velocity += (-k * (value - target) - c * velocity) * h;
            value += velocity * h;
            left -= h;
        }
        if (std::fabs(value - target) < settle && std::fabs(velocity) < settle * 10.0f) { value = target; velocity = 0.0f; return false; }
        return true;
    }
};

// A spring that carries its own target (the window's island size springs); same math.
struct SpringValue {
    float value = 0.0f;
    float velocity = 0.0f;
    float target = 0.0f;
    void Reset(float v) { value = target = v; velocity = 0.0f; }
    void StepSpring(float dt, float response, float dampingFraction) {
        SpringFloat f;
        f.value = value;
        f.velocity = velocity;
        f.Step(target, dt, response, dampingFraction, 0.001f);
        value = f.value;
        velocity = f.velocity;
    }
};

constexpr double kForever = 1e9;
// Draw code whose picture changes by itself at a known time (a clock, a label that takes turns): draw then. The
// nearest one counts, and each frame says it anew. Window thread only.
double g_drawAgainAt = kForever;
void DrawAgainAt(double when) { g_drawAgainAt = std::min(g_drawAgainAt, when); }

// Frame clock
//
// One for the whole island. BeginFrame moves it on as each frame starts, and everything drawn in that frame reads it.
// Window thread only.
struct Frame {
    uint64_t number = 1;
    double now = -1.0;
    float dt = 0.0f;   // for what moves: the time below, at the speed that is set
    float real = 0.0f; // since the last frame; after a rest, one ordinary step, so nothing starts halfway
} g_frame;

void BeginFrame(double now) {
    const double gap = now - g_frame.now;
    g_frame.real = gap > 0.25 || gap < 0.0 ? 1.0f / 60.0f : std::min(static_cast<float>(gap), 0.05f);
    g_frame.dt = g_frame.real * MotionSpeed();
    g_frame.now = now;
    ++g_frame.number;
    g_drawAgainAt = kForever;
}
// The island was off screen: whatever is drawn next was not there a moment ago.
void SkipFrame() { ++g_frame.number; }

// Whether something was on screen just before this frame. No frames are drawn while nothing moves, so it counts
// frames and not only time: a view that sat still for a minute is still there.
struct Presence {
    uint64_t frame = 0;
    double at = -kForever;
    bool here = false;
    // `away`: how many seconds it may have been gone and still count. Asking twice in a frame gives the same answer.
    bool Here(double away = 0.25) {
        if (frame == g_frame.number) return here;
        here = frame + 1 == g_frame.number || g_frame.now - at < away;
        frame = g_frame.number;
        at = g_frame.now;
        return here;
    }
    void Forget() { *this = Presence{}; }
    void Arrive() { frame = g_frame.number - 1; at = g_frame.now; }   // as if it had been there all along
};

// A value on a spring that looks after itself: To() moves it by this frame's time and asks for another frame while it
// is on its way. If its view was not on screen, it is simply there. Assigning a value puts it there at once, and the
// next To() moves on from it.
struct Animated : SpringFloat {
    Presence seen;
    double away = 0.25;   // gone for longer than this, and it no longer carries on from where it was
    float goal = 0.0f;

    Animated(float v = 0.0f, double awaySec = 0.25) : SpringFloat(v), away(awaySec), goal(v) {}
    Animated& operator=(float v) {
        SpringFloat::operator=(v);
        goal = v;
        seen.Arrive();
        return *this;
    }
    void Forget() { seen.Forget(); }
    bool Moving() const { return velocity != 0.0f || value != goal; }

    // A spring that may overshoot (damping below 1) moves something; at 1 it is a fade or a level, unless it says Travel().
    float To(float target, float response, float damping = 1.0f, float settle = 0.002f, void (*ask)() = KeepAnimating) {
        if (seen.frame == g_frame.number) return value;   // moved already; a control may be drawn twice in a frame
        goal = target;
        if ((!seen.Here(away) && away < kForever) || (damping < 1.0f && ReduceMotion())) {
            value = target;
            velocity = 0.0f;
        } else if (Step(target, g_frame.dt, response, damping, settle)) {
            ask();
        }
        return value;
    }
    float To(float target, Spring s, float settle = 0.002f) { return To(target, s.response, s.damping, settle); }
    // For a long, slow way, such as a line of text sliding along: it asks for no more than gentle motion does.
    float Drift(float target, float response) { return To(target, response, 1.0f, 0.002f, KeepAnimatingGently); }
    // The same for what goes from one place to another: with less motion it is simply there, also on a spring without a bounce.
    float Travel(float target, Spring s, float settle = 0.002f) {
        if (ReduceMotion() && seen.frame != g_frame.number) *this = target;
        return To(target, s, settle);
    }
    // At an even pace, `sec` seconds from 0 to 1.
    float Ramp(float target, float sec) {
        if (seen.frame == g_frame.number) return value;
        goal = target;
        const float step = seen.Here(away) ? g_frame.dt / sec : kForever;
        value = target > value ? std::min(target, value + step) : std::max(target, value - step);
        if (value != target) KeepAnimating();
        return value;
    }
};

// The level a slider shows. It glides to a new level, also to the spot that was clicked. A drag moves it along with
// the pointer: only what is left of that first glide is on the spring, so it never trails behind.
struct SliderGlide {
    SpringFloat shown;
    SpringFloat behind;      // while dragging: how far it still is from the pointer
    bool dragged = false;
    Presence seen;

    // What a view calls once a frame: Glide() for a level that is set, Ride() for one that moves by itself.
    float Glide(float level, bool dragging, double away = 0.25) {
        if (!seen.Here(away)) Snap(level);
        else if (Step(level, dragging, g_frame.dt)) KeepAnimating();
        return std::clamp(shown.value, 0.0f, 1.0f);
    }
    float Ride(float level, bool jumped, double away = 0.5) {
        if (!seen.Here(away)) Snap(level);
        else if (Follow(level, jumped, g_frame.dt)) KeepAnimating();
        return std::clamp(shown.value, 0.0f, 1.0f);
    }

    void Snap(float level) { shown = level; behind = 0.0f; dragged = false; }
    bool Step(float level, bool dragging, float dt) {
        if (!dragging) {
            if (std::exchange(dragged, false)) shown.velocity = behind.velocity;
            return shown.Step(level, dt, 0.42f);
        }
        return Follow(level, !std::exchange(dragged, true), dt, 0.26f);
    }
    // Stays on a level that moves by itself, like the playback position, and glides when it `jumped`.
    bool Follow(float level, bool jumped, float dt, float response = 0.42f) {
        if (jumped) {
            behind = shown - level;
            behind.velocity = shown.velocity;
        }
        const bool moving = behind.Step(0.0f, dt, response);
        shown = level + behind;
        return moving;
    }
};

// Something that opens while the pointer is on it (the volume slider, the source switcher): 0 closed .. 1 open.
struct HoverReveal {
    static constexpr double kAway = 2.0;   // the island hidden for a moment, or a menu open: carries on
    Animated open{0.0f, kAway};
    double hotAt = -10.0, pointedAt = kForever;

    // `pointed`: the pointer is on what opens it. After `rest` seconds there, it is hot too, so that passing over it opens nothing.
    float Step(bool hot, bool pointed = false, double rest = 0.0) {
        const bool closing = g_frame.now - hotAt < 0.45;
        if (!pointed) pointedAt = kForever;
        else if (pointedAt == kForever) pointedAt = g_frame.now;
        if (pointed && !hot) {
            hot = closing || g_frame.now - pointedAt >= rest;
            if (!hot) DrawAgainAt(pointedAt + rest);
        }
        if (hot) hotAt = g_frame.now;
        const bool wanted = g_frame.now - hotAt < 0.45;   // grace, so a pass over a gap doesn't shut it
        if (wanted && !hot) KeepAnimating();              // keep frames coming to notice the close
        return std::clamp(open.To(wanted ? 1.0f : 0.0f, Springs::kMark), 0.0f, 1.0f);   // no overshoot: cut off at the end it would stop dead
    }
};

// Pointer feedback springs.
namespace PointerMotion {
    constexpr float kPressIn = 0.12f;    // response when pressed: almost instant
    constexpr float kPressOut = 0.30f;   // released: springs back
    constexpr float kPressDamping = Springs::Snappy(kPressOut).damping;
    constexpr float kHover = 0.24f;      // critically damped
    constexpr float kSink = 0.08f;       // how much smaller a control is while pressed

    // How bright a button without a circle is, and under the pointer.
    constexpr float AtRest(float hover) { return 0.60f + 0.25f * hover; }
    inline float Hover(Animated& a, bool on) { return a.To(on ? 1.0f : 0.0f, kHover); }
    inline float Press(Animated& a, bool on) { return a.To(on ? 1.0f : 0.0f, on ? kPressIn : kPressOut, kPressDamping); }
}

// Step response (0 -> 1) of a spring, t seconds after it starts.
// dampingFraction below 1 overshoots. Always there with animations off.
inline float SpringCurve(float t, float response, float dampingFraction) {
    if (ReduceMotion()) return 1.0f;
    if (t <= 0.0f) return 0.0f;
    const float w = kTau / std::max(response, 0.05f);
    const float z = std::min(std::max(dampingFraction, 0.05f), 0.999f);
    const float wd = w * std::sqrt(1.0f - z * z);
    return 1.0f - std::exp(-z * w * t) * (std::cos(wd * t) + z * w / wd * std::sin(wd * t));
}
inline float SpringCurve(float t, Spring s) { return SpringCurve(t, s.response, s.damping); }
