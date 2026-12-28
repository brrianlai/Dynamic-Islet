// The island opens once the pointer has rested there for a moment, and closes once it has been away as long.
class HoverIntent {
   public:
    // `frozen`: a menu is open, so the island stays as it was.
    bool Step(bool pointerOnPill, bool frozen, double now) {
        const bool on = frozen ? meant_ : pointerOnPill;
        if (std::exchange(last_, on) != on) changedAt_ = now;
        if (on != meant_ && now - changedAt_ >= kSeconds) meant_ = on;
        return meant_;
    }
    bool Settling() const { return last_ != meant_; }
    bool Meant() const { return meant_; }

   private:
    static constexpr double kSeconds = 0.18;
    bool last_ = false, meant_ = false;
    double changedAt_ = 0.0;
};

struct ExpansionFacts {
    bool hidden = false;
    bool behind = false;        // a full-screen app, where only an alert shows
    bool alert = false;
    bool pointed = false;       // settled hover, held pointer, or a timed opening
    bool pointing = false;      // raw hover, before it settles
    bool onHover = false;
    bool clicked = false;
    bool shortcut = false;
    bool keyboard = false;      // a form or keyboard navigation holds the hover
    bool pinned = false;
    bool holdClosed = false;
};

struct IslandExpansion {
    bool hover = false;
    bool open = false;
    bool pinned = false;
    bool opening = false;
};

IslandExpansion DecideExpansion(const ExpansionFacts& facts) {
    if (facts.hidden || (facts.behind && !facts.alert)) return {};
    const bool meant = facts.pointed || (facts.pointing && facts.clicked);   // a click needs no rest
    const bool hover = meant || facts.keyboard || facts.shortcut;
    return {.hover = hover,
            .open = !facts.holdClosed && (facts.shortcut || (hover && (facts.onHover || facts.clicked))),
            .pinned = facts.pinned,
            .opening = facts.pointing && facts.onHover && !facts.holdClosed};
}

enum class ExpansionShortcut { Ignore, Open, Close };

ExpansionShortcut DecideExpansionShortcut(bool menu, bool shortcut, bool keyboard, bool blocked) {
    if (menu) return ExpansionShortcut::Ignore;
    if (shortcut || keyboard) return ExpansionShortcut::Close;
    return blocked ? ExpansionShortcut::Ignore : ExpansionShortcut::Open;
}

// The open island can be narrower than the closed pill was, so the pointer could be off the island by opening it, again
// and again. Where the pill was counts until the pointer has left.
class OpenedFrom {
   public:
    // `opens`: the pointer has just come to mean the island. `meant`: it does.
    void Step(bool opens, bool meant, const RECT& pill) {
        if (opens) was_ = pill;
        else if (!meant) was_ = {};
    }
    bool Has(const RECT& pill, POINT at) const { return PtInRect(&pill, at) || PtInRect(&was_, at); }

   private:
    RECT was_ = {};
};

// Music that has been paused for some minutes gives the pill back to the clock, until it plays again. `since`: when its
// source stopped, so one that was passed over for another doesn't start its minutes anew. -1: not known.
class IdleMusic {
   public:
    bool Step(bool available, bool playing, double since, int minutes, double now) {
        if (!available || playing) pausedAt_ = -1.0;
        else if (since >= 0.0) pausedAt_ = since;
        else if (pausedAt_ < 0.0) pausedAt_ = now;
        return now >= DueAt(minutes);
    }
    double DueAt(int minutes) const { return minutes > 0 && pausedAt_ >= 0.0 ? pausedAt_ + minutes * 60.0 : kForever; }

   private:
    double pausedAt_ = -1.0;   // < 0: not paused
};

// When the clock's pill takes over from the music's: only once it is closed and has faded (`faded`), or the cover would
// vanish at once. It then keeps the pill until the island opens or the music is on again. `covered`: an alert is up, so
// the change can't be seen, and there is nothing to open.
bool ClockTakesOver(bool idle, bool open, float height, float faded, bool has, bool covered) {
    return idle && (covered || (!open && (has || (height <= IdleStripLayout::kHeight + 3.0f && faded >= 1.0f))));
}

// An alert goes while the pointer is on it. The pointer was there for the alert, so the island stays closed until it
// has left, unless it was open before.
class StayClosed {
   public:
    // `held`: it is to stay closed already. `alert`: one is up. `meant`: the pointer means the island.
    bool Step(bool held, bool alert, bool meant, bool open) {
        const bool gone = std::exchange(alert_, alert) && !alert;
        const bool stays = meant && (held || (gone && !wasOpen_));
        if (!alert) wasOpen_ = open || (meant && !stays);
        return stays;
    }

    // It didn't go by itself: it made way for the opening island.
    void MadeWay() { alert_ = false; }
    // What comes now has waited for the island to close: pointing at it leads back there.
    void ComesAfterOpen() { wasOpen_ = true; }

   private:
    bool alert_ = false, wasOpen_ = false;
};
