// Compositor clock (Windows 11)
//
// Windows may compose below the monitor's rate (Dynamic Refresh Rate, power saving), and the island with it. This asks
// for the full rate while something moves. Looked up at run time: absent before Windows 11.
struct CompositorClock {
    using BoostFn = HRESULT(WINAPI*)(BOOL);
    BoostFn boost = nullptr;
    bool boosted = false;

    CompositorClock() {
        if (HMODULE dcomp = LoadLibraryExW(L"dcomp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
            boost = reinterpret_cast<BoostFn>(GetProcAddress(dcomp, "DCompositionBoostCompositorClock"));
        }
    }
    void SetBoost(bool on) {
        if (on == boosted || !boost) return;
        if (SUCCEEDED(boost(on ? TRUE : FALSE))) boosted = on;
    }
};

// Island loop
//
// The window thread, over and over: take in messages and events, look where the pointer is, and wait. Only when
// something has changed does it work out what the island shows, and it draws only if that looks different.
class IslandLoop {
   public:
    explicit IslandLoop(HWND hwnd) : hwnd_(hwnd) {}

    // Right after signing in, the graphics may not be there yet, so it keeps trying. False once it is told to stop.
    bool Start() {
        for (renderer_ = std::make_unique<Renderer>(); !renderer_->Initialize(hwnd_); renderer_ = std::make_unique<Renderer>()) {
            renderer_.reset();
            TakeMessages();
            if (WaitForSingleObject(g_stopEvent, 1000) != WAIT_TIMEOUT) return false;
        }
        g_menuRenderer = renderer_.get();
        for (int check : {kBattery, kFullscreen, kTopmost, kOutput}) checks_.At(check, 0.0);
        return true;
    }

    void Run() {
        while (WaitForSingleObject(g_stopEvent, 0) == WAIT_TIMEOUT) {
            const bool messages = TakeMessages();
            ApplyEvents();
            // Read before anything a frame is made of: a change that lands meanwhile gets the next one.
            changes_ = g_changes.load(std::memory_order_acquire);
            RefreshSettings();
            state_ = CurrentState();
            now_ = NowSeconds();
            look_ |= g_lookAgain.exchange(0);
            checks_.At(kExpiry, Reducer::NextExpiry(StateStore::app));   // ApplyEvents does it
            NoteBehind();
            NotePlayer();
            const bool idleNews = LookAtIdle();
            if (Hidden() || !RendererWorks()) {
                steppedAt_ = NowSeconds();
                nextFrame_ = steppedAt_;
                continue;
            }
            const bool news = LookAtPointer() || messages || idleNews || look_ != 0;
            if (!news && Resting()) {
                steppedAt_ = now_;
                WaitForNews(checks_.Next() - now_);
                continue;
            }
            Pass();
        }
    }

    void Stop() {
        Tools::LetGoOfKeys();
        compositor_.SetBoost(false);
        g_menu.CloseNow();
        g_menuRenderer = nullptr;
        renderer_.reset();   // while the thread still has COM
    }

   private:
    enum Check { kTimers, kIdleMusic, kNewTrack, kBattery, kFullscreen, kTopmost, kOutput, kHeldOpen, kHeldAlerts, kExpiry, kChecks };

    struct Scene {
        Activity main;
        std::optional<Activity> beside;
        const ActivityProvider* provider = nullptr;   // of the main pill
        bool hover = false;      // pointer or keyboard interaction
        bool open = false;       // besides pinning
        bool pinned = false;
        bool newTrack = false;   // a song that just changed holds it open
        bool pushed = false;
        bool moved = false;      // looks different for a reason of its own, whatever the state says
        ScreenFacts screen;
        Showing showing = Showing::Yes;

        bool Opened() const { return open || pinned; }
    };

