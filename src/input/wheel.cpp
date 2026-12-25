// The mouse wheel over the island.

constexpr ULONGLONG kWheelRestMs = 220;   // without a turn for this long, the next one is a new one
// Turns what the wheel sends into steps. A notch is one step, and the many small amounts of a touchpad add up to one.
class WheelSteps {
   public:
    // +1 up, -1 down, or 0 while there isn't enough for a step.
    int Take(int delta, ULONGLONG now) {
        // After a pause or the other way round, it starts anew.
        if (now - lastAt_ > kWheelRestMs || (sum_ != 0 && (delta > 0) != (sum_ > 0))) sum_ = 0;
        lastAt_ = now;
        sum_ += delta;
        if (std::abs(sum_) < WHEEL_DELTA) return 0;
        const int way = sum_ > 0 ? 1 : -1;
        // A wheel that spins freely, or a touchpad that runs on, would race through the tabs. One step waits, never more.
        const bool touchpad = std::abs(delta) < WHEEL_DELTA;
        if (now - steppedAt_ < (touchpad ? 200u : 85u)) {
            sum_ = way * WHEEL_DELTA;
            return 0;
        }
        steppedAt_ = now;
        sum_ = 0;
        return way;
    }

   private:
    int sum_ = 0;
    ULONGLONG lastAt_ = 0, steppedAt_ = 0;
};

// Up and down, or sideways. Fingers on a touchpad never move quite straight, so the way they began with counts until they rest.
class WheelWay {
   public:
    bool Take(bool sideways, ULONGLONG now) {
        if (now - lastAt_ > kWheelRestMs) sideways_ = sideways;
        if (sideways != sideways_) return false;
        lastAt_ = now;
        return true;
    }

   private:
    bool sideways_ = false;
    ULONGLONG lastAt_ = 0;
};

// It turned the tabs a moment ago, or the pointer hasn't moved since: over whatever else can be turned it only happened to
// get there.
bool WheelIsForTheTabs(int x, int y) {
    const auto& from = g_store.tabs.wheelFrom;
    return NowSeconds() - g_store.tabs.wheelAt < 0.6 || (from && from->x == x && from->y == y);
}
void NoteTabWheel(int x, int y) {
    g_store.tabs.wheelAt = NowSeconds();
    g_store.tabs.wheelFrom = POINT{x, y};
}

// The volume, over the player's speaker or slider or the one among the toggles, and the brightness above that.
bool TurnSlider(const HitRegion& hit, int delta, int x, int y) {
    const bool bright = hit.kind == HitKind::Toggle && hit.index == Devices::ToggleHit::kBrightness;
    const bool volume = hit.kind == HitKind::Volume || (hit.kind == HitKind::Transport && hit.index == kSpeaker) ||
                        (hit.kind == HitKind::Toggle && (hit.index == Devices::ToggleHit::kVolume || hit.index == Devices::ToggleHit::kMute));
    if ((!bright && !volume) || WheelIsForTheTabs(x, y)) return false;
    const auto state = CurrentState();
    if (bright) {
        static int s_rest = 0;   // the brightness goes by whole percents, and a touchpad by less
        s_rest += 2 * delta;
        const int by = s_rest / WHEEL_DELTA;
        s_rest -= by * WHEEL_DELTA;
        if (by != 0 && !state->devices->brightnessDrag) Send(Devices::BrightnessDragged{state->devices->brightness.Shown() + by, true});
    } else if (!state->audio->dragging) {
        if (hit.kind == HitKind::Transport) g_store.pointer.volumeHoldUntil = NowSeconds() + 0.5;   // its slider comes at once
        Send(VolumeDragged{state->audio->level.Shown() + 0.02f * static_cast<float>(delta) / WHEEL_DELTA, true});
    }
    return true;
}

// What it turns: the list or the lyrics under the pointer, a slider, the month, the dial or the number there, else the tabs. Sideways
// it is always the tabs.
void TurnWheel(int x, int y, int delta, bool sideways, const Settings& settings) {
    static WheelWay way;
    static WheelSteps steps, sideSteps;
    const ULONGLONG at = GetTickCount64();
    if (!way.Take(sideways, at)) return;
    if (sideways) {
        const int step = sideSteps.Take(delta, at);
        if (step == 0 || !TabsInSight()) return;
        NoteTabWheel(x, y);
        return StepIdleTab(step);   // to the right is the next one
    }
    const HitRegion hit = HitAt(x, y);
    if (TurnSlider(hit, delta, x, y)) return;
    if ((hit.kind == HitKind::LyricsList || hit.kind == HitKind::LyricLine) && !WheelIsForTheTabs(x, y) &&
        Lyrics::g_browse.By(-static_cast<float>(delta) / WHEEL_DELTA)) return;
    const int tool = hit.kind == HitKind::Tool ? hit.index : -1;
    ScrollList* list = Tools::ListUnder(tool);
    if (!list && hit.kind == HitKind::LyricsList && !WheelIsForTheTabs(x, y) && Lyrics::g_plainScroll.Max() > 0.0f) list = &Lyrics::g_plainScroll;
    if (list) return list->By(-static_cast<float>(delta) / WHEEL_DELTA * 46.0f);

    const int step = steps.Take(delta, at);
    if (step == 0) return;
    if (g_onIsland.Covered()) return;
    const bool form = Tools::OnToolForm() && CurrentTab(settings) == Tab::Control;   // Tab through the buttons has the keyboard too
    const bool number = form && Tools::g_form.Number(tool);
    if (tool >= 0 && CurrentTab(settings) == Tab::Control && Tools::g_ui.page == Tools::ToolPage::kDatePicker) {
        Tools::MovePickerMonth(-step);
    } else if (tool == Tools::ToolHit::kDial) {
        Tools::NudgeTimer(step);
    } else if (Tools::OnToolForm() && tool == Tools::ToolHit::kAmPm) {
        Tools::SwapHalf();
    } else if ((IslandKeys::active && form) || number) {
        Tools::g_form.Nudge(step, number ? tool : Tools::g_form.focus);
    } else if (TabsInSight()) {
        NoteTabWheel(x, y);
        StepIdleTab(-step, true);   // up is the tab before
    }
}
