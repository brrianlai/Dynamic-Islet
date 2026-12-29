// The timer: its page, and its card.
namespace Tools {

class TimerPage : ToolPart {
   public:
    using ToolPart::ToolPart;

    // What is left, or the length it starts with. A click beside the button opens it.
    void DrawTimerCard(const State& tools, IslandUI::Ui& ui, const Box& card, bool live) {
        const TimerState& t = tools.timer;
        const bool on = kit_.LiveTimer(tools), paused = t.phase == TimerState::Phase::Paused;
        const float lit = kit_.Mix(kMixTimerBadge, on), dim = kit_.Mix(kMixPaused, paused);
        const std::wstring time = FormatDuration(t.Remaining(ToolClock::now()) + (on ? ToolMs(999) : ToolMs(0)));
        const std::wstring note = !on ? L"Ready" : paused ? L"Paused" : !t.message.empty() ? t.message : L"Running";
        state_.Step(note, !on ? 0 : paused ? 1 : 2);
        kit_.DrawCard(ui, ToolHit::kTimer, FluentGlyphs::kTimer, card, {L"Timer", time, note, kit_.CardTimeSize(time)}, lit,
                      SystemColor::A(IslandUI::Mix(IslandUI::White(Ink::kPrimary), SystemColor::kOrange, lit), 1.0f - 0.35f * dim * lit), live, state_);
        kit_.CardButton(ToolHit::kTimerStart, card, lit, kit_.Mix(kMixTimerRuns, t.phase == TimerState::Phase::Running), live);
    }
    void DrawTimerPage(const State& tools, IslandUI::Ui& ui, bool live) {
        const TimerState& t = tools.timer;
        const TimerDial& dial = g_ui.dial;
        const auto tnow = ToolClock::now();
        const bool idle = t.phase == TimerState::Phase::Idle, paused = t.phase == TimerState::Phase::Paused;
        const float note = idle ? 0.0f : IslandUI::WidthOf(ui, timerNote_, 12.0f, DWRITE_FONT_WEIGHT_MEDIUM) + (timerNote_ == kPausedNote ? 0.0f : kBellRoom);
        kit_.BackButton(ui, t.message.empty() ? L"Timer" : t.message.c_str(), live, 0, note + 12.0f);
        const float going = kit_.Mix(kMixTimer, !idle), dim = kit_.Mix(kMixPaused, paused);
        // While the dial is dragged, everything shows the minute it is on.
        const ToolMs remaining = dial.held && dial.dragged
            ? ToolMs(std::llround(std::clamp(std::round(dial.minutes), 1.0f, dial.Most())) * 60000)
            : t.Remaining(tnow);

        // The time follows the ruler, minute by minute, until that comes to rest. Before it starts, a click on it is
        // for typing a length.
        const bool dragged = dial.held && dial.dragged;
        const float length = static_cast<float>(remaining.count()) / 60000.0f, at = StepDial(length);
        const ToolMs shown = dragged ? ToolMs(std::llround(std::clamp(std::round(at), 1.0f, dial.Most())) * 60000)
                                     : OnItsWay(remaining, at, end_);
        const std::wstring text = FormatDuration(shown + (idle || dragged ? ToolMs(0) : ToolMs(999)));
        const float over = idle ? kit_.Hover(ToolHit::kCustom) : 0.0f;
        kit_.BigTime(ui, text, SystemColor::A(IslandUI::Mix(IslandUI::White(0.92f + 0.08f * over), SystemColor::kOrange, going), 1.0f - 0.35f * dim));
        if (live && idle) core_.AddHit(HitKind::Tool, ToolHit::kCustom, Box{kPage.left - 4.0f, kTimeY - 22.0f, kPage.left + 128.0f, kTimeY + 22.0f});

        if (idle) fresh_ = true;
        if (going > 0.01f) {
            if (!idle && std::exchange(fresh_, false)) ends_.Enter();   // a new timer: its end rolls in, not after the last one's note
            const std::wstring before = timerNote_;
            if (!idle) {
                timerNote_ = kPausedNote;
                if (!paused) {
                    const auto settings = CurrentSettings();
                    endMs_ = SteadyEnd(endMs_, UnixNowTicks() / kTicksPerMs + remaining.count());
                    timerNote_ = FormatIslandTime(LocalFromUnix(endMs_ / 1000), settings->clockFollowSystem, settings->use24HourClock, false);
                }
            }
            const D2D1_COLOR_F ink = SystemColor::A(SystemColor::kSecondaryLabel, going);
            // Another time replaces the old one at once; only "Paused" and the time fade into each other.
            if (std::wstring& there = kit_.swaps_[kSwapNote].text; there == before && before != kPausedNote && timerNote_ != kPausedNote) there = timerNote_;
            ends_.Step(timerNote_, TimeStyle(*CurrentSettings()) * 2 + paused);   // pausing rolls it, as another time style does
            kit_.HeaderNote(ui, timerNote_, DWRITE_FONT_WEIGHT_MEDIUM, 130.0f, ink, ends_);
            DrawEndBell(ui, ink);
        }

        // Cancel, and start, pause or carry on. A ring around the second one empties as the time runs out.
        const float run = kit_.Mix(kMixTimerRuns, t.phase == TimerState::Phase::Running);
        if (going > 0.01f) {
            DrawFaded(core_, going, 10.0f * (1.0f - going), [&] {
                const Pushed a = kit_.RoundButton(ToolHit::kTimerReset, kOther, kRound, IslandUI::White(Fill::kButton), live && !idle);
                kit_.Icon(FluentGlyphs::kDismiss, kOther, 21.0f * a.size, IslandUI::White(a.alpha));
            });
        }
        const Pushed b = kit_.RoundButton(ToolHit::kTimerStart, kMain, kRound - 5.0f * going, SystemColor::A(SystemColor::kOrange, 1.0f - 0.70f * run), live);
        kit_.PlayPause(kMain, (0.87f - 0.12f * going) * b.size, run,
                       SystemColor::A(IslandUI::Mix(IslandUI::Black(Ink::kOnTint), SystemColor::kOrange, run), b.alpha));
        const float frac = idle || dragged || t.total.count() <= 0 ? 1.0f : std::clamp(static_cast<float>(remaining.count()) / t.total.count(), 0.0f, 1.0f);
        if (std::fabs(ring_ - frac) > 0.012f) ring_.To(frac, 0.5f);
        else ring_ = frac;
        if (going > 0.01f) {
            kit_.DrawRing(kMain, kRound - 1.5f, 3.0f, 1.0f, SystemColor::A(SystemColor::kOrange, Tint::kTrack * going));
            kit_.DrawRing(kMain, kRound - 1.5f, 3.0f, std::clamp<float>(ring_, 0.0f, 1.0f), SystemColor::A(SystemColor::kOrange, going * (1.0f - 0.45f * dim)));
        }

        DrawDial(ui, at, 1.0f - 0.45f * dim, live);

        // Lengths to pick from and one to type, which is lit for any that isn't among the others. While it runs, ways
        // to give it more time instead.
        if (idle) length_ = remaining;   // on its way out the row stays as it was
        const float way = std::clamp(row_.To(idle ? 0.0f : 1.0f, Springs::kSlide.response), 0.0f, 1.0f), drop = Shift(16.0f);
        DrawFaded(core_, 1.0f - SmoothStep01(way / 0.42f), 0.0f, [&] { DrawLengths(ui, length_, live && idle); }, drop * way);
        DrawFaded(core_, SmoothStep01((way - 0.38f) / 0.5f), 0.0f, [&] {
            for (int k = 0; k < 3; ++k) {
                kit_.PillButton(ui, ToolHit::kAddFirst + k, Cell(kLastRow, 3, 1, k, kApart), std::format(L"+{} min", kAddMin[k]), IslandUI::White(Ink::kPrimary), live && !idle);
            }
        }, drop * (1.0f - way));
        if (t.phase == TimerState::Phase::Running) KeepAnimatingGently();
    }