    bool TakeMessages() {
        bool any = false;
        for (MSG message = {}; PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE);) {
            any = true;
            if (message.message == WM_APP_NEW_EVENT) {
                if (message.wParam == 0) arrived_ = true;   // 1 = without the pop
                continue;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        return any;
    }
    // Away from the edge of the screen it is at.
    void Bounce() { springs_.Bounce(AtBottom(SettingsHere().position) ? -1.0f : 1.0f); }

    // The input thread listens for the media keys only while there is a player.
    void NotePlayer() {
        const bool has = Media::HasPlayer(*state_, SettingsHere());
        if (std::exchange(hasPlayer_, has) != has) NotifyInputThreadSettingChanged();
    }

    // What rests behind a full-screen app starts again when that is over.
    void NoteBehind() {
        const bool behind = BehindFullScreen();
        if (std::exchange(behind_, behind) == behind) return;
        NotifyInputThreadSettingChanged();
        if (behind) return;
        Weather::InSight();
        Media::g_mediaWake.Set();
    }

    // Whether anybody is still there. True when that makes a difference. Pointing at the open island counts as being
    // there, and a form that is typed in only dims.
    bool LookAtIdle() {
        const int dim = SettingsHere().idleDimSec, hide = IslandKeys::active ? 0 : SettingsHere().idleHideSec;
        const bool read = g_store.view.open && hover_.Meant();
        const UserIdle idle = !read && (dim > 0 || hide > 0) ? IdleAfter(SecondsSinceInput(), dim, hide) : UserIdle::No;
        return std::exchange(idle_, idle) != idle;
    }
    bool HidesIdle() const { return idle_ == UserIdle::Hidden; }
    // Hides wherever the pointer is and whatever is open.
    bool Leaves() const { return HidesIdle() || g_store.view.manuallyHidden; }

    // Hiding
    //
    // Hidden with the hotkey, or parked while a full-screen app is in front or nobody is there. The window is gone and
    // nothing is drawn; the thread sleeps until a message or the next timer. With the screen off, it sleeps too.
    bool Hidden() {
        if (HiddenWithDisplayOff()) return true;
        inputBeforeOff_.reset();
        if (HiddenByHand()) return true;
        if (std::exchange(rangUnseen_, false)) TriggerNudge(true);   // over a full-screen app too
        if (HiddenWhileParked()) return true;
        if (away_ == Away::No) return false;
        if (away_ == Away::Idle && PollTimers()) TriggerNudge(true);
        // Which activity comes first depends on full screen. Waking considers the saved pin, which the scene only
        // applies when the user is present.
        const auto look = [this] {
            const ActivityProvider& provider = ProviderFor(ChooseActivities(*state_, SettingsHere(), now_).front());
            return ShowingFacts(provider, g_store.view.isFullscreen, g_store.view.pinnedExpanded);
        };
        ScreenFacts facts = look();
        if (away_ == Away::Idle && !IdleKeepsAway(facts)) {
            // The app in front may have changed while the island was idle.
            g_store.view.isFullscreen = ShouldSuppressForForeground(hwnd_);
            facts = look();
        }
        TellIfBlocked();
        switch (AwayAfterWake(away_, facts)) {
            case Away::Idle:
                away_ = Away::Idle;
                arrived_ = false;   // old news by the time somebody is back
                Sleep(kBackSec);
                return true;
            case Away::FullScreen:
                away_ = Away::FullScreen;
                g_store.view.autoHiddenParked = true;
                arrived_ = false;
                return true;
            case Away::ByHand: return true;   // already handled by HiddenByHand
            case Away::No:
                g_store.view.autoHiddenParked = false;
                ComeBack();
                return false;
        }
        return false;
    }

    bool HiddenWithDisplayOff() {
        if (!g_store.view.screenOff) return false;
        // The screen is off. Timers still ring, and Windows says when it is back.
        NeedAudio(false);
        compositor_.SetBoost(false);
        RequestFullRepaint();
        rangUnseen_ |= PollTimers();
        if (!inputBeforeOff_) {
            inputBeforeOff_ = LastInputTick();
            EndInteraction();
        }
        // Any input turns the display on, even if Windows never said so.
        if (LastInputTick() != *inputBeforeOff_) g_store.view.screenOff = false;
        else Sleep(10.0);
        return true;
    }

    bool HiddenByHand() {
        if (!g_store.view.manuallyHidden || (away_ == Away::No && !springs_.Gone())) return false;
        // Takes precedence over full-screen parking and clears it, so coming back never finds a stale flag.
        g_store.view.autoHiddenParked = false;
        if (away_ != Away::ByHand) GoAway(Away::ByHand);
        // A due reminder plays its sound now and waits on the island for when it's back.
        PollTimers();
        Sleep(kForever);
        return true;
    }

    bool HiddenWhileParked() {
        if (!g_store.view.autoHiddenParked || away_ != Away::FullScreen) return false;
        // Windows says when it is over; looks now and then anyway. A display that changed meanwhile is looked at
        // when the island is back.
        Sleep(look_ & kFrontWindow ? kSettleSec : ShowOn::FollowsPointer(SettingsHere()) ? 1.0 : 5.0);   // the pointer may go to another screen
        look_ &= ~static_cast<uint32_t>(kFrontWindow);
        now_ = NowSeconds();
        RefreshSettings();
        // A due timer or reminder shows over the full-screen app.
        if (PollTimers()) TriggerNudge(true);
        NotePlacement(placement_.FollowMonitorWhileHidden());
        const bool still = ShouldSuppressForForeground(hwnd_);
        g_store.view.isFullscreen.store(still, std::memory_order_relaxed);
        if (!still) g_store.view.fullscreenOverrideVisible = false;
        if (!still || g_store.view.fullscreenOverrideVisible.load()) g_store.view.autoHiddenParked = false;
        return true;
    }

    // Back on screen, by hand or for something new. The rest of the pass decides whether it stays.
    void ComeBack() {
        away_ = Away::No;
        checks_.At(kTopmost, now_);
        LookForFullScreen();   // now, or it would hide again for an app that is gone
        Compose::stage.FadeTo(1.0f, {});
        SkipFrame();
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
        RequestFullRepaint();
        changes_ = g_changes.load(std::memory_order_acquire);
        steppedAt_ = nextFrame_ = now_;
        springs_.Bloom();   // from nothing, instead of jumping to its size
    }

    ScreenFacts ShowingFacts(const ActivityProvider& provider, bool fullscreen, bool pinned, bool newTrack = false) const {
        const IslandStore::View& view = g_store.view;
        return {.fullscreen = fullscreen,
                .appHidden = view.foregroundAppHidden,
                .revealed = view.fullscreenOverrideVisible.load(),
                .pinned = pinned,
                .alert = provider.OverFullScreen(SettingsHere()),
                .newTrack = newTrack,
                .byHand = view.manuallyHidden,
                .idle = HidesIdle(),
                .covered = !provider.HasTabs()};
    }
    static constexpr double kBackSec = 0.1;   // how often it looks whether somebody is back
    void EndInteraction() {
        g_menu.CloseNow(false);
        IslandKeys::Release();
        g_store.view.clickExpanded = false;
        g_store.view.openUntil = 0.0;
        g_store.keys.ready = false;
        RouteDashboardWheel(false);
        Tools::LetGoOfKeys();
    }
    void GoAway(Away how) {
        away_ = how;
        g_store.view.autoHiddenParked = how == Away::FullScreen;
        EndInteraction();
        compositor_.SetBoost(false);
        ShowWindow(hwnd_, SW_HIDE);
        RequestFullRepaint();
        NeedAudio(false);
    }
    void Sleep(double most) {
        const double seconds = std::min(most, SecondsToTimers(NowSeconds()));
        const DWORD ms = seconds > 4e6 ? INFINITE : static_cast<DWORD>(seconds * 1000.0) + 50;
        MsgWaitForMultipleObjects(1, &g_stopEvent, FALSE, ms, QS_ALLINPUT);
    }

    // The graphics device can go (a driver update, a dock): then everything that draws is made again.
    bool RendererWorks() {
        if (!renderer_->NeedsRebuild()) return true;
        // Not faster than this, if it keeps failing.
        if (NowSeconds() - rebuiltAt_ < 0.25) {
            WaitForSingleObject(g_stopEvent, 50);
            return false;
        }
        rebuiltAt_ = NowSeconds();
        g_menu.CloseNow();   // it draws with the same device
        auto replacement = std::make_unique<Renderer>();
        if (!replacement->Initialize(hwnd_)) {
            WaitForSingleObject(g_stopEvent, 250);
            return false;
        }
        renderer_ = std::move(replacement);
        g_menuRenderer = renderer_.get();
        RequestFullRepaint();
        return true;
    }

    // Timers that must go off even while the island is hidden: the music's sleep timer, the timer tool, and the
    // reminders. True when an alert is new.
    bool PollTimers() {
        CheckSleepTimer(*state_->media, now_);
        const bool rang = Tools::PollTools(SettingsHere());
        state_ = CurrentState();   // with what just rang
        return rang;
    }
    double SecondsToTimers(double now) const {
        return std::min(Tools::SecondsToNextTool(SettingsHere()), Media::SecondsToSleep(*state_->media, now));
    }

    // True when the pointer came onto the island or left it, moved on it, or took the island to another monitor.
    bool LookAtPointer() {
        const POINT before = cursor_;
        if (POINT at; GetCursorPos(&at)) cursor_ = at;   // else it stays: Windows won't say on the lock screen
        // @testing
        if (g_pretendPointer) cursor_ = *g_pretendPointer;
        // @end testing
        pointerMoved_ = cursor_.x != before.x || cursor_.y != before.y;
        const bool over = IsOver();
        const bool news = over != pointerOver_ || (over && pointerMoved_) || (pointerMoved_ && ShowOn::FollowsPointer(SettingsHere()));
        pointerOver_ = over;
        return news;
    }
    // A pointer that was left where the island hides doesn't count: an alert would wait for it to go.
    bool IsOver() const { return !Leaves() && openedFrom_.Has(pillRect_, cursor_); }
    bool Resting() const {
        return !placement_.Leaving() && changes_ == drawnChanges_ && g_animating == Motion::None && !springs_.Moving() && !hover_.Settling() &&
               !g_menu.Here() && now_ < std::min(checks_.Next(), g_drawAgainAt);
    }
    // Events and input wake the thread at once. The timeout is for the pointer, which a click-through window has to go
    // and look at: often while it moves, less while it rests.
    void WaitForNews(double most) {
        const bool closeBy = pointerOver_ || hover_.Meant() || pointerMoved_;
        const double ms = std::clamp(std::ceil(most * 1000.0), 1.0, closeBy ? 16.0 : 33.0);
        MsgWaitForMultipleObjects(1, &g_stopEvent, FALSE, static_cast<DWORD>(ms), QS_ALLINPUT);
        nextFrame_ = NowSeconds();
    }

    void Pass() {
        if (PollTimers()) TriggerNudge(true);
        checks_.At(kTimers, now_ + SecondsToTimers(now_));
        LookAround();

        Scene scene = Decide();
        Dim(scene);
        springs_.Aim({scene.main.width, scene.main.height}, scene.beside, SizeScale(SettingsHere()));
        const bool resizing = springs_.Step(static_cast<float>(now_ - std::exchange(steppedAt_, now_)));
        placement_.SyncSettings();
        Settle(scene);
        HoldAlerts(scene);
        TakeInput(scene);
        restRect_ = placement_.PillRectFor({scene.main.width, scene.main.height}, scene.beside, 1.0f);
        if (std::exchange(showing_, scene.showing) != scene.showing || scene.moved) checks_.At(kTopmost, now_);

        const bool changed = scene.moved || g_changes.load(std::memory_order_acquire) != drawnChanges_;
        const Motion before = resizing ? Motion::Full : g_animating;
        const int cap = SettingsHere().frameRateCap;
        const bool failed = DecidePace(changed, before, g_drawAgainAt, placement_.RefreshRate(), cap, now_).draw && !Draw(scene);
        g_menu.Frame(now_);

        // Parked only once the island has shrunk away.
        const Away away = AwayAfterShrink(scene.screen, scene.open, springs_.Gone(), state_->alerts->held);
        if (away != Away::No) return GoAway(away);
        const Pace pace = DecidePace(changed, resizing ? Motion::Full : g_animating, std::min(checks_.Next(), g_drawAgainAt),
                                     placement_.RefreshRate(), cap, now_);
        compositor_.SetBoost(pace.draw && pace.boost);
        if (pace.draw) WaitForFrame(failed ? std::max(pace.waitSec, 0.05) : pace.waitSec);   // showing a frame does the waiting, and there was none
        else WaitForNews(pace.waitSec);
    }

    // Looking around
    //
    // What can change without the island being told. Windows mostly says so (g_lookAgain); the times are for when it
    // doesn't.
    static constexpr double kSettleSec = 0.5;   // a window on its way to full screen is looked at again once it is there

    void LookAround() {
        const uint32_t look = std::exchange(look_, 0);
        if (look & kPower) checks_.At(kBattery, now_);
        if (look & kFrontWindow) {
            checks_.At(kFullscreen, std::max(now_, frontSeenAt_ + 0.1));   // Windows says so for every step of a drag
            checks_.At(kTopmost, now_);
            frontMoving_ = true;
        }
        NotePlacement(placement_.LookAtMonitor((look & kMonitors) != 0));

        if (checks_.Due(kBattery, now_)) {
            Alerts::BatteryWatch::Check(SettingsHere());
            if (Alerts::BatteryWatch::PluggedIn()) checks_.At(kBattery, now_ + 20.0);
            // @testing
            if (g_pretendBattery.Now(now_).on) checks_.At(kBattery, now_ + 0.5);
            // @end testing
        }
        if (!g_menu.Open() && checks_.Due(kFullscreen, now_)) {   // the menu itself is in front
            checks_.At(kFullscreen, now_ + (std::exchange(frontMoving_, false) ? kSettleSec : 5.0));
            frontSeenAt_ = now_;
            LookForFullScreen();
        }
        // Back to the top if another always-on-top window was raised over the island. Over a full-screen app, only
        // while it shows there.
        if (checks_.Due(kTopmost, now_)) {
            checks_.At(kTopmost, now_ + 2.0);
            placement_.LookForBar();
            if (showing_ == Showing::Yes) {
                if (IsIconic(hwnd_)) ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
                EnsureTopmost(hwnd_, restRect_);
            }
        }
        placement_.StepOffset();
        if (checks_.Due(kOutput, now_)) {
            checks_.At(kOutput, now_ + 30.0);
            if (!g_outputFound) FollowOutput(false);   // no audio device yet, or it couldn't be asked
        }
    }
    void RefreshSettings() {
        auto wanted = CurrentSettings();
        const auto& before = placement_.WantedSettings();
        if (before && before != wanted) {
            Weather::PagesChanged(before->weatherPages, wanted->weatherPages);
            System::PagesChanged(before->systemPages, wanted->systemPages);
        }
        placement_.ApplySettings(std::move(wanted));
    }
    const Settings& SettingsHere() const { return placement_.SettingsHere(); }

    void NotePlacement(IslandPlacement::Update update) {
        if (update == IslandPlacement::Update::None) return;
        if (update == IslandPlacement::Update::Moved) checks_.At(kTopmost, now_);
        checks_.At(kFullscreen, now_);   // only what is full screen on this one counts
        RequestFrame();
    }

    // What the island shows, and how big it would be at rest. The order matters: each step goes by the ones before it.
    Scene Decide() {
        StepIdleMusic();
        Scene scene = ChooseScene();
        FindPill();
        const bool pointing = StepHover(scene);
        StepKeyboard();
        StepOpen(scene, pointing);
        StepNewTrack(scene);
        SizeUp(scene);
        StepPointedPill(scene);
        if (scene.pushed && scene.main.height > 0.0f) Bounce();   // not on its way out of sight
        return scene;
    }
    PillContext Context() const { return {*renderer_, *state_, SettingsHere(), now_}; }

    // Paused for long, the music gives the pill to the clock, but only once the island is closed. Sets Media::g_ui.
    void StepIdleMusic() {
        const Media::State& media = *state_->media;
        const int minutes = SettingsHere().mediaIdleClockMin;
        const bool idle = idleMusic_.Step(media.available, media.playing.reported, media.pausedSince, minutes, now_);
        checks_.At(kIdleMusic, idle ? kForever : idleMusic_.DueAt(minutes));
        Media::g_ui.idle = idle;
        Media::g_ui.idleCollapsed = ClockTakesOver(idle, wasOpen_ || g_store.view.pinnedExpanded, springs_.Size().height / springs_.Scale().now, renderer_->idleMix_,
                                                     Media::g_ui.idleCollapsed, g_onIsland.Covered());
    }

    void LookForFullScreen() {
        const bool fullscreen = ShouldSuppressForForeground(hwnd_);
        if (std::exchange(fullscreen_, fullscreen) != fullscreen) {
            // The next app hides it again, also when the hotkey brought it up this time.
            g_store.view.fullscreenOverrideVisible = false;
            // DWM re-plans the surface when a full-screen app starts or stops: never trust a partial update then.
            RequestFullRepaint();
        }
        g_store.view.isFullscreen.store(fullscreen, std::memory_order_relaxed);
    }

    // Windows turns Do Not Disturb on for a full-screen app, maybe before that app has been noticed here. So an alert
    // that is about to come up has a look first.
    std::vector<IslandKind> Choose() {
        std::vector<IslandKind> kinds = ChooseActivities(*state_, SettingsHere(), now_);
        if (fullscreen_ || g_menu.Open() || kinds[0] == shownKind_ || ProviderFor(kinds[0]).HasTabs()) return kinds;
        LookForFullScreen();
        return fullscreen_ ? ChooseActivities(*state_, SettingsHere(), now_) : kinds;
    }

    // Do Not Disturb is on, and its alert may not show over the app that is in front, or would be lost behind the
    // Snipping Tool's overlay.
    void TellIfBlocked() const {
        const bool snipping = ClipUi::ClipUiActiveCached();
        const Alerts::StatusSnapshot& status = state_->alerts->status;
        if ((!BehindFullScreen() && !snipping) || !status.active || status.kind != Alerts::StatusKind::DoNotDisturb || !status.on) return;
        Send(Alerts::DoNotDisturbBlocked{.seen = !snipping && shownKind_ == IslandKind::Status && g_onIsland.item == status.changedAt});
    }

    // Sets g_onIsland and whether there is a Media tab.
    Scene ChooseScene() {
        const std::vector<IslandKind>& kinds = g_onIsland.kinds = Choose();
        TellIfBlocked();
        g_store.tabs.mediaViewActive = Media::HasPlayer(*state_, SettingsHere());
        const ActivityProvider& shown = ProviderFor(kinds[0]);
        g_onIsland.item = shown.Item(*state_);
        g_onIsland.alert = AlertToDismiss(shown.kind, *state_);
        Scene scene{.provider = &shown};
        if (kinds.size() >= 2) scene.beside = ActivityForKind(kinds[1], Context(), true);
        // A push, but only for something new, and not on an open island.
        bool push = std::exchange(arrived_, false);
        if (const IslandKind before = std::exchange(shownKind_, kinds[0]); before != kinds[0]) {
            scene.moved = true;
            push |= shown.Pops(*state_) && !(shown.HasTabs() && !ProviderFor(before).HasTabs());
        }
        scene.pushed = push && !(shown.HasTabs() && g_store.view.open);
        return scene;
    }

    // Whether the pointer means it, or something else holds it open. It stays as it was with a menu open, and open with
    // a slider in hand. Sets openUntil and holdClosed.
    bool StepHover(const Scene& scene) {
        const bool menuOpen = g_menu.Open(), wasMeant = hover_.Meant();
        if (menuOpen && Leaves()) g_menu.Close(false);
        if (pointerOver_ && !menuOpen) g_store.view.openUntil = 0.0;   // it has come: from here on, it is as always
        const double openUntil = g_store.view.openUntil;
        heldOpen_ = now_ < openUntil && !Leaves();
        checks_.At(kHeldOpen, heldOpen_ ? openUntil : kForever);
        const bool over = !Leaves() && (menuOpen ? wasMeant : pointerOver_ || heldOpen_ || (wasMeant && g_pointerInput.Dragging()));
        const bool rests = hover_.Step(over, menuOpen && !Leaves(), now_) && !wasMeant;
        if (rests && scene.beside && scene.provider->HasTabs() && g_onIsland.IsBeside(static_cast<float>(cursor_.x - placement_.StageLeft()))) {
            ProviderFor(scene.beside->kind).OnPointedAt(SettingsHere());
        }
        const double wheelAt = g_store.tabs.wheelAt;
        if (std::exchange(wheelAt_, wheelAt) != wheelAt || (over && pointerMoved_)) renderer_->tabs_.WakeDots(now_);
        const bool alert = !scene.provider->HasTabs();
        openedFrom_.Step(rests && !alert, hover_.Meant(), pillRect_);
        if (ProviderFor(std::exchange(shownBefore_, scene.provider->kind)).MadeWay(*state_, now_)) stayClosed_.MadeWay();
        Tools::g_ui.holdClosed = stayClosed_.Step(Tools::g_ui.holdClosed, alert, hover_.Meant() || over, wasOpen_);
        return !alert && over && !menuOpen;
    }

    // The keyboard goes back as soon as the island isn't open on the form any more. An alert only covers the form:
    // given back meanwhile, the next letters would end up in another app.
    void StepKeyboard() {
        if (IslandKeys::active && !g_store.keys.browsing && !Tools::FormInSight(SettingsHere())) IslandKeys::Release();
    }

    // Everything the pointer sets off follows the decided hover, so it all starts together. Sets clickExpanded and what
    // the pointer is on.
    void StepOpen(Scene& scene, bool pointing) {
        auto& view = g_store.view;
        const IslandExpansion expanded = DecideExpansion({.hidden = Leaves(),
                                                          .pointed = hover_.Meant() || heldOpen_,
                                                          .pointing = pointing,
                                                          .onHover = SettingsHere().expandOnHover,
                                                          .clicked = view.clickExpanded,
                                                          .shortcut = view.shortcutExpanded,
                                                          .keyboard = IslandKeys::active,
                                                          .pinned = view.pinnedExpanded,
                                                          .holdClosed = Tools::g_ui.holdClosed});
        scene.hover = expanded.hover;
        scene.open = expanded.open;
        scene.pinned = expanded.pinned;
        // Something small that comes just now would only flash by.
        view.opening = expanded.opening;
        if (!scene.hover) {
            view.clickExpanded = false;
            const HitKind on = g_store.pointer.hovered.Value().kind;
            if (on == HitKind::Transport || on == HitKind::Scrubber) g_store.pointer.hovered = Spot{};
        }
        scene.moved |= wasOpen_ != scene.open;
        scene.moved |= std::exchange(wasHover_, scene.hover) != scene.hover;
        scene.moved |= std::exchange(wasPinned_, scene.pinned) != scene.pinned;
        wasOpen_ = scene.open;
        view.open = scene.Opened();
        const TabProvider* tab = ProviderFor(CurrentTab(SettingsHere()));
        // After a click on the open island, Esc, Tab, Page Up, Page Down, and Space are for it. Any other key means
        // that somebody types elsewhere, and it is over (WM_APP_OTHER_KEY). A click just before it opens counts too,
        // while the pointer stays.
        const bool opens = pointerOver_ && scene.provider->HasTabs() && !Tools::g_ui.holdClosed;
        if (!scene.Opened() && !g_menu.Open() && !opens) g_store.keys.ready = false;
        const bool ready = g_store.keys.ready && scene.hover && scene.Opened() && !g_menu.Open() && !IslandKeys::active && !g_onIsland.Covered();
        if (!Tools::g_tabKeys.Want(ready)) g_store.keys.ready = false;   // another program has it: no use in asking each time
        Tools::g_escapeKey.Want(ready && tab && tab->CanGoBack());   // goes back (a form sees its own Esc)
        Tools::g_pageKeys.Want(ready && tab && !tab->HidesDots());   // a page inside a tab stays where it is
        Tools::g_spaceKey.Want(ready && CanPlayPause(*state_, SettingsHere()));
        if (g_store.keys.armed.exchange(ready) != ready) NotifyInputThreadSettingChanged();   // it listens for the other keys meanwhile
    }

    // A new song counts as an event for a few seconds, so ongoing playback doesn't hold the island open.
    void StepNewTrack(Scene& scene) {
        constexpr double kNewTrackSec = 5.0;
        const Media::State& media = *state_->media;
        const double until = media.titleChangedAt + kNewTrackSec;
        scene.newTrack = SettingsHere().mediaAutoExpand && !MediaExpandBlocked(media) && g_onIsland.kinds[0] == IslandKind::Media &&
                         media.playing.reported && !media.title.empty() && now_ < until;
        checks_.At(kNewTrack, scene.newTrack ? until : kForever);
    }

    // Alerts don't dim. On its way out of sight, it stays as it is.
    void Dim(const Scene& scene) {
        if (idle_ == UserIdle::No || !scene.provider->HasTabs()) Compose::stage.FadeTo(1.0f, Fades::kBack);
        else if (idle_ == UserIdle::Dimmed) Compose::stage.FadeTo(SettingsHere().idleOpacity, Fades::kIdle);
    }

    // How big the pills are at rest, and whether they show at all. The sound is captured while a waveform does.
    void SizeUp(Scene& scene) {
        scene.main = ActivityForKind(g_onIsland.kinds[0], Context(), false, !fullscreen_ && (scene.Opened() || scene.newTrack));
        // An open island has nothing beside it. An alert doesn't open.
        if (scene.beside && scene.provider->HasTabs() && ProviderFor(scene.beside->kind).place == Place::Beside &&
            (scene.Opened() || g_store.view.clickExpanded)) {
            scene.beside.reset();
        }
        scene.screen = ShowingFacts(*scene.provider, fullscreen_, scene.pinned, scene.newTrack);
        scene.showing = DecideShowing(scene.screen);
        if (scene.showing == Showing::Suppressed || placement_.Leaving()) {
            scene.main.width = scene.main.height = 0.0f;
            scene.beside.reset();
        }
        const auto waves = [](const Activity& a) { return a.width > 1.0f && a.height > 1.0f && ProviderFor(a.kind).HasWaveform(); };
        NeedAudio(SettingsHere().media && state_->media->playing.reported && (waves(scene.main) || (scene.beside && waves(*scene.beside))));
    }

    // Which of two pills the pointer is on, or was on last: only that one lifts.
    void StepPointedPill(Scene& scene) {
        const bool beside = scene.beside && (pointerOver_ ? g_onIsland.IsBeside(static_cast<float>(cursor_.x - placement_.StageLeft())) : besidePointed_);
        scene.moved |= std::exchange(besidePointed_, beside) != beside;
    }

    // Where the pill is on screen, from the same layout Render() uses. (The window is a big fixed stage.) The pointer
    // may be on it now without having moved.
    void FindPill() {
        pillRect_ = placement_.PillRectFor(springs_.Size(), springs_.Beside(), springs_.Side());
        pointerOver_ = IsOver();
    }
    // Closed and at rest: decides where it opens next.
    void Settle(const Scene& scene) {
        if (scene.Opened()) {
            NoteIslandOpen();
        } else if (scene.main.height < 80.0f * SizeScale(SettingsHere()) && std::fabs(springs_.Size().height - scene.main.height) < 3.0f) {
            Tools::SettleClosedPage();
            if (SettleClosedTab(SettingsHere(), now_)) Tools::g_ui.page = Tools::ToolPage::kGrid;
        }
    }

    // Notifications and a low battery wait while the island is open, or typed on, and until it has been small for a
    // moment: the pointer may only have slipped off. If it comes back later, the island takes over once the alert has
    // had its time. Opened by pointing at an alert, it isn't open yet. Pinned, it never closes, so they show at once.
    void HoldAlerts(const Scene& scene) {
        const bool held = state_->alerts->held, open = scene.Opened() && !scene.pinned;
        constexpr double kRest = 0.6;
        if (open || springs_.Size().height - scene.main.height > 3.0f) closedAt_ = now_;
        const bool rests = !scene.pinned && now_ >= closedAt_ + kRest;
        checks_.At(kHeldAlerts, held && !open && !scene.pinned && !rests ? closedAt_ + kRest : kForever);
        const bool hold = IslandKeys::active || (open && (held || scene.provider->HasTabs())) || (held && !scene.pinned && !rests);
        if (scene.Opened() && scene.provider->HasTabs() && Reducer::QuickIsUp(*state_->alerts)) Send(Alerts::QuickPassed{});   // it isn't shown late either
        const bool alert = !scene.provider->HasTabs(), pointed = alert && pointerOver_;
        if (!alert) afterOpen_ = false;
        if (std::exchange(pointedAt_, pointed) != pointed) Send(Alerts::AlertPointed{pointed, afterOpen_});
        if (hold == held) return;
        if (!hold) stayClosed_.ComesAfterOpen(), afterOpen_ = true;
        Send(Alerts::AlertsHeld{hold});
    }

    // The window is click-through except while the pointer is on the pill, or a drag that started there is still going.
    // The closed clock takes clicks too: one that went to the app below would leave the keyboard with it.
    void TakeInput(const Scene& scene) {
        // Where the closed pill was may still count as on it (OpenedFrom), but a click there is for the app below.
        SetClickThrough(hwnd_, !PtInRect(&pillRect_, cursor_) && GetCapture() != hwnd_);
        const bool suppressed = fullscreen_ && !g_store.view.fullscreenOverrideVisible.load(std::memory_order_relaxed);
        RouteDashboardWheel(scene.hover && !heldOpen_ && !g_menu.Open() && !suppressed && scene.provider->HasTabs() &&
                            (scene.Opened() || g_store.view.clickExpanded));
    }

    // False if it couldn't be shown.
    bool Draw(const Scene& scene) {
        const Motion before = std::exchange(g_animating, Motion::None);   // whatever still moves says so again
        const D2D1_SIZE_F size = springs_.Size();
        renderer_->livePill_ = springs_.LivePill();
        renderer_->besidePointed_ = besidePointed_;
        renderer_->scaling_ = springs_.Scale();
        renderer_->drop_ = springs_.Drop() * springs_.Scale().now;
        if (!renderer_->Render(*state_, SettingsHere(), scene.main, springs_.Beside(), springs_.Side(), size.width, size.height,
                               scene.hover, scene.pinned, now_)) {
            g_animating = std::max(g_animating, before);   // nothing was drawn, so nothing has settled
            return false;
        }
        drawnChanges_ = changes_;
        if (!renderer_->tabAnimating_) Tools::SettleLeftPage();
        if (scene.provider->HasTabs()) {   // there is a clock on it, or a date
            DrawAgainAt(now_ + ToNextTick(LocalTimeNow(), scene.Opened() || scene.newTrack ? SettingsHere().secondsExpanded : SettingsHere().secondsCollapsed));
        }
        return true;
    }

    // A high-resolution waitable timer is precise to well under a millisecond without raising the system timer
    // resolution.
    void WaitForFrame(double frameSec) {
        nextFrame_ += frameSec;
        const double now = NowSeconds();
        if (frameSec <= 0.0 || nextFrame_ <= now) {
            nextFrame_ = now;   // fell behind: don't race to catch up
            return;
        }
        LARGE_INTEGER due;
        due.QuadPart = -static_cast<LONGLONG>((nextFrame_ - now) * kTicksPerSecond);   // less than 0: from now
        if (timer_ && SetWaitableTimer(timer_.get(), &due, 0, nullptr, nullptr, FALSE)) {
            const HANDLE waits[2] = {g_stopEvent, timer_.get()};
            WaitForMultipleObjects(2, waits, FALSE, INFINITE);
        } else {
            WaitForSingleObject(g_stopEvent, static_cast<DWORD>((nextFrame_ - now) * 1000.0 + 0.5));
        }
    }

    HWND hwnd_;
    std::unique_ptr<Renderer> renderer_;
    CompositorClock compositor_;
    wil::unique_handle timer_{CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS)};
    Deadlines<kChecks> checks_;

