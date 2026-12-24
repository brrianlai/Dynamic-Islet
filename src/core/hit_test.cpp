// The topmost hit region under a client point (kind None: nothing).
HitRegion HitAt(int x, int y) {
    const HitRegion* best = nullptr;
    const float px = float(x), py = float(y);
    for (const HitRegion& r : g_store.hits.regions) {
        if (r.outOfSight || px < r.l || px > r.r || py < r.t || py > r.b) continue;
        if (!best || r.priority >= best->priority) best = &r;
    }
    return best ? *best : HitRegion{};
}

// Where one control is among `regions`. If it has two click areas, the button itself and not the room that leads there too.
const HitRegion* RegionOf(const std::vector<HitRegion>& regions, const Spot& spot) {
    const auto area = [](const HitRegion& r) { return (r.r - r.l) * (r.b - r.t); };
    const HitRegion* best = nullptr;
    for (const HitRegion& r : regions) if (spot.kind != HitKind::None && r.kind == spot.kind && r.index == spot.index && (!best || area(r) < area(*best))) best = &r;
    return best;
}

// Whether Tab or an arrow goes to the next button now. One that is held does so at a pace that the eye can follow.
bool KeysMoveNow() {
    IslandStore::Keys& keys = g_store.keys;
    const double now = NowSeconds();
    if (keys.held && now - keys.movedAt < 0.11) return false;
    keys.movedAt = now;
    return true;
}

// While one of these is alive, a menu that opens goes under this control: a key was pressed, and the pointer is elsewhere.
struct MenuGoesUnder {
    explicit MenuGoesUnder(const HitRegion& r) {
        POINT under{static_cast<LONG>((r.l + r.r) * 0.5f), static_cast<LONG>(r.b)};
        ClientToScreen(g_hwnd, &under);
        g_store.keys.menuAt = under;
    }
    ~MenuGoesUnder() { g_store.keys.menuAt.reset(); }
    MenuGoesUnder(const MenuGoesUnder&) = delete;
    MenuGoesUnder& operator=(const MenuGoesUnder&) = delete;
};

// 0..1 along the scrubber bar for a client x (clamped to its ends), or -1 if no bar is drawn.
float ScrubFractionAt(int x) {
    const float l = g_store.hits.scrubL, r = g_store.hits.scrubR;
    if (!g_store.hits.scrubValid || r - l <= 1.0f) return -1.0f;
    return std::clamp((float(x) - l) / (r - l), 0.0f, 1.0f);
}

