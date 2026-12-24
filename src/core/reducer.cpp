// Events and reducer
//
// Everything the workers find out (media, weather, lyrics, notifications, alerts) reaches the
// island as one of these events, and so do clicks. Apply() is the only code that changes the state, and it runs
// only on the window thread. It is pure: times come in as arguments and it calls nothing in
// Windows, so tests/reducer_test.cpp runs it as it is.

// One variant with the kinds of all the others.
template <typename... Variants>
struct Join;
template <typename... A>
struct Join<std::variant<A...>> { using Type = std::variant<A...>; };
template <typename... A, typename... B, typename... Rest>
struct Join<std::variant<A...>, std::variant<B...>, Rest...> : Join<std::variant<A..., B...>, Rest...> {};

using StateEvent = Join<AudioEvent, Alerts::Event, Devices::Event, Lyrics::Event, Media::Event, System::Event, Tools::Event, Weather::Event>::Type;

// What has to happen outside the state because of an event. RunEffect() (effects.cpp) does it.
using Effect = std::variant<SetVolume, SetMute, SetMicMute, Devices::SetRadio, Devices::SetBrightness, Devices::SetSoundDevice, Media::Transport, Media::SetShuffle,
                            Media::SetRepeat, Media::SeekTo, Tools::Ring, Tools::Hush, Tools::SaveReminders>;

enum class Wake : uint8_t { None, Quiet, Pop };   // bring the island up, without or with the arrival pop
struct Outcome {
    bool changed = false;    // publish the state and draw
    Wake wake = Wake::None;
    bool newTrack = false;   // a new song started by itself (not a source the user picked)
    std::vector<Effect> effects;
};

namespace Reducer {

// Clicks that wait for an answer. A part lists its own: `waits(part, each)` calls each(pending, patience) for all of them.
//
// One that was never answered is taken back, and a change made elsewhere that was held back meanwhile shows now. True when
// that looks different.
template <class T, class Waits>
bool ExpireWaits(Part<T>& part, const Waits& waits, double now) {
    bool over = false, changed = false;
    waits(*part, [&](const auto& asked, double patience) { over |= asked.Over(now, patience); });
    if (over) waits(part.Edit(), [&](auto& asked, double patience) { if (asked.Over(now, patience)) changed |= asked.GiveUp(); });
    return changed;
}
// When the first of them is over.
template <class T, class Waits>
double NextWait(const Part<T>& part, const Waits& waits) {
    double next = kForever;
    waits(*part, [&](const auto& asked, double patience) { next = std::min(next, asked.Until(patience)); });
    return next;
}

bool ExpireAudio(AppState& app, double now);   // audio/events.cpp
bool ExpireAlerts(AppState& app, double now);  // alerts/events.cpp
bool ExpireMedia(AppState& app, double now);   // media/events.cpp
double NextAudioExpiry(const AppState& app);   // the same files
double NextAlertExpiry(const AppState& app);
double NextMediaExpiry(const AppState& app);

// What changes just because time passes. True when something did.
bool Expire(AppState& app, double now) {
    const bool alerts = ExpireAlerts(app, now), audio = ExpireAudio(app, now), media = ExpireMedia(app, now);
    return alerts || audio || media;
}
// When it will next do something: right after that time. Nothing else has to look at the clock for it.
double NextExpiry(const AppState& app) { return std::min({NextAlertExpiry(app), NextAudioExpiry(app), NextMediaExpiry(app)}); }

}  // namespace Reducer
