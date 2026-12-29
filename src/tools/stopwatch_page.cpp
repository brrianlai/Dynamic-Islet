// The stopwatch: its page with the laps, and its card.
namespace Tools {

class StopwatchPage : ToolPart {
   public:
    using ToolPart::ToolPart;

    void DrawStopwatchCard(const State& tools, IslandUI::Ui& ui, const Box& card, bool live) {
        const StopwatchState& s = tools.stopwatch;
        const bool on = s.Active();
        const float lit = kit_.Mix(kMixStopwatchBadge, on), runs = kit_.Mix(kMixStopwatchRuns, s.running);
        const std::wstring time = FormatDuration(s.Elapsed(ToolClock::now()));
        const std::wstring note = !on ? L"Ready" : !s.running ? L"Paused" : s.laps.empty() ? L"Running" : Laps(s.laps.size() + 1);
        state_.Step(note, !on ? 0 : !s.running ? 1 : 2);
        kit_.DrawCard(ui, ToolHit::kStopwatch, FluentGlyphs::kStopwatch, card, {L"Stopwatch", time, note, kit_.CardTimeSize(time)}, lit,
                      SystemColor::A(IslandUI::Mix(IslandUI::White(Ink::kPrimary), SystemColor::kOrange, lit), 1.0f - 0.35f * (1.0f - runs) * lit), live, state_);
        kit_.CardButton(ToolHit::kSwStart, card, lit, runs, live);
    }
    static std::wstring Laps(size_t count) { return std::format(L"{} laps", count); }   // with the one being timed, so two or more
    // Under a minute, only the seconds.
    static std::wstring LapTime(ToolMs ms) {
        return ms < std::chrono::minutes(1) ? std::format(L"{}.{}", ms.count() / 1000, Hundredths(ms)) : FormatDuration(ms, true);
    }
    void DrawStopwatchPage(const State& tools, IslandUI::Ui& ui, bool live) {
        kit_.BackButton(ui, L"Stopwatch", live);
        const StopwatchState& s = tools.stopwatch;
        const ToolMs elapsed = s.Elapsed(ToolClock::now());
        const size_t n = s.laps.size();
        const float active = kit_.Mix(kMixStopwatch, s.Active()), run = kit_.Mix(kMixStopwatchRuns, s.running);
        kit_.BigTime(ui, FormatDuration(elapsed), IslandUI::Mix(IslandUI::White(Ink::kPrimary), SystemColor::A(SystemColor::kOrange, 0.65f + 0.35f * run), active),
                     Hundredths(elapsed));

        // Lap, which resets once it is stopped and is dim before there is anything to time, and start, pause or carry on.
        const D2D1_POINT_2F lap{kPage.left + kRound, 138.0f}, go{lap.x + 2.0f * kRound + 10.0f, lap.y};
        const float icon = std::clamp(resetIcon_.To(s.Active() && !s.running ? 1.0f : 0.0f, Springs::kChange), 0.0f, 1.0f);
        const Pushed a = kit_.RoundButton(ToolHit::kSwLap, lap, kRound, IslandUI::White(Fill::kButton), live && s.Active(), active);
        if (icon < 0.99f) kit_.Icon(FluentGlyphs::kFlag, lap, 20.0f * a.size, IslandUI::White(Ink::kPrimary * (1.0f - icon) * a.alpha));
        if (icon > 0.01f) kit_.Icon(FluentGlyphs::kReset, lap, 20.0f * a.size, IslandUI::White(Ink::kPrimary * icon * a.alpha));
        const Pushed b = kit_.RoundButton(ToolHit::kSwStart, go, kRound, SystemColor::A(SystemColor::kOrange, 1.0f - 0.72f * run), live);
        kit_.PlayPause(go, 0.87f * b.size, run, SystemColor::A(IslandUI::Mix(IslandUI::Black(Ink::kOnTint), SystemColor::kOrange, run), b.alpha));

        // Newest first, with the one being timed on top. The fastest is green and the slowest red once there are three.
        // The wheel scrolls them.
        if (s.running) KeepAnimatingGently();
        const float shown = kit_.Mix(kMixLaps, n > 0);
        if (n > 0) {
            kept_ = {s.laps, elapsed, g_ui.lapScroll};
            DrawFaded(core_, shown, 0.0f, [&] { DrawLaps(s.laps, elapsed, g_ui.lapScroll, ui, live); });
            return;
        }
        // Reset, the laps fade as they drop away, as they last were.
        if (shown > 0.01f) DrawFaded(core_, shown, Shift(16.0f) * (1.0f - shown), [&] { DrawLaps(kept_.laps, kept_.elapsed, kept_.scroll, ui, false); });
        lapsShown_ = 0;
    }
    void DrawLaps(const std::vector<ToolMs>& laps, ToolMs elapsed, ScrollList& scroll, IslandUI::Ui& ui, bool live) {
        const size_t n = laps.size();
        kit_.HeaderNote(ui, Laps(n + 1), DWRITE_FONT_WEIGHT_MEDIUM, 90.0f, SystemColor::kSecondaryLabel);
        const auto split = [&](size_t i) { return (i < n ? laps[i] : elapsed) - (i ? laps[i - 1] : ToolMs(0)); };
        size_t fastest = 0, slowest = 0;
        for (size_t i = 1; i < n; ++i) {
            if (split(i) < split(fastest)) fastest = i;
            if (split(i) > split(slowest)) slowest = i;
        }
        constexpr float kLapH = 26.5f;
        const Box view{kLapsLeft, 70.0f - 0.5f * kLapH, kPage.right, 70.0f + 3.5f * kLapH};
        if (n > lapsShown_ && lapsShown_ && live) scroll.Insert(kLapH * static_cast<float>(n - lapsShown_));
        lapsShown_ = n;
        if (live) core_.AddHit(HitKind::Tool, ToolHit::kLapList, view.Inset(-6.0f, 0.0f));
        const ListView shown(core_, scroll, view, kLapH * static_cast<float>(n + 1), 18.0f);
        for (size_t row = 0; row <= n; ++row) {
            const float y = view.top - scroll.at + kLapH * static_cast<float>(row);
            if (y > view.bottom) break;
            if (y + kLapH < view.top) continue;
            const Box line{view.left, y, view.right, y + kLapH};
            const size_t i = n - row;
            const D2D1_COLOR_F ink = n >= 3 && i == fastest ? SystemColor::kGreen : n >= 3 && i == slowest ? SystemColor::kSoftRed : IslandUI::White(Ink::kPrimary);
            if (row > 0) core_.FillRound(Box{line.left, y - 0.4f, line.right, y + 0.4f}, 0.0f, IslandUI::White(Fill::kLine));
			const TextCache::Row textRow(this, static_cast<int64_t>(i));
            kit_.Label(ui, std::format(L"Lap {}", i + 1), 13, DWRITE_FONT_WEIGHT_SEMI_BOLD, line, ink, DWRITE_TEXT_ALIGNMENT_LEADING, true);
            kit_.Label(ui, LapTime(split(i)), 13, DWRITE_FONT_WEIGHT_SEMI_BOLD, line, ink, DWRITE_TEXT_ALIGNMENT_TRAILING, true);
        }
    }

   private:
    struct Kept { std::vector<ToolMs> laps; ToolMs elapsed{0}; ScrollList scroll; };
    Kept kept_;              // the laps as last drawn, to fade out once they are reset
    size_t lapsShown_ = 0;   // when there are more, the list makes room for the new one
    RollingText state_;    // on the card: ready, running, or paused
    Animated resetIcon_;   // the left button: Lap, or reset
};

}
