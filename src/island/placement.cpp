// The monitor, edge, and position of the island's stage, including moves between them.
class IslandPlacement {
   public:
    explicit IslandPlacement(IslandSprings& springs) : springs_(springs) {}

    enum class Update { None, Monitor, Moved };

    const Settings& SettingsHere() const { return *settings_; }
    const std::shared_ptr<const Settings>& WantedSettings() const { return wanted_; }
    bool Leaving() const { return leaving_; }
    int RefreshRate() const { return refreshRate_; }
    LONG StageLeft() const { return stageLeft_; }

    // The settings, but with the island in its old place until it has shrunk away there.
    void ApplySettings(std::shared_ptr<const Settings> wanted) {
        const POINT aside = springs_.Aside();
        const auto inPlace = [&](const Settings& s) { return s.position == position_ && s.offsetX == aside.x && s.offsetY == aside.y; };
        const bool same = wanted_ == wanted;
        wanted_ = wanted;
        if (inPlace(*wanted)) {
            settings_ = std::move(wanted);
        } else if (!same || !inPlace(*settings_)) {
            auto here = std::make_shared<Settings>(*wanted);
            here->position = position_, here->offsetX = aside.x, here->offsetY = aside.y;
            settings_ = std::move(here);
        }
    }

    void SyncSettings() { ApplySettings(wanted_); }
    void StepOffset() {
        if (!leaving_) springs_.MoveAside(PlaceAside(), false);
    }

    // To another screen or position, it shrinks away here and grows again over there. Called
    // back meanwhile, it grows again where it is.
    Update LookAtMonitor(bool changed) {
        // Following the pointer, a drag can take the island to another screen without a move.
        if (!changed && !leaving_ && wanted_->position == position_ && !ShowOn::FollowsPointer(*settings_)) return Update::None;
        const HMONITOR wanted = WantedMonitor();
        MONITORINFO here;
        const bool moves = wanted != monitor_ || wanted_->position != position_;
        const bool wasLeaving = std::exchange(leaving_, moves && ScreenOf(monitor_, here) && !springs_.Gone());
        if (leaving_ != wasLeaving) RequestFrame();
        return !leaving_ && (moves || changed) ? MoveTo(wanted) : Update::None;
    }

    // A parked island can change monitors immediately, to see which app would cover it there.
    Update FollowMonitorWhileHidden() {
        const HMONITOR wanted = WantedMonitor();
        return wanted != monitor_ ? MoveTo(wanted) : Update::None;
    }

    // The Snipping Tool's recording bar is at the middle of the top: the island moves to right below it.
    void LookForBar() {
        constexpr LONG kGap = 4;
        RECT bar = {};
        HWND found = nullptr;
        LONG lower = 0;
        if (position_ == Position::TopCenter && wanted_->position == position_) {
            const float scale = SizeScale(*wanted_), width = kIslandWidth * scale, height = kPillHeight * scale;   // as wide as when it is open
            const StageLayout stage = ComputeStageLayout(*wanted_, width, height, scale);
            const LONG left = stage.origin.x + std::lround(stage.pillLeft), top = stage.origin.y + std::lround(stage.pillTop);
            found = ClipUi::BarOver({left, top, left + std::lround(width), top + std::lround(height)}, bar);
            if (found) lower = std::max(0L, bar.bottom + kGap - top);
        }
        WatchBar(found);
        if (std::exchange(makesWay_, lower) != lower) RequestFrame();
    }

    // With the small one beside it. Empty for a pill that is as good as gone.
    RECT PillRectFor(const D2D1_SIZE_F& size, const std::optional<Activity>& side, float sideOut) {
        const float width = side ? PairWidth(size.width, side->width, sideOut, kPairGap * springs_.Scale().now) : size.width;
        const StageLayout stage = ComputeStageLayout(*settings_, width, size.height, springs_.Scale().most);
        stageLeft_ = stage.origin.x;
        if (size.width <= 1.0f || size.height <= 1.0f) return {};
        const auto at = [](LONG from, float by) { return from + static_cast<LONG>(std::lround(by)); };
        return {at(stage.origin.x, stage.pillLeft), at(stage.origin.y, stage.pillTop),
                at(stage.origin.x, stage.pillLeft + width), at(stage.origin.y, stage.pillTop + size.height)};
    }

   private:
    // The offset from the settings, and what it makes way.
    POINT PlaceAside() const { return {wanted_->offsetX, wanted_->offsetY + makesWay_}; }
    HMONITOR WantedMonitor() const { return GetAnchorMonitorFor(*settings_); }

    Update MoveTo(HMONITOR monitor) {
        const bool elsewhere = std::exchange(position_, wanted_->position) != wanted_->position;
        const bool moved = std::exchange(monitor_, monitor) != monitor || elsewhere;
        if (moved) {
            g_islandOn = monitor;
            springs_.Bloom();
            LookForBar();
            springs_.MoveAside(PlaceAside(), true);
            SyncSettings();
            RequestFullRepaint();
        }
        g_screenScale = GetMonitorDpiScale(monitor);
        refreshRate_ = GetMonitorRefreshRate(monitor);
        return moved ? Update::Moved : Update::Monitor;
    }

    IslandSprings& springs_;
    std::shared_ptr<const Settings> wanted_, settings_;
    int refreshRate_ = 60;
    HMONITOR monitor_ = nullptr;
    Position position_ = Position::TopCenter;
    LONG makesWay_ = 0;   // how far down it is for the Snipping Tool's bar
    bool leaving_ = false;   // it shrinks away here first, when moving to another place
    LONG stageLeft_ = 0;
};
