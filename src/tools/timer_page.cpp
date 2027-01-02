// The timer: its page, and its card.
namespace Tools {

class TimerPage : ToolPart {
   public:
	using ToolPart::ToolPart;

	// A click beside the button opens its page.
	void DrawTimerCard(const State& tools, IslandUI::Ui& ui, const Box& card, bool live) {
		const TimerState& t = tools.timer;
		const auto now = ToolClock::now();
		const bool on = kit_.LiveTimer(tools);
		if (on) cardTime_ = FormatDuration(t.Remaining(now) + ToolMs(999)), cardLeft_ = LiveView::TimeLeft(t, now);
		kit_.DrawSquare(ui, ToolHit::kTimer, FluentGlyphs::kTimer, L"Timer", card, live,
						{.button = ToolHit::kTimerStart, .on = on, .lit = kit_.Mix(kMixTimerBadge, on), .runs = kit_.Mix(kMixTimerRuns, t.phase == TimerState::Phase::Running),
						 .time = cardTime_, .left = cardLeft_});
	}
	// Its length and its name. Once it goes, the time that is left.
	void DrawTimerPage(const State& tools, IslandUI::Ui& ui, double now, bool live) {
		const TimerState& t = tools.timer;
		const bool idle = t.phase == TimerState::Phase::Idle, paused = t.phase == TimerState::Phase::Paused;
		if (live) FollowTimer();
		const float note = idle ? 0.0f : IslandUI::WidthOf(ui, timerNote_, 12.0f, DWRITE_FONT_WEIGHT_MEDIUM) + (timerNote_ == kPausedNote ? 0.0f : kBellRoom);
		kit_.BackButton(ui, idle ? L"" : t.message.empty() ? L"Timer" : t.message.c_str(), live, 0, note + 12.0f);
		const float going = kit_.Mix(kMixTimer, !idle);
		DrawFaded(core_, 1.0f - going, 0.0f, [&] {
			name_.Draw(ui, ToolHit::kFieldMessage, Box{kHeader.left + kBackIndent - FieldView::kLinePad, kHeader.top, kHeader.right - 2.0f * kSmallRound - 10.0f, kHeader.bottom}, 15.0f, L"New timer", now, live && idle, {SystemColor::kOrange, true});
		});
		DrawFaded(core_, 1.0f - SmoothStep01(2.0f * going), 0.0f, [&] { wheels_.Draw(ui, name_.Shake(now), live && idle); });
		if (idle) fresh_ = true;
		if (going > 0.01f) DrawGoing(t, ui, going, paused, live && !idle);
		DrawButtons(t, going, live);
	}

	// The button at the top right starts it. It comes down and grows into the one that pauses, and the cross comes out from
	// behind it. With animations off, all of that fades instead.
	void DrawButtons(const TimerState& t, float going, bool live) {
		const bool idle = t.phase == TimerState::Phase::Idle;
		const float way = way_.To(idle ? 0.0f : 1.0f, Springs::kSlide), run = kit_.Mix(kMixTimerRuns, t.phase == TimerState::Phase::Running);
		const float ready = kit_.Mix(kMixReady, !idle || g_form.Ready());
		constexpr D2D1_POINT_2F kStart{kHeader.right - kSmallRound, kHeader.Center().y};
		const auto button = [&](D2D1_POINT_2F c, float r, bool here) {
			const D2D1_COLOR_F fill = SystemColor::A(SystemColor::kOrange, std::lerp(std::lerp(0.92f, 1.0f, going), 0.30f, run));
			const D2D1_COLOR_F ink = IslandUI::Mix(IslandUI::Mix(IslandUI::White(0.35f), IslandUI::Black(Ink::kOnTint), ready), SystemColor::kOrange, run);
			const Pushed p = kit_.RoundButton(ToolHit::kTimerStart, c, r, IslandUI::Mix(IslandUI::White(Fill::kCard), fill, ready), live && here);
			kit_.PlayPause(c, 0.75f * r / kRound * p.size, run, SystemColor::A(ink, p.alpha));
			kit_.KeysHere(ToolHit::kTimerStart, Around(c, r), r, live && here && idle);
		};
		const auto cross = [&](D2D1_POINT_2F c, float r) {
			const Pushed p = kit_.RoundButton(ToolHit::kTimerReset, c, r, IslandUI::White(Fill::kButton), live && !idle);
			kit_.Icon(FluentGlyphs::kDismiss, c, 21.0f * r / kRound * p.size, IslandUI::White(Ink::kPrimary * p.alpha));
		};
		if (ReduceMotion()) {
			DrawFaded(core_, 1.0f - going, 0.0f, [&] { button(kStart, kSmallRound, idle); });
			DrawFaded(core_, going, 0.0f, [&] { cross(kOther, kRound), button(kMain, kRound, !idle); });
			return;
		}
		const D2D1_POINT_2F main{std::lerp(kStart.x, kMain.x, way), std::lerp(kStart.y, kMain.y, way)};
		const float round = std::lerp(kSmallRound, kRound, way);
		if (going > 0.01f) {
			const D2D1_POINT_2F other{std::lerp(main.x, kOther.x, way), main.y};
			std::optional<RenderCore::CutOut> behind;
			if (main.x - other.x < 2.0f * round) behind.emplace(core_, Around(main, round), round);
			DrawFaded(core_, SmoothStep01(1.6f * going), 0.0f, [&] { cross(other, round); });
		}
		button(main, round, true);
	}

