// How the island is while nobody uses the mouse or keyboard.
enum class UserIdle { No, Dimmed, Hidden };

// `seconds`: since the last input. The other two are the settings, 0 for never. Due at the same time, hiding wins.
UserIdle IdleAfter(double seconds, int dimSec, int hideSec) {
    if (hideSec > 0 && seconds >= hideSec) return UserIdle::Hidden;
    return dimSec > 0 && seconds >= dimSec ? UserIdle::Dimmed : UserIdle::No;
}

// Whether the island shows: over a full-screen app or a hidden one, and while nobody is there.
struct ScreenFacts {
    bool fullscreen = false;   // one is in front
    bool appHidden = false;    // on the list, so alerts stay away as well
    bool revealed = false;     // brought up with the hotkey
    bool pinned = false;
    bool alert = false;
    bool newTrack = false;     // only a song that changed: not worth interrupting for
    bool byHand = false;       // with the shortcut or the menu: alerts wait as well
    bool idle = false;         // nobody has been there for so long that it hides
    bool covered = false;      // any alert is up, also one that doesn't show over a full-screen app
};
enum class Showing { Yes, Suppressed };
enum class Away { No, ByHand, FullScreen, Idle };

bool IdleKeepsAway(const ScreenFacts& facts) { return facts.idle && !facts.covered; }

Showing DecideShowing(const ScreenFacts& f) {
    if (f.byHand || IdleKeepsAway(f)) return Showing::Suppressed;
    if (!f.fullscreen || f.revealed || f.pinned) return Showing::Yes;
    return f.alert && !f.appHidden && !f.newTrack ? Showing::Yes : Showing::Suppressed;
}

// While parked, check whether an alert or the user's return can bring the window back.
Away AwayAfterWake(Away before, const ScreenFacts& facts) {
    if (facts.byHand) return Away::ByHand;
    if (IdleKeepsAway(facts)) return Away::Idle;
    if (before != Away::ByHand && DecideShowing(facts) == Showing::Suppressed) return Away::FullScreen;
    return Away::No;
}

// The visible window shrinks before it parks. An alert that waited for it to close gets its turn first.
Away AwayAfterShrink(const ScreenFacts& facts, bool open, bool gone, bool heldAlert) {
    if (!gone || open || DecideShowing(facts) == Showing::Yes) return Away::No;
    if (facts.byHand) return Away::ByHand;
    if (!facts.idle) return Away::FullScreen;
    return heldAlert ? Away::No : Away::Idle;
}
