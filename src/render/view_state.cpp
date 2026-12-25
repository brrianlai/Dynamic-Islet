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
