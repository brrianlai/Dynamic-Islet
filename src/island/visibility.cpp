// Whether the island shows over a full-screen app, or one from the list of apps it hides for.
struct ScreenFacts {
    bool fullscreen = false;   // one of those is in front
    bool appHidden = false;    // it is on the list, so alerts stay away as well
    bool revealed = false;     // brought up with the hotkey
    bool pinned = false;
    bool alert = false;
    bool newTrack = false;     // only a song that changed: not worth interrupting for
};
enum class Showing { Yes, Suppressed };

Showing DecideShowing(const ScreenFacts& f) {
    if (!f.fullscreen || f.revealed || f.pinned) return Showing::Yes;
    return f.alert && !f.appHidden && !f.newTrack ? Showing::Yes : Showing::Suppressed;
}
