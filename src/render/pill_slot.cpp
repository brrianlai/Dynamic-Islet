// A place on the closed pill for something that comes and goes: the date, the weather, the rain, the battery, or the clock beside the
// music. The pill makes room first, and only then does it fade in: all of it at once, and not in the instant that the end of the pill
// passes it. Leaving, it fades in full, and halfway through that the pill closes over it.
struct PillSlot {
    static constexpr float kHoldsSec = 0.11f;   // before the pill closes: half of Fades::kIn
    Animated room, seen;   // `seen` is at an even pace, and `shown` is what comes of it
    float shown = 0.0f;
    bool wanted = false;
    bool here = false;   // it has come

    float Room(bool wants) {   // 0..1
        wanted = wants;
        if (wants) hold_ = 0.0f, hold_.seen.Here();   // there as of this frame, however long the pill rests now
        // Without motion, the pill is small from one frame to the next, so it waits for all of the fade.
        open_ = wants || hold_.Ramp(1.0f, ReduceMotion() ? Fades::kIn.sec : kHoldsSec) < 1.0f;
        if (ReduceMotion()) room = open_ ? 1.0f : 0.0f;
        // On the springs that the pill itself grows and shrinks on, so they move as one.
        const float much = std::max(0.0f, open_ ? room.To(1.0f, Springs::kGrow, 0.0005f) : room.To(0.0f, Springs::kShrink, 0.0005f));
        return !open_ && much <= 0.0f ? Gone() : much;   // also when nobody saw it go
    }
    // How much the pill is to be sized for: all of it or nothing, as it moves along with the room.
    float Takes() const { return open_ ? 1.0f : 0.0f; }
    float Gone() {
        wanted = open_ = here = false;
        room = seen = 0.0f;
        hold_ = 1.0f;
        return shown = 0.0f;
    }
    // `fits`: how far the pill has room for it, 0..1, and so how far it may come. Once it has come, it stays, also while the pill is
    // behind a text that got longer. It never goes faster than it fades, also when it is called back or sent off on its way.
    float Seen(float fits, float comesSec = Fades::kSlowIn.sec) {
        const float goal = !wanted ? 0.0f : here ? 1.0f : Unsmoothed(fits);
        shown = SmoothStep01(seen.Ramp(goal, goal > seen.value ? comesSec : Fades::kIn.sec));
        here = wanted && (here || seen.value >= 1.0f);
        return shown;
    }

   private:
    static float Unsmoothed(float x) { return 0.5f - std::sin(std::asin(1.0f - 2.0f * std::clamp(x, 0.0f, 1.0f)) / 3.0f); }   // SmoothStep01, backward
    Animated hold_ = 1.0f;
    bool open_ = false;
};
