namespace Tools {

class View {
   public:
	explicit View(RenderCore& core) : core_(core), kit_(core) {}
	RenderCore& core_;
	ToolKit kit_;
	LiveView live_{kit_};
	TimerPage timer_{kit_};
	StopwatchPage stopwatch_{kit_};
	RemindersPage reminders_{kit_};
	FormView forms_{kit_};

	void DrawControlCenter(const AppState& state, D2D1_RECT_F rect, const Settings& settings, double now) {
		const float w = rect.right - rect.left, h = rect.bottom - rect.top;
		if (w <= 1.0f || h <= 1.0f) return;
		const RenderCore::CardSpace card(core_.target_.Get(), rect);
		IslandUI::Ui& ui = core_.IslandUiFor(settings, 1.0f);

		const auto where = [](int page) { return PageTurn::Place{ToolPage::Depth(page), ToolPage::IsSheet(page)}; };
		const auto draw = [&](int page, bool live) { DrawPage(page, state, ui, settings, now, live); };
		const int page = g_ui.page;
		const bool turning = turn_.Turning(core_, page, where, draw);
		if (core_.framePage_ && core_.framePage_->tab == Tab::Control) core_.framePage_->toolPage = turn_.Clearest();
		if (turning) return;
		const RenderCore::OnPage on(core_, page);
		// While the time flies in across the page, the rest of it waits for that.
		if (kit_.timeTravels_) DrawFaded(core_, SmoothStep01((kit_.timeWay_ - 0.50f) / 0.45f), 0.0f, [&] { draw(page, true); });
		else draw(page, true);
	}

	// Seconds until a time on the cards reads differently. Never while nothing runs.
	static double ToNextSecond(const State& tools, ToolClock::time_point now = ToolClock::now()) {
		double next = kForever;
		if (tools.timer.phase == TimerState::Phase::Running) next = static_cast<double>(tools.timer.Remaining(now).count() % 1000 + 1) / 1000.0;
		if (tools.stopwatch.running) next = std::min(next, static_cast<double>(1001 - tools.stopwatch.Elapsed(now).count() % 1000) / 1000.0);
		return next;
	}

   private:
	void DrawPage(int page, const AppState& state, IslandUI::Ui& ui, const Settings& settings, double now, bool live) {
		kit_.drawing_ = page;
		switch (page) {
			case ToolPage::kTimer: timer_.DrawTimerPage(*state.tools, ui, now, live); break;
			case ToolPage::kStopwatch: stopwatch_.DrawStopwatchPage(*state.tools, ui, live); break;
			case ToolPage::kReminders: reminders_.DrawReminders(*state.tools, ui, now, live); break;
			case ToolPage::kReminderForm: forms_.DrawReminderForm(ui, settings, now, live); break;
			case ToolPage::kDatePicker: forms_.DrawDatePicker(ui, live); break;
			default: DrawGrid(*state.tools, ui, live); break;
		}
	}

	// The four tools along the top, and the next reminder under them.
	void DrawGrid(const State& tools, IslandUI::Ui& ui, bool live) {
		const Box page{kPage.left, IslandSpacing::kEdge, kPage.right, kIslandHeight - IslandSpacing::kEdge};
		const auto [squares, next] = Rows(page, {Fixed(78.0f), Share()}, 8.0f);
		const auto square = [&](int i) { return Cell(squares, 4, 1, i, 8.0f); };
		timer_.DrawTimerCard(tools, ui, square(0), live);
		stopwatch_.DrawStopwatchCard(tools, ui, square(1), live);
		kit_.DrawSquare(ui, ToolHit::kScreenshot, FluentGlyphs::kScreenshot, L"Screenshot", square(2), live);
		kit_.DrawSquare(ui, ToolHit::kCalculator, FluentGlyphs::kCalculator, L"Calculator", square(3), live);
		reminders_.DrawNextCard(tools, ui, next, live);
		DrawAgainAt(NowSeconds() + ToNextSecond(tools));   // the times on it tick. From now on, not from when the frame began: that would be too early
	}

	PageTurn turn_;
};

}
