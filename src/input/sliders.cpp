// Which control is a slider, for the pointer, the wheel, and the keys.
enum class Slider { None, Volume, Brightness };
// The player's volume and the two among the toggles.
Slider SliderOf(HitKind kind, int index) {
    if (kind == HitKind::Volume) return index == 0 ? Slider::Volume : Slider::None;   // the other one is the room beside it
    if (kind != HitKind::Toggle) return Slider::None;
    return index == Devices::ToggleHit::kVolume ? Slider::Volume : index == Devices::ToggleHit::kBrightness ? Slider::Brightness : Slider::None;
}
// The player's, which its volume comes out of.
bool IsSpeaker(HitKind kind, int index) { return kind == HitKind::Transport && index == kSpeaker; }
