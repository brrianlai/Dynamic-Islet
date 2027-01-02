namespace Media {

struct DockSlots {
	int count = 0;
	int sourceIndex[3] = {-1, -1, -1};  // index into mediaSources; -1 = the "+N" slot
	int overflow = 0;                   // N in "+N" (0 = none)
};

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

// What a slot's click area stands for, whatever the order is by then. 0 is the "+N" slot.
int64_t SourceId(const std::wstring& aumid) { return static_cast<int64_t>(std::hash<std::wstring>{}(aumid) | 1); }

}
