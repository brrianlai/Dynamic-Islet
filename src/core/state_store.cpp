// State store
//
// Any thread posts events; the window thread applies them (reducer.cpp) and publishes an immutable copy. Readers hold
// on to a copy, so they never see half a change and never make a worker wait.

namespace StateStore {
std::mutex eventMutex;                 // leaf lock
std::vector<StateEvent> events;
std::mutex publishedMutex;             // leaf lock, covers the pointer only
std::shared_ptr<const AppState> published = std::make_shared<AppState>();
AppState app;                          // window thread only
// Borrow only until the next event. Workers must retain a published snapshot instead.
const AppState& OnWindowThread() { return app; }
}

std::shared_ptr<const AppState> CurrentState() {
    std::lock_guard lock(StateStore::publishedMutex);
    return StateStore::published;
}

// Any thread. Applied in the order posted, before the next frame.
void PostEvent(StateEvent event) {
	bool first = false;
	{
		std::lock_guard lock(StateStore::eventMutex);
		if (Tasks::Stopping()) return;
		first = StateStore::events.empty();
		StateStore::events.push_back(std::move(event));
	}
    // One message wakes the window thread for the whole batch. Before the window exists, its loop looks here on its
    // first pass.
    if (HWND hwnd = first ? g_hwnd.load() : nullptr) PostMessageW(hwnd, WM_APP_STATE_EVENTS, 0, 0);
}

// pop = false: without the pop (Caps Lock turning off).
void TriggerNudge(bool pop = true) {
    // Parked over a full-screen app, any event must wake it, or it wouldn't be seen until the next hook, hotkey, or
    // check.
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

// Applies events in order, takes down expired alerts, publishes the result if anything changed, and then runs the
// effects.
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
        // New music brings the player up. Otherwise, the island stays on its last tab.
        if (!g_store.view.pinnedExpanded.load() && (!hadMedia || settings->mediaAutoExpand)) ShowPlayerTab();
        if (settings->mediaAutoExpand) total.wake = Wake::Pop;
    }
    if (total.wake != Wake::None) TriggerNudge(total.wake == Wake::Pop);
}

std::vector<StateEvent> TakePosted() {
    std::lock_guard lock(StateStore::eventMutex);
    return std::exchange(StateStore::events, {});
}

// Window thread: before each frame, and from the window procedure while a menu holds the loop up.
void ApplyEvents() { ApplyAll(TakePosted()); }

// Window thread: applies an event at once, after what was posted before it, so the next frame already shows a click's
// result.
void Send(StateEvent event) {
    std::vector<StateEvent> batch = TakePosted();
    batch.push_back(std::move(event));
    ApplyAll(std::move(batch));
}
