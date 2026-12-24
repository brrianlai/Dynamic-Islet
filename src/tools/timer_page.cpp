// The timer: its page, and its card among the others.
namespace Tools {

class TimerPage : ToolPart {
   public:
    using ToolPart::ToolPart;

    // The timer: what is left, or the length it starts with. A click beside the button opens it.
    void DrawTimerCard(const State& tools, IslandUI::Ui& ui, const Box& card, bool live) {
        const TimerState& t = tools.timer;
        const bool on = kit_.LiveTimer(tools), paused = t.phase == TimerState::Phase::Paused;
        const float lit = kit_.Mix(kMixTimerBadge, on), dim = kit_.Mix(kMixPaused, paused);
        const std::wstring time = FormatDuration(t.Remaining(ToolClock::now()) + (on ? ToolMs(999) : ToolMs(0)));
        const std::wstring note = !on ? L"Ready" : paused ? L"Paused" : !t.message.empty() ? t.message : L"Running";
        kit_.DrawCard(ui, ToolHit::kTimer, FluentGlyphs::kTimer, card, {L"Timer", time, note, kit_.CardTimeSize(time)}, lit,
                      SystemColor::A(kit_.Between(IslandUI::White(Ink::kPrimary), SystemColor::kOrange, lit), 1.0f - 0.35f * dim * lit), live);
        kit_.CardButton(ToolHit::kTimerStart, card, lit, kit_.Mix(kMixTimerRuns, t.phase == TimerState::Phase::Running), live);
    }
    void DrawTimerPage(const State& tools, IslandUI::Ui& ui, double, bool live) {
        const TimerState& t = tools.timer;
        const TimerDial& dial = g_ui.dial;
        const auto tnow = ToolClock::now();
        const bool idle = t.phase == TimerState::Phase::Idle, paused = t.phase == TimerState::Phase::Paused;
        // A long name gets what the note at the right leaves.
        const float note = idle ? 0.0f : IslandUI::WidthOf(ui, timerNote_, 12.0f, DWRITE_FONT_WEIGHT_MEDIUM);
        kit_.BackButton(ui, idle || t.message.empty() ? L"Timer" : t.message.c_str(), live, 0, note + 12.0f);
        const float going = kit_.Mix(kMixTimer, !idle), dim = kit_.Mix(kMixPaused, paused);
        // While the dial is dragged everything shows the minute it is on.
        const ToolMs remaining = dial.held && dial.dragged
            ? ToolMs(std::llround(std::clamp(std::round(dial.minutes), 1.0f, dial.Most())) * 60000)
            : t.Remaining(tnow);

        // The time. Before it starts, a click on it is for typing a length.
        const std::wstring text = FormatDuration(remaining + (idle || (dial.held && dial.dragged) ? ToolMs(0) : ToolMs(999)));
        const float over = idle ? kit_.Hover(ToolHit::kCustom) : 0.0f;
        kit_.BigTime(ui, text, SystemColor::A(kit_.Between(IslandUI::White(0.92f + 0.08f * over), SystemColor::kOrange, going), 1.0f - 0.35f * dim));
        if (live && idle) core_.AddHit(HitKind::Tool, ToolHit::kCustom, Box{kPage.left - 4.0f, kTimeY - 22.0f, kPage.left + 128.0f, kTimeY + 22.0f});

        // At the right, when it ends.
        if (going > 0.01f) {
            if (!idle) {
                timerNote_ = L"Paused";
                if (!paused) {
                    const auto settings = CurrentSettings();
                    const SYSTEMTIME end = LocalFromUnix(UnixNowSeconds() + (remaining.count() + 999) / 1000);
                    timerNote_ = L"Ends at " + FormatIslandTime(end, settings->clockFollowSystem, settings->use24HourClock, false);
                }
            }
            const D2D1_COLOR_F ink = SystemColor::A(SystemColor::kSecondaryLabel, going);
            // Another time is put in place at once; only "Paused" and the time fade into each other.
            if (std::wstring& shown = kit_.swaps_[kSwapNote].text; shown.starts_with(L"Ends") && timerNote_.starts_with(L"Ends")) shown = timerNote_;
            kit_.SwapLabel(ui, kSwapNote, timerNote_, 12.0f, DWRITE_FONT_WEIGHT_MEDIUM, kHeader.Right(130.0f), ink, DWRITE_TEXT_ALIGNMENT_TRAILING);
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
                       SystemColor::A(kit_.Between(IslandUI::Black(0.9f), SystemColor::kOrange, run), b.alpha));
        const float frac = idle || (dial.held && dial.dragged) || t.total.count() <= 0 ? 1.0f : Clamp(static_cast<float>(remaining.count()) / t.total.count(), 0.0f, 1.0f);
        if (std::fabs(ring_ - frac) > 0.012f) ring_.To(frac, 0.5f);
        else ring_ = frac;
        if (going > 0.01f) {
            kit_.DrawRing(kMain, kRound - 1.5f, 3.0f, 1.0f, SystemColor::A(SystemColor::kOrange, Tint::kTrack * going));
            kit_.DrawRing(kMain, kRound - 1.5f, 3.0f, Clamp(ring_, 0.0f, 1.0f), SystemColor::A(SystemColor::kOrange, going * (1.0f - 0.45f * dim)));
        }

        DrawDial(ui, static_cast<float>(remaining.count()) / 60000.0f, 1.0f - 0.45f * dim, live);

        // Lengths to start with and one to type, spread out evenly. That one is lit for a length that isn't among the others.
        // While it runs, ways to give it more time.
        const Box words{kPage.left, 143.0f, kPage.right, 167.0f};
        if (going < 0.99f) {
            constexpr int kWords = ToolHit::kPresetCount + 1;
            std::wstring names[kWords];
            float wide[kWords], left = words.left, all = 0.0f;
            const auto isPreset = [&](int k) { return remaining == std::chrono::minutes(kTimerPresetsMin[k]); };
            bool any = false;
            for (int k = 0; k < kWords; ++k) {
                const bool custom = k == ToolHit::kPresetCount;
                names[k] = custom ? std::wstring(L"Custom") : std::format(L"{} min", kTimerPresetsMin[k]);
                any |= !custom && isPreset(k);
                all += wide[k] = IslandUI::WidthOf(ui, names[k], 12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD);
            }
            const float gap = (words.W() - all) / static_cast<float>(kWords - 1);
            for (int k = 0; k < kWords; ++k) {
                const bool custom = k == ToolHit::kPresetCount;
                const int id = custom ? ToolHit::kCustom : ToolHit::kPresetFirst + k;
                const float picked = kit_.Mix(id * 4 + 2, idle && (custom ? !any : isPreset(k)));
                kit_.Word(ui, id, Box{left - gap * 0.4f, words.top, left + wide[k] + gap * 0.4f, words.bottom}, names[k], DWRITE_TEXT_ALIGNMENT_CENTER,
                          kit_.Between(SystemColor::kSecondaryLabel, SystemColor::kOrange, picked), live && idle, 1.0f - going);
                left += wide[k] + gap;
            }
        }
        if (going > 0.01f) {
            for (int k = 0; k < 3; ++k) {
                kit_.Word(ui, ToolHit::kAddFirst + k, Cell(words, 3, 1, k), std::format(L"+{} min", kAddMin[k]), DWRITE_TEXT_ALIGNMENT_CENTER, IslandUI::White(Ink::kPrimary), live && !idle, going);
            }
        }
        if (t.phase == TimerState::Phase::Running) KeepAnimatingGently();
    }

