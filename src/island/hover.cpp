// Whether the pointer means it: the island opens once it has rested there for a moment, and closes once it has been away
// as long, so sweeping along the edge of the screen neither opens nor shuts it.
class HoverIntent {
   public:
    // `frozen`: a menu is open, so the island stays as it was wherever the pointer goes.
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

// Open, the island can be narrower than the closed pill was: with a lot beside the clock, or a timer beside the pill. A pointer
// that came to the end of that would be off the island by opening it, which would close and open it again and again. So where
// the pill was still counts, until the pointer has left.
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

// Music that has been paused for some minutes gives the pill back to the clock, until it plays again.
class IdleMusic {
   public:
    bool Step(bool available, bool playing, int minutes, double now) {
        if (!available || playing) pausedAt_ = -1.0;
        else if (pausedAt_ < 0.0) pausedAt_ = now;
        return now >= DueAt(minutes);
    }
    double DueAt(int minutes) const { return minutes > 0 && pausedAt_ >= 0.0 ? pausedAt_ + minutes * 60.0 : kForever; }

   private:
    double pausedAt_ = -1.0;   // < 0: it isn't
};

// When the clock's own pill takes over from the music's: once that is closed, as small as the clock and looks like it.
// `faded`: how far the music has gone from it. Any sooner and the cover would be gone from one picture to the next.
// It then keeps the pill until the island opens or the music is on again: an alert is taller too, and would bring the player
// back beside it, as another clock. `covered`: an alert is up, so there is nothing to see of the change.
bool ClockTakesOver(bool idle, bool open, float height, float faded, bool has, bool covered) {
    return idle && !open && (has || covered || (height <= IdleStripLayout::kHeight + 3.0f && faded >= 1.0f));
}

// An alert goes while the pointer is on it, by itself or because it was answered. The pointer was there for the alert and not
// for the island, so that stays closed until the pointer has left, unless it was open before the alert came.
class StayClosed {
   public:
    // `held`: it is to stay closed already. `alert`: one is up. `meant`: the pointer means the island. `open`: it is open.
    bool Step(bool held, bool alert, bool meant, bool open) {
        const bool gone = std::exchange(alert_, alert) && !alert;
        const bool stays = meant && (held || (gone && !wasOpen_));
        if (!alert) wasOpen_ = open || (meant && !stays);
        return stays;
    }

    // The alert didn't go by itself: it made way for the island, which opens.
    void MadeWay() { alert_ = false; }
    // What comes now has waited for the island to close: pointing at it leads back there.
    void ComesAfterOpen() { wasOpen_ = true; }

   private:
    bool alert_ = false, wasOpen_ = false;
};
