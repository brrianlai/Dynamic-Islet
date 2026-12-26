// Dashboard tabs
//
// One list, in the user's order, says which tabs exist right now. The renderer, the
// wheel handler and the hit tests all read it, so they can never disagree.

constexpr const wchar_t* kLastTabKey = L"LastTab";   // kept for the next start

// "clock, media, weather" -> those first, then every tab left out, in the usual order.
std::array<int, kTabCount> ParseTabOrder(std::wstring_view text) {
    std::array<int, kTabCount> order{};
    std::array<bool, kTabCount> used{};
    size_t n = 0;
    for (const std::wstring& word : WordsIn(text)) {
        for (int t = 0; t < kTabCount; ++t) {
            const TabProvider* tab = TabProviders()[t];
            if (!used[t] && tab && word == tab->name) { used[t] = true; order[n++] = t; }
        }
    }
    for (int t = 0; t < kTabCount; ++t) if (!used[t]) order[n++] = t;
    return order;
}

bool TabEnabled(const Settings& settings, Tab tab) {
    const TabProvider* provider = ProviderFor(tab);
    return provider && provider->Enabled(settings);
}

std::vector<Tab> TabList(const Settings& settings) {
    std::vector<Tab> tabs;
    tabs.reserve(kTabCount);
    for (int t : settings.tabOrder) {
        if (TabEnabled(settings, static_cast<Tab>(t))) tabs.push_back(static_cast<Tab>(t));
    }
    return tabs;
}

int ActiveTabCount(const Settings& settings) { return static_cast<int>(TabList(settings).size()); }

// Where `tab` sits in the current list, or -1 when it isn't there.
int FindTab(const std::vector<Tab>& tabs, Tab tab) {
    const auto it = std::find(tabs.begin(), tabs.end(), tab);
    return it == tabs.end() ? -1 : static_cast<int>(it - tabs.begin());
}
// The tab that is open. One that has gone (the player, once the music app closes) gives way to the clock.
Tab CurrentTab(const Settings& settings) {
    const Tab tab = static_cast<Tab>(g_store.tabs.current.Value());
    return TabEnabled(settings, tab) ? tab : Tab::Clock;
}
int CurrentTabIndex(const Settings& settings) { return std::max(0, FindTab(TabList(settings), CurrentTab(settings))); }

// The user went to `tab`: that is the one to remember.
void GoToTab(Tab tab) {
    g_store.tabs.visitedFrom = -1;
    g_store.tabs.playerSetAside = false;
    g_store.tabs.playerChosen = tab == Tab::Media && Media::g_ui.idle;
    g_store.tabs.current = static_cast<int>(tab);
}
// Opens the island there, from a menu. The pointer is still where the menu was, so it gets a moment to come over.
void OpenOnTab(Tab tab) {
    GoToTab(tab);
    g_store.view.clickExpanded = true;
    g_store.view.openUntil = NowSeconds() + 5.0;
}
// The island goes there by itself. While it is open, it stays on what is being looked at, or typed into, and opens on the
// player the next time.
void ShowPlayerTab() {
    if (g_store.view.open) {
        g_store.tabs.playerSetAside = true;
        return;
    }
    GoToTab(Tab::Media);
    g_store.tabs.playerChosen = false;
}
// Opens on `tab` this once; closing the island brings back the tab from before.
void VisitTab(Tab tab) {
    const int from = g_store.tabs.current;
    if (from == static_cast<int>(tab)) return;
    if (g_store.tabs.visitedFrom < 0) g_store.tabs.visitedFrom = from;
    g_store.tabs.usedThere = false;
    g_store.tabs.current = static_cast<int>(tab);
}
// The island is open: it starts forgetting only once it has closed.
void NoteIslandOpen() {
    // Opened on the clock for want of a player, that is what the user looks at: one that comes now has to wait.
    if (g_store.tabs.closedAt >= 0.0 && g_store.tabs.current == static_cast<int>(Tab::Media) && !g_store.tabs.mediaViewActive) {
        g_store.tabs.current = static_cast<int>(Tab::Clock);
        g_store.tabs.playerSetAside = true;
    }
    g_store.tabs.closedAt = -1.0;
    g_store.tabs.forgotten = false;
}
// While the island is closed: picks the tab it will open on. That is the last one used, until it has been closed for
// Tabs.Remember minutes; then the player, which gives way to the clock when there is no music or it has
// been paused for a while, unless the user went to it since. True when the last tab has just been forgotten.
bool SettleClosedTab(const Settings& settings, double now) {
    auto& t = g_store.tabs;
    if (t.visitedFrom >= 0) t.current = std::exchange(t.visitedFrom, -1);
    if (t.closedAt < 0.0) t.closedAt = now;
    const bool forget = settings.rememberTabMin >= 0 && !t.forgotten && now - t.closedAt >= settings.rememberTabMin * 60.0;
    if (forget) {
        t.forgotten = true;
        t.playerSetAside = t.playerChosen = false;
        t.current = static_cast<int>(Tab::Media);
    }
    const bool idle = Media::g_ui.idle;
    if (!idle) t.playerChosen = false;
    if (idle && !t.playerChosen && t.current == static_cast<int>(Tab::Media)) {
        t.current = static_cast<int>(Tab::Clock);
        t.playerSetAside = true;
    } else if (!idle && std::exchange(t.playerSetAside, false)) {
        t.current = static_cast<int>(Tab::Media);
    }
    // Kept for the next start too.
    static int s_saved = -1;
    const int keep = t.playerSetAside ? static_cast<int>(Tab::Media) : t.current.Value();
    if (std::exchange(s_saved, keep) != keep) Wh_SetIntValue(kLastTabKey, keep);
    return forget;
}
// At the start. Only "Always" outlives a restart.
void LoadLastTab(const Settings& settings) {
    const int first = static_cast<int>(Tab::Media);
    const int tab = settings.rememberTabMin < 0 ? Wh_GetIntValue(kLastTabKey, first) : first;
    g_store.tabs.current = tab >= 0 && tab < kTabCount ? tab : first;
}

// The island is open and no alert covers it. Otherwise, nobody would see the tabs turn.
bool TabsInSight() { return g_store.view.open && !g_onIsland.Covered(); }

// Moves the dashboard one tab (+1 = next, -1 = previous). Clamped at both ends:
// pushing past the first or last tab is ignored completely (no wrap, no bounce),
// so a free-spinning wheel or touchpad inertia can never make the edge tabs twitch.
// A page inside a tab has no dots and its own way back, so it stays too: scrolling a list to its end, or missing it by
// a little, must not lead away from the reminders. `passing`, for the wheel: it does go on where the island opened by
// itself (VisitTab), as long as nothing has been done there: the user is only passing through.
void StepIdleTab(int direction, bool passing = false) {
    if (!TabsInSight()) return;
    const auto current = CurrentSettings();
    const Settings& settings = *current;
    const TabProvider* tab = ProviderFor(CurrentTab(settings));
    const bool through = passing && g_store.tabs.visitedFrom >= 0 && !g_store.tabs.usedThere;
    if (tab && tab->HidesDots() && !through) return;
    const std::vector<Tab> tabs = TabList(settings);
    const int next = CurrentTabIndex(settings) + direction;
    if (next < 0 || next >= static_cast<int>(tabs.size())) {
        return;
    }
    g_store.keys.on = Spot{};   // its button goes with the page
    GoToTab(tabs[next]);
}
