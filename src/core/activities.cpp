// What the island shows now: the main pill, then what sits beside it. Never empty.
std::vector<IslandKind> ChooseActivities(const AppState& state, const Settings& settings, double now) {
    std::vector<IslandKind> chosen;
    bool passing = false;
    for (Place place : {Place::Main, Place::Fallback, Place::Beside}) {
        if (place == Place::Fallback && !chosen.empty()) continue;
        for (const ActivityProvider* a : ActivityProviders()) {
            if (a->place != place || (passing && a->Passing()) || !a->Active(state, settings, now)) continue;
            passing |= a->Passing();
            chosen.push_back(a->kind);
        }
    }
    // An alert takes the place of the music only. What was beside the music stays there.
    if (!chosen.empty() && !ProviderFor(chosen.front()).HasTabs()) {
        std::ranges::stable_partition(chosen, [](IslandKind kind) { return !ProviderFor(kind).HasTabs(); });
    }
    return chosen;
}

// The size of its pill: closed, or open onto the tabs.
Activity ActivityForKind(IslandKind kind, const PillContext& c, bool beside = false, bool open = false) {
    const ActivityProvider& provider = ProviderFor(kind);
    const D2D1_SIZE_F size = open && provider.HasTabs()
                                 ? D2D1::SizeF(MediaLayout::kExpandedWidth, MediaLayout::kExpandedHeight)
                                 : provider.Size(c, beside);
    return {.kind = kind, .width = size.width * SizeScale(c.settings), .height = size.height * SizeScale(c.settings)};
}

// What the island shows, as of the loop's last pass. Clicks, the cursor and the menus are about that, not about what the
// state may say since. Window thread only.
struct ShownPill {
    IslandKind kind = IslandKind::Idle;
    double item = 0.0;   // which of its alerts it is (ActivityProvider::Item)
    bool operator==(const ShownPill&) const = default;
};
struct OnIsland {
    std::vector<IslandKind> kinds{IslandKind::Idle};   // the main pill, then what sits beside it. Never empty
    double item = 0.0;                                 // of the main one
    float split = 0.0f;                                // the client x between the two, 0 while there is only one
    bool IsBeside(float x) const { return kinds.size() > 1 && split > 0.0f && x > split; }
    ShownPill PillAt(float x) const { return IsBeside(x) ? ShownPill{kinds[1]} : ShownPill{kinds[0], item}; }
    const ActivityProvider& At(float x) const { return ProviderFor(PillAt(x).kind); }
    bool Covered() const { return !ProviderFor(kinds.front()).HasTabs(); }   // by an alert: nothing on the pages is to be seen
} g_onIsland;