    void DrawLengths(IslandUI::Ui& ui, ToolMs length, bool live) {
        constexpr int kCount = ToolHit::kPresetCount + 1;
        int picked = 0;
        while (picked < ToolHit::kPresetCount && length != std::chrono::minutes(kTimerPresetsMin[picked])) ++picked;
        const Box row = kLastRow.Inset(2.0f, 2.0f), first = Cell(row, kCount, 1, 0);
        kit_.FillPill(kLastRow, IslandUI::White(Fill::kCard));
        const float at = std::clamp(picked_.To(static_cast<float>(picked), Springs::kPick), 0.0f, static_cast<float>(kCount - 1));
        kit_.FillPill(first.Moved(first.W() * at, 0.0f), SystemColor::A(SystemColor::kOrange, Tint::kSelected));
        for (int k = 0; k < kCount; ++k) {
            const bool custom = k == ToolHit::kPresetCount;
            const int id = custom ? ToolHit::kCustom : ToolHit::kPresetFirst + k;
            const Box box = Cell(row, kCount, 1, k);
            const float on = kit_.Mix(id * 4 + 2, k == picked), over = kit_.Hover(id) * (1.0f - on);
            if (over > 0.003f) kit_.FillPill(box, IslandUI::White(Fill::kHover * over));
            const D2D1_COLOR_F ink = IslandUI::Mix(IslandUI::Mix(SystemColor::kSecondaryLabel, IslandUI::White(Ink::kPrimary), over), SystemColor::kOrange, on);
            kit_.Label(ui, custom ? std::wstring(L"Custom") : std::format(L"{} min", kTimerPresetsMin[k]), 12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, box,
                       SystemColor::A(ink, 1.0f - Ink::kPressed * kit_.Press(id)), DWRITE_TEXT_ALIGNMENT_CENTER);
            if (live) core_.AddHit(HitKind::Tool, id, box.Inset(0.0f, -2.0f), 0, RenderCore::Pill(box));
        }
    }