    // The ticks up to the line in the middle are orange. The ruler fades out at both ends.
    void DrawDial(IslandUI::Ui& ui, float minutes, float strong, bool live) {
        const TimerDial& dial = g_ui.dial;
        const bool dragged = dial.held && dial.dragged;
        const float level = (dragged ? dial.minutes : minutes) / TimerDial::kSpan;
        // It glides to where it was sent. The countdown moves it too little in a frame to need that.
        if (!dragged && std::fabs(level - dial_.shown.value) < 0.002f) dial_.Snap(level);
        dial_.Glide(level, dragged);
        const float at = std::max(0.0f, dial_.shown.value * TimerDial::kSpan), start = TimerDial::Start(at);
        const Box ruler{kPage.left, 122.0f, kPage.right, 136.0f};
        const float px = ruler.W() / TimerDial::kSpan, needle = ruler.Centre().x, over = std::max(kit_.Hover(ToolHit::kDial), dial.held ? 1.0f : 0.0f);
        const int from = std::max(0, static_cast<int>(std::ceil(start)));
        const int to = static_cast<int>(std::floor(std::min(start + TimerDial::kSpan, std::max(TimerDial::kMost, std::ceil(at)))));
        for (int m = from; m <= to; ++m) {
            const float x = ruler.left + (static_cast<float>(m) - start) * px;
            const float a = strong * SmoothStep01(std::min(x - ruler.left, ruler.right - x) / 40.0f);
            const bool five = m % 5 == 0;
            // Square ends: on a line this thin round ones fall on one side of a pixel, and it seems to lean.
            core_.FillRound(Box{x - 0.75f, ruler.bottom - (five ? 14.0f : 9.0f), x + 0.75f, ruler.bottom}, 0.0f,
                     static_cast<float>(m) <= at + 0.01f ? SystemColor::A(SystemColor::kOrange, a) : IslandUI::White((five ? 0.45f : 0.22f) * (1.0f + 0.35f * over) * a));
            if (five) {
                kit_.Label(ui, std::to_wstring(m), 10.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, Around({x, ruler.top - 11.0f}, 14.0f, 7.0f),
                           SystemColor::A(SystemColor::kSecondaryLabel, a), DWRITE_TEXT_ALIGNMENT_CENTER, true);
            }
        }
        // The line, with a little black around it to keep it clear of the ticks.
        core_.target_->FillRectangle(Box{needle - 4.5f, ruler.top - 1.0f, needle + 4.5f, ruler.bottom + 1.0f}, core_.AcquireBrush(IslandUI::Black(1.0f)));
        kit_.FillPill(Box{needle - 1.5f, ruler.top - 3.0f, needle + 1.5f, ruler.bottom + 4.0f}, IslandUI::White(0.45f + 0.55f * strong));
        if (live) core_.AddHit(HitKind::Tool, ToolHit::kDial, Box{ruler.left, ruler.top - 18.0f, ruler.right, ruler.bottom + 7.0f},
                               0, RenderCore::Outline{Box{ruler.left, ruler.top - 18.0f, ruler.right, ruler.bottom + 1.0f}, 9.0f});
    }

   private:
    Animated ring_ = 1.0f;   // how full the timer's ring is drawn
    std::wstring timerNote_;   // kept while it fades out
    SliderGlide dial_;   // the ruler glides to where it was sent
};

}  // namespace Tools
