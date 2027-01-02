// When the loop has something to do, and when it draws.

// Things to look at again later, by number. Times are NowSeconds(); one that passed while the PC slept is due at once.
template <size_t kCount>
class Deadlines {
   public:
	Deadlines() { when_.fill(kForever); }
	void At(int id, double when) { when_[id] = when; }
	void Clear(int id) { when_[id] = kForever; }
	double Next() const { return *std::ranges::min_element(when_); }
	// True once: the caller sets the next time.
	bool Due(int id, double now) {
		if (now < when_[id]) return false;
		Clear(id);
		return true;
	}

   private:
	std::array<double, kCount> when_;
};

struct Pace {
	bool draw = false;
	double waitSec = 0.0;   // until the next frame, or the next deadline when there is nothing to draw
	bool boost = false;     // ask Windows to compose at the monitor's full rate
};

// `changed`: something is different from the last frame. `motion`: what is still moving.
Pace DecidePace(bool changed, Motion motion, double nextDeadline, int monitorHz, int cap, double now) {
	if (!changed && motion == Motion::None && now < nextDeadline) return {false, nextDeadline - now, false};
	const int most = cap > 0 ? std::min(monitorHz, cap) : monitorHz;
	// Gentle motion: every 2nd refresh at 120-179 Hz, every 4th at 240, so about 60 a second or more. Slow: about 40 a
	// second.
	const int skip = changed || motion == Motion::Full ? 1 : motion == Motion::Gentle ? std::max(1, (most + 1) / 60)   // + 1: 119.88 Hz reads as 119
																					 : std::max(1, (most + 20) / 40);
	// Matching the monitor, showing the frame waits for the next refresh by itself.
	if (cap == 0 && skip == 1) return {true, 0.0, true};
	return {true, 1.0 / std::clamp(static_cast<double>(most) / skip, 30.0, 1000.0), skip == 1};
}

// How long the loop may go without looking where the pointer is, in ms: no longer than a fast hand takes to bring it to the
// pill, so that the island never notices later. `closeBy`: it is on the pill or was a moment ago.
double PointerWaitMs(const RECT& pill, POINT pointer, bool closeBy, bool moved, float scale) {
	constexpr double kOften = 16.0, kResting = 33.0, kMost = 100.0;
	constexpr double kFastest = 12.0;   // px a ms, at 100%
	if (closeBy) return kOften;
	const double x = std::max({pill.left - pointer.x, pointer.x - pill.right, 0L}), y = std::max({pill.top - pointer.y, pointer.y - pill.bottom, 0L});
	return std::clamp(std::hypot(x, y) / (kFastest * scale), moved ? kOften : kResting, kMost);
}

// Seconds until a clock shows something else.
double ToNextTick(const SYSTEMTIME& t, bool showsSeconds) {
	return (showsSeconds ? 0.0 : 59.0 - t.wSecond) + (1000 - t.wMilliseconds) / 1000.0 + 0.002;   // just past it
}