    // A bell before the time the timer ends at. It rolls with that time, out for "Paused" and back in.
    void DrawEndBell(IslandUI::Ui& ui, const D2D1_COLOR_F& ink) {
        const float y = kit_.OnLine(ui, kHeader.Center().y, 15.0f, 12.0f);
        const auto bell = [&](const std::wstring& note, float alpha, float dy) {
            if (note.empty() || note == kPausedNote) return;
            const float x = kHeader.right - IslandUI::WidthOf(ui, note, 12.0f, DWRITE_FONT_WEIGHT_MEDIUM) - kBellRoom + 0.5f * kBell;
            kit_.Icon(FluentGlyphs::kReminder, {x, y + dy}, kBell, SystemColor::A(ink, alpha));
        };
        if (ends_.Rolls()) ends_.Draw(12.0f, bell);
        else bell(timerNote_, 1.0f, 0.0f);
    }

    // When the timer ends, in Unix milliseconds. It is added up from two clocks that don't step together, so a small
    // difference is not a new end: near a new minute, the time would go back and forth.
    static int64_t SteadyEnd(int64_t kept, int64_t end) { return std::abs(end - kept) > 500 ? end : kept; }

    // What the time says with minute `at` under the line, until the ruler has come to `remaining`. The ruler gives a
    // little at its ends, but there are no such minutes.
    static ToolMs OnItsWay(ToolMs remaining, float at, float end) {
        const float length = static_cast<float>(remaining.count()) / 60000.0f;
        return std::clamp(remaining + ToolMs(std::llround(at - length) * 60000), std::min(remaining, ToolMs(60000)), std::max(remaining, ToolMs(std::llround(end) * 60000)));
    }
    // The minute under the line, on its way to `minutes` or to where it is dragged.
    float StepDial(float minutes) {
        const TimerDial& dial = g_ui.dial;
        const bool dragged = dial.held && dial.dragged;
        const float level = (dragged ? dial.minutes : minutes) / TimerDial::kSpan;
        // It glides to where it was sent. The countdown moves it too little in a frame to need that.
        if (!dragged && std::fabs(level - dial_.shown.value) < 0.002f) dial_.Snap(level);
        dial_.Glide(level, dragged);
        const float at = std::max(0.0f, dial_.shown.value * TimerDial::kSpan);
        // The ruler ends at two hours, or where a longer timer does. It stays that long until it has glided back.
        const float end = std::max(TimerDial::kMost, std::ceil(dragged ? dial.Most() : minutes));
        end_ = dragged || std::fabs(at - minutes) < 0.1f ? end : std::max(end_, end);
        return at;
    }
    // The ticks up to the line are orange. The ruler fades out at both ends.
    void DrawDial(IslandUI::Ui& ui, float at, float strong, bool live) {
        const TimerDial& dial = g_ui.dial;
        const float start = TimerDial::Start(at);
        const Box ruler{kPage.left, 116.0f, kPage.right, 128.0f};
        const float px = ruler.W() / TimerDial::kSpan, needle = ruler.Center().x, over = std::max(kit_.Hover(ToolHit::kDial), dial.held ? 1.0f : 0.0f);
        const int from = std::max(0, static_cast<int>(std::ceil(start)));
        const int to = static_cast<int>(std::floor(std::min(start + TimerDial::kSpan, end_)));
        {
            const RenderCore::CutOut gap(core_, Box{needle - 4.5f, ruler.top - 1.0f, needle + 4.5f, ruler.bottom + 1.0f}, 0.0f);   // keeps the line clear of the ticks
            for (int m = from; m <= to; ++m) {
                const float x = ruler.left + (static_cast<float>(m) - start) * px;
                const float a = strong * SmoothStep01(std::min(x - ruler.left, ruler.right - x) / 40.0f);
                const bool five = m % 5 == 0;
                // Square ends: on a line this thin, round ones fall on one side of a pixel, and it seems to lean.
                core_.FillRound(Box{x - 0.75f, ruler.bottom - (five ? 12.0f : 8.0f), x + 0.75f, ruler.bottom}, 0.0f,
                         static_cast<float>(m) <= at + 0.01f ? SystemColor::A(SystemColor::kOrange, a) : IslandUI::White((five ? 0.45f : 0.22f) * (1.0f + 0.35f * over) * a));
                if (five) {
					const TextCache::Row textRow(this, m);
                    kit_.Label(ui, std::to_wstring(m), 10.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, Around({x, ruler.top - 8.5f}, 14.0f, 7.0f),
                               SystemColor::A(SystemColor::kSecondaryLabel, a), DWRITE_TEXT_ALIGNMENT_CENTER, true);
                }
            }
        }
        kit_.FillPill(Box{needle - 1.5f, ruler.top - 2.0f, needle + 1.5f, ruler.bottom + 2.0f}, IslandUI::White(0.45f + 0.55f * strong));
        if (live) core_.AddHit(HitKind::Tool, ToolHit::kDial, Box{ruler.left, ruler.top - 15.0f, ruler.right, ruler.bottom + 5.0f},
                               0, RenderCore::Outline{Box{ruler.left, ruler.top - 15.0f, ruler.right, ruler.bottom + 1.0f}, 9.0f});
    }

    std::optional<std::wstring_view> EndRollingFrom() const {
        if (ends_.Rolls()) return ends_.Before();
        return std::nullopt;
    }

   private:
    RollingText ends_;   // the note at the top: the time the timer ends at, or "Paused"
    static constexpr const wchar_t* kPausedNote = L"Paused";
    static constexpr float kBell = 13.0f, kBellRoom = kBell + 3.0f;   // the icon, and with the space after it
    int64_t endMs_ = 0;
    bool fresh_ = false;   // the page has been without a timer since its note last showed
    Animated ring_ = 1.0f;   // as drawn
    std::wstring timerNote_;   // kept while it fades out
    RollingText state_;        // on the card: ready, running, or paused
    Animated picked_;   // where the orange is, in lengths
    SliderGlide dial_;
    float end_ = TimerDial::kMost;   // its last minute
    ToolMs length_{0};   // as the row of lengths shows it
    Animated row_;       // 0 the lengths .. 1 the ways to give it more time
};

}
