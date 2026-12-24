// State store
//
// Any thread posts events; the window thread applies them (reducer.cpp) and publishes an immutable
// copy. A reader holds one copy for as long as it needs it, so it never sees half a change and
// never makes a worker wait.
constexpr UINT WM_APP_STATE_EVENTS = WM_APP + 0x449;   // events are waiting

namespace StateStore {
std::mutex eventMutex;                 // leaf lock
std::vector<StateEvent> events;
std::mutex publishedMutex;             // leaf lock, covers the pointer only
std::shared_ptr<const AppState> published = std::make_shared<AppState>();
AppState app;                          // window thread only
}  // namespace StateStore

std::shared_ptr<const AppState> CurrentState() {
    std::lock_guard lock(StateStore::publishedMutex);
    return StateStore::published;
}

// Any thread. Applied in the order posted, before the next frame.
void PostEvent(StateEvent event) {
    bool first = false;
    {
        std::lock_guard lock(StateStore::eventMutex);
        first = StateStore::events.empty();
        StateStore::events.push_back(std::move(event));
    }
    // One message wakes the window thread for the whole batch. Before the window exists there is
    // nobody to wake: its loop looks here on its first pass.
    if (HWND hwnd = first ? g_hwnd : nullptr) PostMessageW(hwnd, WM_APP_STATE_EVENTS, 0, 0);
}

// pop = false wakes the island without the arrival pop (Caps Lock turning off).
void TriggerNudge(bool pop = true) {
    // If we're parked (hidden over a full-screen app), any real event must wake us regardless
    // of the normal throttle, or it'd never be seen until the next hook/
    // hotkey/fullscreen-recheck wake.
    const bool wasParked = std::exchange(g_store.view.autoHiddenParked, false);
    const double now = NowSeconds();
    const double previous = g_store.view.lastNudgeTime;
    if (!wasParked && now - previous < 0.45) {
        return;
    }
    g_store.view.lastNudgeTime = now;
    HWND hwnd = g_hwnd;
    if (hwnd) {
        PostMessageW(hwnd, WM_APP_NEW_EVENT, pop ? 0 : 1, 0);
    }
}

void ShowPlayerTab();                   // tabs.cpp
void RunEffect(const Effect& effect);   // effects.cpp

void PublishState() {
    auto next = std::make_shared<const AppState>(StateStore::app);
    StateStore::app.Seal();
    {
        std::lock_guard lock(StateStore::publishedMutex);
        StateStore::published.swap(next);
    }
    RequestFrame();
}

// Applies events in order, takes down expired alerts, publishes the result if anything changed, and then does what the
// events asked for outside the state.
void ApplyAll(std::vector<StateEvent> batch) {
    const double now = NowSeconds();
    const bool hadMedia = StateStore::app.media->available;
    Outcome total;
    for (StateEvent& event : batch) {
        Outcome out = std::visit([&](auto& e) { return Reducer::Apply(StateStore::app, std::move(e), now); }, event);
        total.changed |= out.changed;
        total.newTrack |= out.newTrack;
        total.wake = std::max(total.wake, out.wake);
        std::move(out.effects.begin(), out.effects.end(), std::back_inserter(total.effects));
    }
    total.changed |= Reducer::Expire(StateStore::app, now);
    if (total.changed) PublishState();
    for (const Effect& effect : total.effects) RunEffect(effect);

    if (total.newTrack) {
        const auto settings = CurrentSettings();
        // Music starting from nothing, or a song the island opens by itself to show, brings the player up. Otherwise
        // the island stays on the tab it was left on.
        if (!g_store.view.pinnedExpanded.load() && (!hadMedia || settings->mediaAutoExpand)) ShowPlayerTab();
        if (settings->mediaAutoExpand) total.wake = Wake::Pop;
    }
    if (total.wake != Wake::None) TriggerNudge(total.wake == Wake::Pop);
}

std::vector<StateEvent> TakePosted() {
    std::lock_guard lock(StateStore::eventMutex);
    return std::exchange(StateStore::events, {});
}

// Window thread: applies what has been posted. Runs before each frame, and from the window procedure while a menu holds
// the loop up.
void ApplyEvents() { ApplyAll(TakePosted()); }

// Window thread: applies an event at once, after what was posted before it, so the next frame already shows the answer
// to a click.
void Send(StateEvent event) {
    std::vector<StateEvent> batch = TakePosted();
    batch.push_back(std::move(event));
    ApplyAll(std::move(batch));
}
