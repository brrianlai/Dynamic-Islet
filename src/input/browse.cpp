// Going through the island's buttons with the keyboard, after a click on it: Tab and the arrows move, Enter or Space clicks,
// Page Up and Page Down turn the tabs, and Esc leaves the page and then hands the keyboard back.

// What Tab stops at, row by row, from what the last frame drew. Left out: what only opens under the pointer, and the
// lines of the lyrics.
std::vector<HitRegion> KeyStops() {
    const auto stops = [](const HitRegion& r) {
        switch (r.kind) {
            case HitKind::None: case HitKind::SourceBadge: case HitKind::SourceSlot: case HitKind::LyricLine: case HitKind::LyricsList: return false;
            case HitKind::Volume: return r.index == 0;
            case HitKind::Tool: return !Tools::ToolHit::IsPlainArea(r.index);
            default: return true;
        }
    };
    std::vector<HitRegion> left, order;
    for (const HitRegion& r : g_store.hits.regions) {
        if (stops(r) && RegionOf(g_store.hits.regions, {r.kind, r.index}) == &r) left.push_back(r);
    }
    // What lies on something else comes right after it.
    std::vector<HitRegion> parts;
    std::ranges::copy_if(left, std::back_inserter(parts), [](const HitRegion& r) { return r.partOf >= 0; });
    std::erase_if(left, [](const HitRegion& r) { return r.partOf >= 0; });
    while (!left.empty()) {
        const HitRegion top = *std::ranges::min_element(left, {}, &HitRegion::t);
        const auto here = [&](const HitRegion& r) { return std::min(r.b, top.b) - std::max(r.t, top.t) >= 0.5f * std::min(r.b - r.t, top.b - top.t); };
        std::vector<HitRegion> row;
        std::ranges::copy_if(left, std::back_inserter(row), here);
        std::erase_if(left, here);
        std::ranges::stable_sort(row, {}, &HitRegion::l);
        for (const HitRegion& r : row) {
            order.push_back(r);
            std::ranges::copy_if(parts, std::back_inserter(order), [&](const HitRegion& part) { return part.kind == r.kind && part.partOf == r.index; });
        }
    }
    // The toggles are two columns, read one after the other.
    if (!order.empty() && std::ranges::all_of(order, [](const HitRegion& r) { return r.kind == HitKind::Toggle; })) {
        const float middle = (std::ranges::min(order, {}, &HitRegion::l).l + std::ranges::max(order, {}, &HitRegion::r).r) * 0.5f;
        std::ranges::stable_partition(order, [middle](const HitRegion& r) { return r.l < middle; });
    }
    return order;
}
auto KeyStopNow(const std::vector<HitRegion>& stops) {
    const Spot on = g_store.keys.on;
    return std::ranges::find_if(stops, [&](const HitRegion& r) { return r.kind == on.kind && r.index == on.index; });
}
void PutKeysOn(const HitRegion& to) {
    if (g_store.keys.volume && !IsSpeaker(to.kind, to.index) && to.kind != HitKind::Volume) {
        g_store.keys.volume = false;
        g_store.pointer.volumeHoldUntil = 0.0;   // what is under the slider comes back at once
    }
    g_store.keys.on = Spot{to.kind, to.index};
    if (to.kind == HitKind::Tool) Tools::BringIntoSight(to.index);
}
// Goes round. With nowhere to come from, it begins at the first, or going back at the last.
void StepKeyFocus(int by) {
    const std::vector<HitRegion> stops = KeyStops();
    if (stops.empty() || !KeysMoveNow()) return;
    const int count = static_cast<int>(stops.size());
    const auto now = KeyStopNow(stops);
    const int at = now == stops.end() ? (by > 0 ? -1 : count) : static_cast<int>(now - stops.begin());
    PutKeysOn(stops[static_cast<size_t>((at + by + count) % count)]);
}
void StepKeyRow(int way) {
    const std::vector<HitRegion> stops = KeyStops();
    const auto now = KeyStopNow(stops);
    if (now == stops.end()) return StepKeyFocus(way);
    if (!KeysMoveNow()) return;
    const HitRegion* best = nullptr;
    float least = 1e9f;
    for (const HitRegion& r : stops) {
        const float down = static_cast<float>(way) * ((r.t + r.b) - (now->t + now->b)) * 0.5f, across = std::fabs((r.l + r.r) - (now->l + now->r)) * 0.5f;
        if (down < 0.5f * std::min(r.b - r.t, now->b - now->t)) continue;
        if (const float away = 2.0f * down + across; away < least) least = away, best = &r;
    }
    if (best) PutKeysOn(*best);
}
// The arrows on a slider, the timeline, and the ruler; on the speaker, up and down. False: there is nothing to move.
bool NudgeWithKeys(const Spot& on, int by, bool upright) {
    const auto state = CurrentState();
    const bool speaker = upright && IsSpeaker(on.kind, on.index);
    if (speaker) g_store.pointer.volumeHoldUntil = NowSeconds() + kVolumeStaysSec;   // its slider shows meanwhile
    const Slider slider = SliderOf(on.kind, on.index);
    if (speaker || slider == Slider::Volume) {
        Send(VolumeDragged{std::clamp(state->audio->level.Shown() + 0.05f * static_cast<float>(by), 0.0f, 1.0f), true});
    } else if (slider == Slider::Brightness) {
        Send(Devices::BrightnessDragged{std::clamp(state->devices->brightness.Shown() + 5 * by, 0, 100), true});
    } else if (on.kind == HitKind::Scrubber && state->media->CanSeek()) {
        Media::SeekTicks(std::clamp<int64_t>(static_cast<int64_t>((ShownPositionSec(*state->media) + 5.0 * by) * kTicksPerSecond), 0, state->media->endTicks));
    } else if (on.kind == HitKind::Tool && on.index == Tools::ToolHit::kDial) {
        Tools::NudgeTimer(by);
    } else {
        return false;
    }
    return true;
}
// Space, where it has nothing to click: plays or pauses on the player.
bool CanPlayPause(const AppState& state, const Settings& settings) { return state.media->available && CurrentTab(settings) == Tab::Media; }
bool PlayPauseWithKeys(const Settings& settings) {
    if (!CanPlayPause(*CurrentState(), settings)) return false;
    Media::Press(Media::Button::PlayPause);
    return true;
}
// The mouse's back button and Esc leave a page inside a tab. False if it is on none.
bool LeavePage(const Settings& settings) {
    if (!g_store.view.open || g_onIsland.Covered()) return false;
    const TabProvider* page = ProviderFor(CurrentTab(settings));
    if (!page || !page->CanGoBack()) return false;
    page->GoBack();
    RequestFrame();
    return true;
}

