// Source picker (plain logic, so tests/ covers it)
//
// 1. A pick from the switcher: until something new starts playing anywhere, or that app closes.
// 2. The app locked in the right-click menu.
// 3. Auto: whatever started playing last. It stays when that stops, even if another source is still playing.
namespace Media {

class SourcePicker {
   public:
    struct Source {
        std::wstring aumid;
        bool playing = false;
        uint64_t started = 0;        // when it last started, as a running count; 0 = not seen playing
        double stoppedAt = -1e9;
        double idleSince = -1.0;     // since when it has not played, as far as was seen; -1 = it plays
    };
    // Players drop out for a moment between songs. Back within this long is the same playback, not a new start.
    static constexpr double kGapSec = 2.0;

    // `live`: every session's source and whether it plays, in Windows' order. `current` is the one Windows
    // calls current; it counts as the newest when several start at once.
    void Observe(const std::vector<std::pair<std::wstring, bool>>& live, const std::wstring& current, double now) {
        std::erase_if(sources_, [&](const Source& s) {
            return std::ranges::none_of(live, [&](const auto& l) { return l.first == s.aumid; });
        });
        Source* startedCurrent = nullptr;
        sources_.reserve(sources_.size() + live.size());   // startedCurrent points into it
        for (const auto& [aumid, playing] : live) {
            Source* s = Find(aumid);
            if (!s) s = &sources_.emplace_back(Source{aumid});
            if (playing && !s->playing && now - s->stoppedAt >= kGapSec) {
                if (aumid == current) startedCurrent = s;
                else s->started = ++starts_;
            }
            if (!playing && s->playing) s->stoppedAt = now;
            s->playing = playing;
            if (playing) s->idleSince = -1.0;
            else if (s->idleSince < 0.0) s->idleSince = now;
        }
        if (startedCurrent) startedCurrent->started = ++starts_;
    }

    // The user has picked this one: paused, its time counts from now. One the island falls back on keeps its own.
    void Restart(const std::wstring& aumid, double now) {
        if (Source* s = Find(aumid); s && s->idleSince >= 0.0) s->idleSince = now;
    }

    // Empty goes back to Auto, which then chooses afresh.
    void Pick(const std::wstring& aumid) {
        picked_ = aumid;
        shown_ = aumid;
        shownAt_ = starts_;
    }

    // "" leaves it to Windows (nothing has played yet).
    std::wstring Choose(const std::wstring& locked) {
        const bool nothingNew = starts_ == shownAt_;
        if (!picked_.empty() && !(nothingNew && Find(picked_))) picked_.clear();
        if (!picked_.empty()) return picked_;
        if (!locked.empty() && Find(locked)) return Show(locked);
        if (nothingNew && Find(shown_)) return shown_;

        const Source* best = nullptr;
        for (const Source& s : sources_) {
            if (!best || std::pair(s.playing, s.started) > std::pair(best->playing, best->started)) best = &s;
        }
        return Show(best && best->started ? best->aumid : std::wstring());
    }

    double IdleSince(const std::wstring& aumid) const {
        const auto it = std::ranges::find(sources_, aumid, &Source::aumid);
        return it == sources_.end() ? -1.0 : it->idleSince;
    }

    // First seen first, so the switcher's icons keep their places.
    const std::vector<Source>& Sources() const { return sources_; }

   private:
    Source* Find(const std::wstring& aumid) {
        const auto it = std::ranges::find(sources_, aumid, &Source::aumid);
        return it == sources_.end() ? nullptr : &*it;
    }
    std::wstring Show(const std::wstring& aumid) {
        shown_ = aumid;
        shownAt_ = starts_;
        return aumid;
    }

    std::vector<Source> sources_;
    std::wstring picked_, shown_;
    uint64_t starts_ = 0;
    uint64_t shownAt_ = 0;   // ... when shown_ was chosen
};

}
