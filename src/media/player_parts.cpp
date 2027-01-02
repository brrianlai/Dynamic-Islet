// What the parts of the player card share.
namespace Media {

constexpr float kButtonsGone = 0.40f;   // how far the volume slider has opened when the buttons it replaces are gone
constexpr float kBarGap = 8.0f;         // from the timeline or the slider to the figures beside it
constexpr float kQuieter = 0.92f;       // the artist and the times, beside the title

// While the volume slider is open, the rest of its row fades and drifts right.
struct MakesWay {
	float away, push;
	explicit MakesWay(float volumeOpen) : away(SmoothStep01(volumeOpen / kButtonsGone)), push(ReduceMotion() ? 0.0f : 18.0f * away) {}
};

bool KeysOn(const Spot& spot) { return g_store.keys.browsing && g_store.keys.on == spot; }

}
