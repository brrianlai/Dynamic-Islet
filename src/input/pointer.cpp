// What the pointer does on the island: what it is on, what it holds, and what a click means.

// Whether a click anywhere on the main pill does something of its own, like opening a notification.
bool PillTakesClicks(int x, const Settings& settings) {
    const auto state = CurrentState();
    const float at = static_cast<float>(x);
    const ActivityProvider& pill = g_onIsland.At(at);
    return !g_onIsland.IsBeside(at) && pill.Active(*state, settings, NowSeconds()) && pill.Clickable(*state);
}

// The cursor for what is under it, or nullptr for the usual one.
const wchar_t* CursorOver(int x, int y, const Settings& settings) {
    const HitRegion hit = HitAt(x, y);
    if (hit.kind == HitKind::Tool && Tools::ToolHit::IsTextField(hit.index)) return IDC_IBEAM;
    const bool control = hit.kind != HitKind::None && hit.kind != HitKind::LyricsList && !(hit.kind == HitKind::Tool && Tools::ToolHit::IsPlainArea(hit.index));
    return control || PillTakesClicks(x, settings) ? IDC_HAND : nullptr;
}

// Window thread only. The window has the mouse from a press to its release, so a drag or a swipe may leave the island.
class PointerInput {
   public:
    // A slider, the timeline or the ruler is in hand.
    bool Dragging() const { return press_ && press_->drag != Drag::No; }

    void Down(HWND hwnd, int x, int y) {
        // A click on the island while its menu is open only closes the menu.
        const bool menu = g_menu.Open();
        g_menu.Close();
        if (menu) return;
        if (g_store.keys.browsing) IslandKeys::Release();   // it is the pointer's turn

        SetCapture(hwnd);   // before the new press: one whose release never came, as when the screen is locked, is lost with this
        press_ = Press{.on = HitAt(x, y), .pill = g_onIsland.PillAt(static_cast<float>(x)), .x = x, .y = y, .at = GetTickCount64(), .seconds = NowSeconds()};
        press_->drag = DragOf(press_->on);
        if (press_->drag == Drag::Dial) {
            Tools::g_ui.dial.Press(static_cast<float>(x), press_->on.l, press_->on.r, Tools::TimerMinutes(), NowSeconds());
        } else if (press_->drag == Drag::Scrubber) {
            g_store.pointer.scrubDragFraction = std::max(0.0f, ScrubFractionAt(x));
            g_store.pointer.scrubbing = true;
        } else if (press_->drag != Drag::No) {
            Follow(x);
        }
        Show(x, y);
    }

    void Move(HWND hwnd, int x, int y) {
        TRACKMOUSEEVENT leave = {.cbSize = sizeof(leave), .dwFlags = TME_LEAVE, .hwndTrack = hwnd};
        TrackMouseEvent(&leave);
        // The speaker lies on its slider: a click on it mutes, but whoever drags from there means the slider.
        if (press_ && press_->on.kind == HitKind::Toggle && press_->on.index == Devices::ToggleHit::kMute && std::abs(x - press_->x) > GetSystemMetrics(SM_CXDRAG)) {
            if (const HitRegion* slider = RegionOf(g_store.hits.regions, {HitKind::Toggle, Devices::ToggleHit::kVolume})) press_->on = *slider, press_->drag = Drag::Volume, Show(x, y);
        }
        if (press_ && press_->drag != Drag::No) Follow(x);
        else Show(x, y);
    }

    void Leave() {
        g_store.pointer.hovered = Spot{};
        g_store.pointer.pressed = Spot{};
    }

    // Another window took the mouse: whatever was held is let go of where it is, and it was no click.
    void Lost() {
        const auto press = std::exchange(press_, std::nullopt);
        if (!press) return;   // our own ReleaseCapture
        if (press->drag == Drag::Volume || press->drag == Drag::Brightness) EndSlider();
        Tools::g_ui.dial.held = false;
        g_store.pointer.scrubbing = false;
        Leave();
    }

    void Up(int x, int y, const Settings& settings) {
        const auto press = std::exchange(press_, std::nullopt);
        if (!press) return;   // it was pressed somewhere else, or closed the menu
        ReleaseCapture();
        g_store.pointer.pressed = Spot{};
        g_store.keys.ready = true;
        g_store.keys.on = Spot{};
        const HitRegion hit = HitAt(x, y);
        if (press->drag != Drag::No) {
            LetGo(press->drag);
            Show(x, y);
        } else if (press->on.kind == HitKind::Tool) {
            if (Same(press->on, hit)) RunTool(hit, x, settings);
        } else if (g_onIsland.Covered() && Moved(*press, x, y, settings)) {
            if (FlickedAway(*press, x, y, settings)) g_onIsland.At(static_cast<float>(press->x)).Dismiss();
        } else if (const int step = Swipe(*press, x, y); step != 0) {
            if (ActiveTabCount(settings) > 1) StepIdleTab(step);
        } else if (!ClickPill(*press, x, settings)) {
            ClickControl(press->on, hit, x, y);
        }
    }

