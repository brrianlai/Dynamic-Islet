// How the island is while nobody uses the mouse or keyboard.
enum class UserIdle { No, Dimmed, Hidden };

// `seconds`: since the last input. The other two are the settings, 0 for never. Due at the same time, hiding wins.
UserIdle IdleAfter(double seconds, int dimSec, int hideSec) {
    if (hideSec > 0 && seconds >= hideSec) return UserIdle::Hidden;
    return dimSec > 0 && seconds >= dimSec ? UserIdle::Dimmed : UserIdle::No;
}

// Whether the island shows: over a full-screen app, or one from the list of apps it hides for, and while nobody is there.
struct ScreenFacts {
    bool fullscreen = false;   // one of those is in front
    bool appHidden = false;    // it is on the list, so alerts stay away as well
    bool revealed = false;     // brought up with the hotkey
    bool pinned = false;
    bool alert = false;
    bool newTrack = false;     // only a song that changed: not worth interrupting for
    bool byHand = false;       // hidden with the shortcut or the menu: alerts wait as well
    bool idle = false;         // nobody has been there for so long that it hides
    bool covered = false;      // any alert is up, also one that doesn't show over a full-screen app
};
enum class Showing { Yes, Suppressed };

Showing DecideShowing(const ScreenFacts& f) {
    if (f.byHand) return Showing::Suppressed;
    if (f.idle && !f.covered) return Showing::Suppressed;
    if (!f.fullscreen || f.revealed || f.pinned) return Showing::Yes;
    return f.alert && !f.appHidden && !f.newTrack ? Showing::Yes : Showing::Suppressed;
}
