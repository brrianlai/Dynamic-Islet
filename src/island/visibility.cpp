// How the island is while nobody uses the mouse or keyboard.
enum class UserIdle { No, Dimmed, Hidden };

// `seconds`: since the last input. The other two are the settings, 0 for never. Due at the same time, hiding wins.
UserIdle IdleAfter(double seconds, int dimSec, int hideSec) {
	if (hideSec > 0 && seconds >= hideSec) return UserIdle::Hidden;
	return dimSec > 0 && seconds >= dimSec ? UserIdle::Dimmed : UserIdle::No;
}

// The app in front, and whether the island makes way for it.
struct FrontFacts {
	bool covers = false;     // it covers the whole screen that the island is on
	bool listed = false;     // it is one of the apps to hide for, whatever its size: alerts stay away as well
	bool autoHide = false;   // the setting for those that cover the screen
	bool MakesWay() const { return listed || (covers && autoHide); }
	// Do Not Disturb that comes on now is no news: Windows turns it on for an app that covers the screen.
	bool HushesDoNotDisturb() const { return covers || listed; }
	bool operator==(const FrontFacts&) const = default;
};
// Whether the island shows: over the app in front, and while nobody is there.
struct ScreenFacts {
	FrontFacts front;
	bool revealed = false;     // brought up with the hotkey
	bool pinned = false;
	bool screenOff = false;    // the loop sleeps then, whatever else is true
	bool alert = false;
	bool newTrack = false;     // only a song that changed: not worth interrupting for
	bool byHand = false;       // with the shortcut or the menu: alerts wait as well
	bool idle = false;         // nobody has been there for so long that it hides
	bool covered = false;      // any alert is up, also one that doesn't show over the app in front
};
enum class Showing { Yes, Suppressed };
enum class Away { No, ByHand, FullScreen, Idle };

// It isn't over the app in front, though an alert may still come up there.
bool BehindFront(const ScreenFacts& f) { return f.front.MakesWay() && !f.revealed && !f.pinned; }
// Nor with the screen off.
bool OutOfSight(const ScreenFacts& f) { return f.screenOff || BehindFront(f); }
bool IdleKeepsAway(const ScreenFacts& facts) { return facts.idle && !facts.covered; }

Showing DecideShowing(const ScreenFacts& f) {
	if (f.byHand || IdleKeepsAway(f)) return Showing::Suppressed;
	if (!BehindFront(f)) return Showing::Yes;
	return f.alert && !f.front.listed && !f.newTrack ? Showing::Yes : Showing::Suppressed;
}

// While parked, check whether an alert or the user's return can bring the window back.
Away AwayAfterWake(Away before, const ScreenFacts& facts) {
	if (facts.byHand) return Away::ByHand;
	if (IdleKeepsAway(facts)) return Away::Idle;
	if (before != Away::ByHand && DecideShowing(facts) == Showing::Suppressed) return Away::FullScreen;
	return Away::No;
}

// The visible window shrinks before it parks. While alerts wait for it to have closed, it isn't away yet: parked, nothing
// would let them up.
Away AwayAfterShrink(const ScreenFacts& facts, bool open, bool gone, bool held) {
	if (!gone || open || DecideShowing(facts) == Showing::Yes) return Away::No;
	if (facts.byHand) return Away::ByHand;
	if (held) return Away::No;
	return facts.idle ? Away::Idle : Away::FullScreen;
}