    // Enter on a button: what a click in the middle of it does.
    static void Click(const HitRegion& hit, const Settings& settings) {
        const int x = static_cast<int>((hit.l + hit.r) * 0.5f), y = static_cast<int>((hit.t + hit.b) * 0.5f);
        if (hit.kind == HitKind::Tool) RunTool(hit, x, settings);
        else ClickControl(hit, hit, x, y);
    }

   private:
    enum class Drag { No, Volume, Brightness, Dial, Scrubber };
    struct Press {
        HitRegion on;
        Drag drag = Drag::No;
        ShownPill pill;
        int x = 0, y = 0;
        ULONGLONG at = 0;
        double seconds = 0.0;   // the same by NowSeconds
    };

    static Drag DragOf(const HitRegion& hit) {
        switch (hit.kind) {
            case HitKind::Volume: return hit.index == 0 ? Drag::Volume : Drag::No;   // the other one is the room beside it
            case HitKind::Scrubber: return Drag::Scrubber;
            case HitKind::Tool: return hit.index == Tools::ToolHit::kDial ? Drag::Dial : Drag::No;
            case HitKind::Toggle:
                return hit.index == Devices::ToggleHit::kVolume ? Drag::Volume : hit.index == Devices::ToggleHit::kBrightness ? Drag::Brightness : Drag::No;
            default: return Drag::No;
        }
    }
    static bool Same(const HitRegion& a, const HitRegion& b) { return a.kind == b.kind && a.index == b.index; }

    // What lights up under the pointer. A control that is held stays pressed only while the pointer is on it.
    void Show(int x, int y) const {
        const HitRegion hit = HitAt(x, y);
        const Spot on{hit.kind, hit.index};
        g_store.pointer.hovered = on;
        g_store.pointer.pressed = press_ && press_->drag == Drag::No && Same(press_->on, hit) ? on : Spot{};
    }

    // The slider's level under the pointer. On the toggles, its round end is under the pointer, so it stops short of the edges.
    float Level(int x) const {
        const HitRegion& on = press_->on;
        const float end = on.kind == HitKind::Toggle ? (on.b - on.t) * 0.5f : 0.0f;
        return std::clamp((static_cast<float>(x) - on.l - end) / std::max(1.0f, on.r - on.l - 2.0f * end), 0.0f, 1.0f);
    }
    void Follow(int x) const {
        switch (press_->drag) {
            case Drag::Volume: Send(VolumeDragged{Level(x)}); break;
            case Drag::Brightness: Send(Devices::BrightnessDragged{static_cast<int>(std::lround(100.0f * Level(x)))}); break;
            case Drag::Dial:
                Tools::g_ui.dial.Move(static_cast<float>(x), NowSeconds());
                RequestFrame();
                break;
            // The bar and the times follow. The player only jumps when it is let go.
            case Drag::Scrubber:
                if (const float to = ScrubFractionAt(x); to >= 0.0f) g_store.pointer.scrubDragFraction = to;
                break;
            case Drag::No: break;
        }
    }
    static void EndSlider() {
        const auto state = CurrentState();
        if (state->audio->dragging) Send(VolumeDragged{state->audio->level.Shown(), true});
        if (state->devices->brightnessDrag) Send(Devices::BrightnessDragged{state->devices->brightness.Shown(), true});
    }
    static void LetGo(Drag drag) {
        if (drag == Drag::Dial) {
            if (const auto to = Tools::g_ui.dial.Release(NowSeconds())) Tools::SetTimerMinutes(*to);
        } else if (drag == Drag::Scrubber) {
            g_store.pointer.scrubbing = false;
            const float to = std::clamp<float>(g_store.pointer.scrubDragFraction, 0.0f, 1.0f);
            if (const auto state = CurrentState(); state->media->CanSeek()) Media::SeekTicks(static_cast<int64_t>(to * state->media->endTicks));
        } else {
            EndSlider();
        }
    }

    // To the next tab with a swipe up or to the left, or to the one before; 0 if it wasn't one.
    static int Swipe(const Press& press, int x, int y) {
        const int across = x - press.x, down = y - press.y;
        const int way = std::abs(down) > std::abs(across) ? down : across;
        if (GetTickCount64() - press.at >= 500 || std::abs(way) <= 40) return 0;
        return way > 0 ? -1 : 1;
    }

    // An alert is no larger than a finger is long, and mostly at the very edge of the screen, so this is less than a swipe.
    static float MovedEnough(const Settings& settings) { return 14.0f * SizeScale(settings); }
    static bool Moved(const Press& press, int x, int y, const Settings& settings) {
        return std::hypot(static_cast<float>(x - press.x), static_cast<float>(y - press.y)) >= MovedEnough(settings);
    }
    // Toward the edge of the screen that the island is at, from an alert that is still there.
    static bool FlickedAway(const Press& press, int x, int y, const Settings& settings) {
        const int away = AtBottom(settings.position) ? y - press.y : press.y - y;
        return static_cast<float>(away) >= MovedEnough(settings) && away > std::abs(x - press.x) && StillThere(press, press.x, *CurrentState(), settings);
    }

