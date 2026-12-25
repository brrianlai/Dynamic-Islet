// A song change, shared by every surface that animates one: when it happened, which way
// it went, and what was playing before.
struct SongSwap {
    std::wstring key, title, artist;          // what is playing now
    std::wstring source;                      // and from which app
    std::wstring prevTitle, prevArtist;       // what was playing before the change
    double at = -10.0;
    int dir = 1;                              // +1 forward / natural advance, -1 skipped back
};

// The way from the collapsed pill to a place in the open island, for what is in both: the cover, the song's title, a
// running time. 0 = on the pill, 1 = in its place, and a little past that as it lands. Opening, it flies on a spring like
// the island's own, so they land together. Closing, it follows the height exactly.
struct Journey {
    static constexpr float kEndHeight = 120.0f;   // from there on the open island's content is opaque
    SpringFloat at;
    Presence seen;
    bool grown = false;   // the island is past kEndHeight, though `at` may still be landing
    // `flies`: false if it has nowhere to go just now.
    float To(float height, bool flies) {
        const float raw = std::clamp((height - kPillHeight) / (kEndHeight - kPillHeight), 0.0f, 1.0f), here = SmoothStep01(raw);
        grown = raw >= 1.0f;
        if (!seen.Here() || !flies || ReduceMotion() || (!grown && at.value >= here)) at = here;
        else if (at.Step(here, g_frame.dt, Springs::kFly.response, Springs::kFly.damping)) KeepAnimating();
        return at;
    }
};

// What is on the island while all of it goes away, or comes back. It leaves with the island instead of being cut off by it: it keeps
// the size it was laid out for, shrinks a touch, and has faded by the time the island is half as large. Coming back, it is the reverse.
class Vanish {
   public:
    // `pill`: its size now. `rest`: that of what it shows. `there`: it was on screen in the last frame.
    void Step(D2D1_SIZE_F pill, D2D1_SIZE_F rest, bool hiding, bool there) {
        const bool turned = std::exchange(hiding_, hiding) != hiding;
        if (hiding) {
            if (turned) held_ = laid_;
            seen_ = std::min(seen_.value, Room(pill));   // what comes up behind an alert that leaves stays away
        } else {
            if (turned || !there) held_ = rest;
            else if (held_ && !Same(*held_, rest, 0.0f)) held_.reset();   // it opens, say
            const float room = Room(pill);
            if (room >= 1.0f && (turned || !there)) held_.reset();   // nothing to come back from
            if (there) seen_.Ramp(std::max(seen_.value, room), Fades::kGone.sec);
            else seen_ = room;
            if (held_ && seen_ >= 1.0f && Same(*held_, pill, 0.5f)) held_.reset();
        }
        laid_ = held_.value_or(pill);
    }
    // Something else has taken its place.
    void Reset() {
        held_.reset();
        seen_ = 1.0f;
        hiding_ = false;
    }
    bool Whole() const { return !held_ && seen_ >= 1.0f; }
    bool Held() const { return held_.has_value(); }
    D2D1_SIZE_F Laid() const { return laid_; }   // the size to lay it out for
    float Alpha() const { return SmoothStep01(seen_); }
    float Zoom() const { return std::lerp(kSmallest, 1.0f, Alpha()); }

   private:
    static constexpr float kGoneBy = 0.5f, kSmallest = 0.90f;
    static bool Same(D2D1_SIZE_F a, D2D1_SIZE_F b, float by) { return std::fabs(a.width - b.width) <= by && std::fabs(a.height - b.height) <= by; }
    // How much the pill has room for, 0..1.
    float Room(D2D1_SIZE_F pill) const {
        if (!held_) return 1.0f;
        const float part = std::min(pill.width / std::max(1.0f, held_->width), pill.height / std::max(1.0f, held_->height));
        return std::clamp((part - kGoneBy) / (1.0f - kGoneBy), 0.0f, 1.0f);
    }
    std::optional<D2D1_SIZE_F> held_;
    D2D1_SIZE_F laid_{};
    Animated seen_{1.0f, kForever};   // at an even pace
    bool hiding_ = false;
};

// The title between the pill and the player. `by` is how much of it makes the trip, 0..1: it doesn't when the pill shows
// something else.
struct TitleTrip {
    float by = 0.0f, at = 1.0f;                                  // `at` as in Journey
    float left = 0.0f, right = 0.0f, top = 0.0f, opacity = 1.0f;   // its place on the pill
    float length = 0.0f;                                         // at the pill's size
};

// What the island's content pass has worked out for the player card this frame.
struct PlayerFrame {
    float artMorph = 0.0f;          // 0 collapsed pill .. 1 in its place in the player; a little past it as it lands
    bool drawsCover = false;        // the player draws the cover, rather than the pass that both sizes share
    float lyricsPaneMix = 0.0f;      // 0 player .. 1 lyrics pane
    D2D1_RECT_F expandedArtRect{};  // where the cover sits in the card this frame
    float expandedArtRadius = 0.0f;
    TitleTrip title;
};