void ClickWithKeys(const Settings& settings) {
    const std::vector<HitRegion> stops = KeyStops();
    const auto now = KeyStopNow(stops);
    if (now == stops.end()) return;
    // Enter on the speaker opens the slider, as pointing at it does. Tab goes on to the slider, and Enter again mutes.
    if (IsSpeaker(now->kind, now->index) && !g_store.keys.volume) {
        g_store.keys.volume = true;
        return;
    }
    const MenuGoesUnder place(*now);
    PointerInput::Click(*now, settings);
}
void BrowseKey(WPARAM key, bool ctrl, bool shift, bool again, const Settings& settings) {
    const Spot on = g_store.keys.on;
    switch (key) {
        case VK_TAB: return ctrl ? StepIdleTab(shift ? -1 : 1) : StepKeyFocus(shift ? -1 : 1);
        case VK_PRIOR: return StepIdleTab(-1);
        case VK_NEXT: return StepIdleTab(1);
        case VK_LEFT:
        case VK_RIGHT:
            if (!NudgeWithKeys(on, key == VK_RIGHT ? 1 : -1, false)) StepKeyFocus(key == VK_RIGHT ? 1 : -1);
            return;
        case VK_UP:
        case VK_DOWN:
            if (on.kind == HitKind::Scrubber || !NudgeWithKeys(on, key == VK_UP ? 1 : -1, true)) StepKeyRow(key == VK_DOWN ? 1 : -1);
            return;
        case VK_RETURN:
        case VK_SPACE:
            if (again || (key == VK_SPACE && (on.kind == HitKind::None || on.kind == HitKind::Scrubber || on.kind == HitKind::Volume) && PlayPauseWithKeys(settings))) return;
            ClickWithKeys(settings);
            return;
        case VK_ESCAPE:
            if (!LeavePage(settings)) IslandKeys::Release();
            return;
    }
}
// Tab was pressed while the app in front still had the keyboard.
void StartBrowsing(int by) {
    g_store.keys.held = g_store.keys.volume = false;
    IslandKeys::Take();
    g_store.keys.browsing = IslandKeys::active.Value();
    if (g_store.keys.browsing) StepKeyFocus(by);
}
// The shortcut opens the island with the keyboard on it, and closes it again. Nothing happens while the island is out of
// sight, or has an alert or its menu up.
void OpenOrCloseWithKeys() {
    IslandStore::View& view = g_store.view;
    if (!g_hwnd) return;
    RefreshForegroundSuppression(g_hwnd);
    const bool blocked = view.manuallyHidden || view.screenOff || (view.isFullscreen && !view.fullscreenOverrideVisible) || g_onIsland.Covered();
    switch (DecideExpansionShortcut(g_menu.Open(), view.shortcutExpanded, IslandKeys::active, blocked)) {
        case ExpansionShortcut::Ignore: return;
        case ExpansionShortcut::Close:
            view.clickExpanded = false;
            view.openUntil = 0.0;
            Tools::g_ui.holdClosed = true;   // do not immediately reopen under the pointer
            IslandKeys::Release();
            return;
        case ExpansionShortcut::Open: break;
    }
    g_store.keys.held = g_store.keys.volume = false;
    g_store.keys.on = Spot{};   // Tab begins at the first button
    if (IslandKeys::TakeForShortcut()) Tools::g_ui.holdClosed = false;
}