    static void RunTool(const HitRegion& hit, int x, const Settings& settings) {
        g_store.tabs.usedThere = true;
        if (Tools::ToolHit::IsTextField(hit.index)) {
            Tools::g_form.clickFraction = (static_cast<float>(x) - hit.l) / std::max(1.0f, hit.r - hit.l);
        }
        Tools::g_form.pickingByKeys = false;
        Tools::RunToolHit(hit.index, settings);
    }

    // Whether the pill under a click is still the one that was pressed, and there to be clicked. An alert can end while the
    // button is down, and the next one take its place; that one can't be meant either right after it has come up, as by the
    // second half of a double click. The clock and the music are one: both open onto the tabs.
    static bool StillThere(const Press& press, int x, const AppState& state, const Settings& settings) {
        constexpr double kTooSoon = 0.3;
        const ShownPill now = g_onIsland.PillAt(static_cast<float>(x));
        const ActivityProvider &was = ProviderFor(press.pill.kind), &pill = ProviderFor(now.kind);
        if (now != press.pill && !(was.HasTabs() && pill.HasTabs())) return false;
        return pill.Active(state, settings, NowSeconds()) && pill.Item(state) == now.item && (now.item <= 0.0 || press.seconds - now.item >= kTooSoon);
    }
    // What the pill does with a click wherever it lands. True when that is all.
    static bool ClickPill(const Press& press, int x, const Settings& settings) {
        const auto state = CurrentState();
        if (!StillThere(press, x, *state, settings)) return true;
        IslandStore::View& view = g_store.view;
        // A click does ask for the island to open, unless it is meant for an alert.
        if (ProviderFor(g_onIsland.kinds.front()).HasTabs() && std::exchange(Tools::g_ui.holdClosed, false)) {
            view.clickExpanded = true;
            return true;
        }
        const float at = static_cast<float>(x);
        const ActivityProvider& pill = g_onIsland.At(at);
        if (pill.OnClick(*state, settings, g_onIsland.IsBeside(at))) return true;
        if (settings.expandOnHover || view.pinnedExpanded || view.clickExpanded) return false;
        view.clickExpanded = true;
        return true;
    }

    // The controls act when they are let go of, over what was pressed.
    static void ClickControl(const HitRegion& on, const HitRegion& hit, int x, int y) {
        if (on.kind == HitKind::LyricLine && hit.kind == HitKind::LyricLine) return SeekToLine(on.index);   // they may scroll meanwhile
        if (!Same(on, hit)) return;
        switch (on.kind) {
            case HitKind::Toggle: Devices::RunToggleHit(on.index); break;
            case HitKind::WeatherSegment: Weather::mode = on.index; break;
            case HitKind::Stat: System::shown = on.index == System::kBack ? 0 : on.index >= System::kCells ? on.index - System::kCells + 1 : on.index; break;
            case HitKind::LyricsButton: Media::g_ui.lyricsOpen = !Media::g_ui.lyricsOpen; break;
            case HitKind::SourceSlot: PickSource(on.index, x, y); break;
            case HitKind::Transport:
                if (on.index == kSpeaker) Send(MuteToggled{});
                else Media::Press(static_cast<Media::Button>(on.index));
                break;
            case HitKind::MediaArt: Media::OpenRelevantApp(); break;
            default: break;   // the app's icon only opens the switcher, and that when the pointer is on it
        }
    }
    static void SeekToLine(int index) {
        Lyrics::g_browse.on = false;   // it is the current one now
        const auto state = CurrentState();
        const Lyrics::LyricsLines& lines = state->lyrics->lines;
        if (index >= 0 && static_cast<size_t>(index) < lines.size() && lines[index].timeMs >= 0) Media::SeekTicks(lines[index].timeMs * kTicksPerMs);
    }
    // "+N" opens the list of the rest.
    static void PickSource(int slot, int x, int y) {
        const Media::DockHit dock = Media::ResolveSourceDockSlot(slot);
        if (dock.overflow) {
            POINT at = {x, y};
            ClientToScreen(g_hwnd, &at);
            ShowMediaSourcePopup(at);
        } else if (dock.slot >= 0 && !dock.isActive) {
            Media::RequestMediaSource(dock.aumid);
        }
    }

    std::optional<Press> press_;
} g_pointerInput;

// Right-clicking the speaker or the volume slider picks the output instead. The slider stays open through the menu and a
// moment after, so the new device's volume glides in.
void OpenMenuAt(HWND hwnd, int x, int y, const Settings& settings) {
    const HitRegion hit = HitAt(x, y);
    POINT at = {x, y};
    ClientToScreen(hwnd, &at);
    if ((hit.kind == HitKind::Transport && hit.index == kSpeaker) || hit.kind == HitKind::Volume) {
        g_store.pointer.volumeHoldUntil = kForever;
        ShowAudioOutputPopup(at, [] { g_store.pointer.volumeHoldUntil = NowSeconds() + kVolumeStaysSec; });
    } else {
        ShowContextMenu(at, MenuUnder(hit, x, settings));
    }
}