	// Once it is canceled, all of this stays as it was while it fades out.
	void DrawGoing(const TimerState& t, IslandUI::Ui& ui, float going, bool paused, bool live) {
		const bool on = t.phase != TimerState::Phase::Idle;
		if (on) {
			if (std::exchange(fresh_, false)) ends_.Enter(), left_ = 1.0f;   // a new timer: its end rolls in, not after the last one's note
			remaining_ = t.Remaining(ToolClock::now());
		}
		const float dim = kit_.Mix(kMixPaused, paused);
		DrawFaded(core_, SmoothStep01((going - 0.3f) / 0.7f), 0.0f, [&] {
			kit_.BigTime(ui, FormatDuration(remaining_ + ToolMs(999)), SystemColor::A(SystemColor::kOrange, 1.0f - 0.35f * dim));
			// It empties as the time runs out, and glides to what more time makes it.
			const float left = on ? LiveView::TimeLeft(t, ToolClock::now()) : left_.goal;
			if (std::fabs(left_ - left) > 0.012f || left_.Moving()) left_.To(left, Springs::kLevel);
			else left_ = left;
			const Box bar{kPage.left, 114.0f, kPage.right, 120.0f};
			kit_.FillPill(bar, SystemColor::A(SystemColor::kOrange, Tint::kTrack));
			kit_.FillPill(bar.Left(std::max(bar.H(), bar.W() * std::clamp<float>(left_, 0.0f, 1.0f))), SystemColor::A(SystemColor::kOrange, 1.0f - 0.45f * dim));
		});
		DrawEnd(ui, going, on, paused);

		DrawFaded(core_, SmoothStep01((going - 0.38f) / 0.5f), 0.0f, [&] {
			for (int k = 0; k < 3; ++k) {
				kit_.PillButton(ui, ToolHit::kAddFirst + k, Cell(kLastRow, 3, 1, k, kApart), std::format(L"+{} min", kAddMin[k]), IslandUI::White(Ink::kPrimary), live);
			}
		}, Shift(16.0f) * (1.0f - going));
		if (t.phase == TimerState::Phase::Running) KeepAnimatingGently();
	}

	// At the top right: when it ends, or that it is paused.
	void DrawEnd(IslandUI::Ui& ui, float going, bool on, bool paused) {
		const std::wstring before = timerNote_;
		if (on) {
			timerNote_ = kPausedNote;
			if (!paused) {
				const auto settings = CurrentSettings();
				endMs_ = SteadyEnd(endMs_, UnixNowTicks() / kTicksPerMs + remaining_.count());
				timerNote_ = FormatIslandTime(LocalFromUnix(endMs_ / 1000), settings->clockFollowSystem, settings->use24HourClock, false);
			}
		}
		const D2D1_COLOR_F ink = SystemColor::A(SystemColor::kSecondaryLabel, SmoothStep01((going - 0.55f) / 0.45f));   // once the button has left its place
		// Another time replaces the old one at once; only "Paused" and the time fade into each other.
		if (std::wstring& there = kit_.swaps_[kSwapNote].text; there == before && before != kPausedNote && timerNote_ != kPausedNote) there = timerNote_;
		ends_.Step(timerNote_, TimeStyle(*CurrentSettings()) * 2 + paused);   // pausing rolls it, as another time style does
		kit_.HeaderNote(ui, timerNote_, DWRITE_FONT_WEIGHT_MEDIUM, 130.0f, ink, ends_);
		DrawEndBell(ui, ink);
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

	// @testing
	std::optional<std::wstring_view> EndRollingFrom() const {
		if (ends_.Rolls()) return ends_.Before();
		return std::nullopt;
	}
	// @end testing

   private:
	static constexpr float kSmallRound = 14.0f;   // of the button at the top
	RollingText ends_;   // the note at the top: the time the timer ends at, or "Paused"
	static constexpr const wchar_t* kPausedNote = L"Paused";
	static constexpr float kBell = 13.0f, kBellRoom = kBell + 3.0f;   // the icon, and with the space after it
	int64_t endMs_ = 0;
	bool fresh_ = false;   // the page has been without a timer since its note last showed
	std::wstring timerNote_;   // kept while it fades out, and so are these
	ToolMs remaining_{0};
	Animated left_ = 1.0f;     // of its time, 0..1, as drawn
	std::wstring cardTime_;    // on the overview
	float cardLeft_ = 1.0f;
	Animated way_;             // of the button, from the top to beside the time
	FieldView name_{kit_};
	LengthWheels wheels_{kit_};
};

}