    // This pass.
    std::shared_ptr<const AppState> state_;
    uint64_t changes_ = 0;
    uint32_t look_ = 0;   // Look, left to be looked at
    double now_ = 0.0;

    // Carried from one to the next.
    IslandSprings springs_;   // from nothing, so the island blooms in at the start
    IslandPlacement placement_{springs_};
    HoverIntent hover_;
    OpenedFrom openedFrom_;
    StayClosed stayClosed_;
    bool pointedAt_ = false, afterOpen_ = false;   // the pointer is on an alert; and it is one that waited
    double closedAt_ = 0.0;   // when it was last more than small
    bool heldOpen_ = false;   // without the pointer, for a few seconds
    IdleMusic idleMusic_;
    std::optional<DWORD> inputBeforeOff_;   // while the display is off: when a key or the mouse was last used
    Away away_ = Away::No;
    UserIdle idle_ = UserIdle::No;
    uint64_t drawnChanges_ = 0;   // g_changes as of the last frame drawn
    double frontSeenAt_ = 0.0;
    double rebuiltAt_ = -1.0;   // when the renderer was last made again
    bool frontMoving_ = false;
    double steppedAt_ = NowSeconds(), nextFrame_ = 0.0, wheelAt_ = 0.0;
    IslandKind shownKind_ = IslandKind::Idle, shownBefore_ = IslandKind::Idle;
    bool arrived_ = false;   // since the last pass
    bool wasOpen_ = false, wasHover_ = false, wasPinned_ = false, fullscreen_ = false, behind_ = false, hasPlayer_ = false;
    POINT cursor_ = {};
    bool pointerOver_ = false, pointerMoved_ = false, besidePointed_ = false;
    bool rangUnseen_ = false;   // a timer or reminder went off while the display was off
    RECT pillRect_ = {}, restRect_ = {};   // where the pill is, and where it will be once it has settled
    Showing showing_ = Showing::Yes;
};
