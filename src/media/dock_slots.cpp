// Source switcher slots
namespace Media {

struct DockSlots {
    int count = 0;                      // slots drawn
    int sourceIndex[3] = {-1, -1, -1};  // index into mediaSources; -1 = the "+N" slot
    int overflow = 0;                   // N in "+N" (0 = none)
};

// Drawing and hit testing call this with the same inputs, so they always agree.
DockSlots ComputeDockSlots(int sourceCount, int activeIndex) {
    DockSlots d;
    if (sourceCount < 2) return d;
    if (sourceCount <= MediaLayout::kDockMaxSlots) {
        d.count = sourceCount;
        for (int i = 0; i < sourceCount; ++i) d.sourceIndex[i] = i;
    } else {
        d.count = 3;  // first, the active one, and "+N" for the rest
        d.sourceIndex[0] = 0;
        d.sourceIndex[1] = activeIndex >= 2 ? activeIndex : 1;
        d.sourceIndex[2] = -1;
        d.overflow = sourceCount - 2;
    }
    return d;
}

struct DockHit {
    int slot = -1;
    bool overflow = false;  // the "+N" slot
    bool isActive = false;
    std::wstring aumid;
};

// What a dock slot (from its hit region) stands for right now.
DockHit ResolveSourceDockSlot(int slot) {
    DockHit hit;
    const auto state = CurrentState();
    const int count = static_cast<int>(state->mediaSources->size());
    const int active = ActiveMediaSourceIndex(*state);
    const DockSlots slots = ComputeDockSlots(count, active);
    if (slot < 0 || slot >= slots.count) return hit;

    hit.slot = slot;
    const int idx = slots.sourceIndex[slot];
    if (idx < 0) {
        hit.overflow = true;
        return hit;
    }
    hit.aumid = (*state->mediaSources)[idx].aumid;
    hit.isActive = (idx == active);
    return hit;
}

}  // namespace Media
