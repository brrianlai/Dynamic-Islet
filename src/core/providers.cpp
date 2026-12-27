// Activities and tabs
//
// Each activity (a pill) and each tab is an object that knows when it is there, how big it is, and how to draw itself.
// Making one registers it. Window thread only.
class Renderer;
struct PlayerFrame;

struct PillContext {
    Renderer& renderer;
    const AppState& state;
    const Settings& settings;
    double now = 0.0;
    const PlayerFrame* player = nullptr;   // where the player's cover is; only while the music island draws its tabs
    bool beside = false;                  // on the small pill
};

// Main: takes the island, the highest priority first. Fallback: when no other wants it. Beside: a small pill next to
// the main one, hidden while the island is open.
enum class Place { Main, Fallback, Beside };

class ActivityProvider {
   public:
    ActivityProvider(IslandKind kind, int priority, Place place = Place::Main);
    ActivityProvider(const ActivityProvider&) = delete;
    const IslandKind kind;
    const int priority;
    const Place place;

    virtual bool Active(const AppState& state, const Settings& settings, double now) const = 0;
    // The closed pill, before Island.Size scales it. `beside`: it is the smaller one of two.
    virtual D2D1_SIZE_F Size(const PillContext& c, bool beside) const = 0;
    virtual void Draw(const PillContext& c, D2D1_RECT_F rect) const = 0;

    virtual bool HasTabs() const { return false; }                 // opens onto the tabs
    virtual bool OverFullScreen(const Settings&) const { return false; }   // it may show over a full-screen app
    virtual bool Passing() const { return false; }                 // goes by itself: only one shows at a time
    virtual bool Pops(const AppState&) const { return true; }   // with a small bounce
    virtual bool CrossFades() const { return false; }              // fades to and from the others that do
    virtual double Item(const AppState&) const { return 0.0; }     // which one of its alerts is up: the next one fades in too
    virtual bool HasWaveform() const { return false; }             // needs the sound captured
    virtual void OnPointedAt(const Settings&) const {}             // the pointer came to rest on it, beside the main pill
    virtual MenuItems Menu(const Settings&) const { return {}; }
    virtual bool Clickable(const AppState&) const { return false; }   // the whole pill can be clicked: the pointer is a hand
    // True when that is all the click does.
    virtual bool OnClick(const AppState&, const Settings&, bool /*beside*/) const { return false; }
    virtual bool MadeWay(const AppState&, double /*now*/) const { return false; }   // an alert that is still up, but not over an open island
    virtual void Dismiss() const {}   // flicked away. A timer that is up waits for its answer
};

// The highest priority first.
std::vector<const ActivityProvider*>& ActivityProviders() {
    static std::vector<const ActivityProvider*> all;
    return all;
}
ActivityProvider::ActivityProvider(IslandKind k, int p, Place where) : kind(k), priority(p), place(where) {
    auto& all = ActivityProviders();
    all.insert(std::ranges::find_if(all, [p](const ActivityProvider* other) { return other->priority < p; }), this);
}
const ActivityProvider& ProviderFor(IslandKind kind) {
    const auto& all = ActivityProviders();
    const auto it = std::ranges::find(all, kind, &ActivityProvider::kind);
    return it != all.end() ? **it : *all.back();
}

// The values are saved (Tabs.Order, the last tab), so new ones go at the end.
enum class Tab : int { Clock, Media, Calendar, Weather, Toggles, System, Control, Count };
static_assert(static_cast<int>(Tab::Count) == kTabCount);

class TabProvider {
   public:
    TabProvider(Tab tab, const wchar_t* name);
    TabProvider(const TabProvider&) = delete;
    const wchar_t* const name;   // as Tabs.Order spells it
    virtual bool Enabled(const Settings&) const { return true; }
    virtual void Draw(const PillContext& c, D2D1_RECT_F rect) const = 0;
    virtual MenuItems Menu(const Settings&) const { return {}; }
    virtual bool HidesDots() const { return false; }   // it is on a page of its own with a way back: the wheel stays there too
    virtual bool CanGoBack() const { return HidesDots(); }   // on one that Esc and the mouse's back button leave
    virtual void GoBack() const {}
};
std::array<const TabProvider*, kTabCount>& TabProviders() {
    static std::array<const TabProvider*, kTabCount> all{};
    return all;
}
TabProvider::TabProvider(Tab tab, const wchar_t* n) : name(n) { TabProviders()[static_cast<size_t>(tab)] = this; }
const TabProvider* ProviderFor(Tab tab) {
    const int i = static_cast<int>(tab);
    return i >= 0 && i < kTabCount ? TabProviders()[i] : nullptr;
}
