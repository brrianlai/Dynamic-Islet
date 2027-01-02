// The reminders: their page, the card of the next one, and those beside the calendar.
namespace Tools {

class RemindersPage : ToolPart {
   public:
	using ToolPart::ToolPart;
	EditorCard card_{kit_};

	// By id. Rows glide to where they belong when one goes, and a new one fades in. `alone`: the name has no line under it.
	struct Row { Animated place, shown, tick, alone; RollingText when, wait; };
	struct RowSet {
		std::unordered_map<int64_t, Row> now, next;
		bool known = false;   // drawn before, so a row it doesn't know is new
		Row& Step(int64_t id, float place) {
			const auto was = now.find(id);
			Row& row = next[id];
			if (was != now.end()) row = was->second;
			else if (known) row.shown = 0.0f;
			row.place.To(place, Springs::kSlide, 0.05f);
			row.shown.To(1.0f, Springs::kLevel);
			return row;
		}
		void Done() {
			now = std::exchange(next, {});
			known = true;
		}
	};
	// How far a reminder is ticked off, and how solid it is: it fades just before it goes.
	struct Ticked { float on, alpha; };

	// What is coming up next, under the calendar's day. A circle ticks one off; the names lead to the reminders. Returns
	// how far the day has to make room, 0..1.
	float DrawUpcoming(const State& tools, D2D1_RECT_F rect, const Settings& settings, double now) {
		const std::vector<Reminder> list = settings.controlCenter ? UpcomingReminders(tools) : std::vector<Reminder>{};
		const float room = std::clamp(packed_.To(list.empty() ? 0.0f : 1.0f, Springs::kSlide), 0.0f, 1.0f);
		const RenderCore::CardSpace card(core_.target_.Get(), rect);
		IslandUI::Ui& ui = core_.IslandUiFor(settings, 1.0f);
		constexpr size_t kMost = ToolHit::kUpcomingCount;
		// The rows share the room between the day and the foot of the month.
		const size_t rows = std::min(list.size(), kMost);
		constexpr float kFrom = 78.0f, kTo = 171.0f, kPad = 6.0f;
		const float high = std::min(kWords + 2.0f * kPad, (kTo - kFrom - 1.0f * (std::max<size_t>(rows, 1) - 1)) / std::max<size_t>(rows, 1));
		const float gap = std::clamp((kTo - kFrom - high * rows) / (rows + 1), rows > 2 ? 1.0f : 0.0f, kApart), before = rows > 2 ? 0.0f : gap;
		for (size_t i = 0; i < rows; ++i) {
			const Reminder& r = list[i];
			Row& row = upcoming_.Step(r.id, kFrom + before + static_cast<float>(i) * (high + gap));
			const auto [ticked, shown] = Ticking(tools, r, row, now);
			const float a = shown * room;
			const int tickId = ToolHit::kReminderTick + static_cast<int>(i);
			const Box line{IslandSpacing::kEdge, row.place, kMonthLeft + 2.0f, row.place + high};
			const Box words = Box{line.left + 20.0f, line.top, line.right, line.bottom}.MiddleRow(kWords);
			const int id = ToolHit::kUpcoming + static_cast<int>(i);
			// Clear of the month beside it and of the other rows.
			const Box all{line.left - kBeyond, line.top, line.right, line.bottom};
			const D2D1_POINT_2F circle{line.left + kTick, line.Center().y};
			DrawRow(ui, r, row, {id, tickId}, all, circle, words, ticked, a, DescribeDueShort(r, settings), settings);
			if (HitRegion* hit = core_.AddHit(HitKind::Tool, id, all, 0, RenderCore::Whole(all, kRowRound))) hit->item = r.id;
			if (HitRegion* part = core_.AddHit(HitKind::Tool, tickId, Around(circle, 13.0f), 0, RenderCore::Round(circle, kTick))) part->item = r.id, part->partOf = id;
		}
		upcoming_.Done();
		return room;
	}

	// A click opens the list, and the plus a new one.
	void DrawNextCard(const State& tools, IslandUI::Ui& ui, const Box& card, bool live) {
		std::vector<Reminder> list = UpcomingReminders(tools);
		std::erase_if(list, [](const Reminder& r) { return r.removed; });   // only the menu could bring them back here
		const bool any = !list.empty();
		const float lit = kit_.Mix(kMixNextUp, any), middle = card.Center().y, left = card.left + 48.0f, right = card.right - 58.0f;
		const float solid = kit_.FillCard(ToolHit::kReminders, card, live, ToolHit::kReminderNew);
		const auto colored = [&](const D2D1_COLOR_F& to) { return SystemColor::A(IslandUI::Mix(SystemColor::kSecondaryLabel, to, lit), solid); };
		kit_.Icon(FluentGlyphs::kReminder, {card.left + 25.0f, middle}, 20.0f, colored(Accent::kReminder));
		if (any) {
			nextWhen_ = DescribeDueShort(list.front(), *CurrentSettings());
			nextDue_.Step(nextWhen_, TimeStyle(*CurrentSettings()));
		}
		const auto line = [&](float y) { return Box{left, y - 10.0f, right, y + 10.0f}; };
		const std::wstring name = !any ? L"Nothing scheduled" : list.front().message.empty() ? L"Reminder" : list.front().message;
		kit_.SwapLabel(ui, kSwapNextUp, name, 14, DWRITE_FONT_WEIGHT_SEMI_BOLD, line(middle - 9.5f * lit), colored(IslandUI::White(Ink::kPrimary)));
		if (lit > 0.003f) kit_.RollOrSwapLabel(ui, kSwapNextDue, nextDue_, nextWhen_, 12, DWRITE_FONT_WEIGHT_MEDIUM, line(middle + 9.5f), SystemColor::A(SystemColor::kSecondaryLabel, solid * lit));
		const float room = kit_.Mix(kMixRoom, !tools.Full());
		const D2D1_POINT_2F add{card.right - 28.0f, middle};
		const Pushed p = kit_.RoundButton(ToolHit::kReminderNew, add, 16.0f, IslandUI::White(Fill::kButton), live, room);
		kit_.Icon(FluentGlyphs::kAdd, add, 16.0f * p.size, IslandUI::White(Ink::kPrimary * p.alpha));
	}

	// A click opens one for changing, in its place; its circle ticks it off. A new one is written above them all.
	void DrawReminders(const State& tools, IslandUI::Ui& ui, double now, bool live) {
		kit_.BackButton(ui, L"Reminders", live);
		const std::vector<Reminder> list = RemindersInOrder(tools);
		const bool writing = Writing();
		DrawNewAndDone(tools, ui, writing, live);

		// The circles are in line with the arrow at the top, and the names with the page's.
		const auto settings = CurrentSettings();
		const Box view{kPage.left - kBeyond, 55.0f, kRight + kBeyond, 55.0f + 3.0f * kReminderRowH};
		ScrollList& scroll = g_ui.reminderScroll;
		if (live) core_.AddHit(HitKind::Tool, ToolHit::kReminderList, view);

		// Rows make room for the one being written.
		const auto changed = writing && g_editor.id != 0 ? std::ranges::find(list, g_editor.id, &Reminder::id) : list.end();
		const size_t at = static_cast<size_t>(changed - list.begin());
		const bool above = writing && changed == list.end();
		const float more = above ? EditorCard::kRoom : EditorCard::kRoom - kReminderRowH;
		const auto placeOf = [&](size_t i) { return static_cast<float>(i) * kReminderRowH + (writing && (above || i > at) ? more : 0.0f); };
		const float place = above ? 0.0f : placeOf(at);

		const ListView shown(core_, scroll, view, placeOf(list.size()));
		if (card_.Step(writing, above ? 0 : g_editor.id, place, *settings)) scroll.Show(place, place + EditorCard::kRoom);
		for (size_t i = 0; i < list.size(); ++i) {
			const Reminder& r = list[i];
			Row& row = rows_.Step(r.id, placeOf(i));
			const float y = view.top + row.place - scroll.at;
			const int id = ToolHit::kReminderFirst + static_cast<int>(i), tickId = ToolHit::kReminderTick + static_cast<int>(i);
			const Box box = Box{view.left, y, view.right, y + kReminderRowH}.Inset(0.0f, 1.0f);
			const auto [tick, words] = Columns(box.Inset(kBeyond, 0.0f), {Fixed(kBackIndent), Share()});
			const D2D1_POINT_2F circle{tick.left + 8.0f, box.Center().y};
			if (live && !(writing && i == at)) {
				if (HitRegion* hit = kit_.ListHit(view, id, box, RenderCore::Whole(box, kRowRound))) hit->item = r.id;
				if (HitRegion* part = kit_.ListHit(view, tickId, Around(circle, 15.0f), RenderCore::Round(circle, kTick))) part->item = r.id, part->partOf = id;
			}
			const float found = r.id == g_ui.found.id ? StepFound(scroll, placeOf(i)) : 0.0f;
			if (y > view.bottom || y + kReminderRowH < view.top) continue;
			const auto [ticked, a] = Ticking(tools, r, row, now);
			DrawRow(ui, r, row, {id, tickId}, box, circle, words.MiddleRow(kWords), ticked, a * (1.0f - card_.Over(r.id)), DescribeDue(r, *settings), *settings, found);
		}
		rows_.Done();
		card_.Draw(ui, view, scroll.at, now, live, [&](D2D1_POINT_2F c) { DrawTick(c, kTick, false, 0.0f, 0.0f, 1.0f); });
	}

	// The button at the top right: a plus, which turns into a cross while a reminder is being written, and makes way for the
	// check mark once that has a name. An empty list has only the check mark.
	void DrawNewAndDone(const State& tools, IslandUI::Ui& ui, bool writing, bool live) {
		const D2D1_POINT_2F c{kHeader.right - 14.0f, kHeader.Center().y};
		const bool any = !tools.reminders.empty(), named = writing && g_editor.Named(), full = tools.Full() && !writing;
		const float done = kit_.Mix(kMixReady, named), there = kit_.Mix(kMixNoReminders, any) * (1.0f - done);
		const float turn = turned_.To(writing ? 1.0f : 0.0f, Springs::kPick), gray = std::clamp(turn, 0.0f, 1.0f), room = kit_.Mix(kMixRoom, !full);
		if (there > 0.003f) {
			const D2D1_COLOR_F off = IslandUI::White(Fill::kCard), fill = IslandUI::Mix(IslandUI::Mix(off, Accent::kReminder, room), IslandUI::White(Fill::kButton), gray);
			const D2D1_COLOR_F ink = IslandUI::Mix(IslandUI::Mix(IslandUI::White(0.35f), IslandUI::Black(Ink::kOnTint), room), IslandUI::White(Ink::kPrimary), gray);
			const Pushed b = kit_.RoundButton(ToolHit::kReminderNew, c, 14.0f, SystemColor::A(fill, there), live && any && !named && !full);
			const Transformed turned(core_.target_.Get(), D2D1::Matrix3x2F::Rotation(45.0f * turn, c));
			kit_.Icon(FluentGlyphs::kAdd, c, 15.0f * b.size, SystemColor::A(ink, b.alpha * there));
		}
		if (done > 0.003f) {
			const float size = ReduceMotion() ? 1.0f : 0.7f + 0.3f * done;
			const Pushed b = kit_.RoundButton(ToolHit::kSubmit, c, 14.0f * size, SystemColor::A(Accent::kReminder, done), live && named);
			kit_.Icon(FluentGlyphs::kCheck, c, 17.0f * b.size * size, IslandUI::Black(Ink::kOnTint * b.alpha * done));
		}
		if (any) kit_.KeysHere(named ? ToolHit::kSubmit : ToolHit::kReminderNew, Around(c, 14.0f), 14.0f, live);
		else if (named) kit_.KeysHere(ToolHit::kSubmit, Around(c, 14.0f), 14.0f, live);
		if (room < 0.997f) {
			const float y = kit_.OnLine(ui, c.y, 15.0f, 12.0f), right = c.x - 22.0f;
			kit_.Label(ui, std::format(L"Maximum of {}", kMaxReminders), 12.0f, DWRITE_FONT_WEIGHT_NORMAL, Box{right - 120.0f, y - 10.0f, right, y + 10.0f},
					   SystemColor::A(SystemColor::kSecondaryLabel, 1.0f - room), DWRITE_TEXT_ALIGNMENT_TRAILING);
		}
	}

	// The same on its page and beside the calendar: the circle, the name, and when it is due. Once that is soon, how
	// long until then is at the right. `all`: what lights up.
	struct RowIds { int row, tick; };
	void DrawRow(IslandUI::Ui& ui, const Reminder& r, Row& row, const RowIds& ids, const Box& all, D2D1_POINT_2F circle, const Box& words, float ticked, float alpha, const std::wstring& due, const Settings& settings, float found = 0.0f) {
		const TextCache::Row textRow(this, r.id);
		const float lit = std::max(found, kit_.Hover(ids.row, ids.tick)), press = kit_.Press(ids.row);
		if (lit > 0.003f || press > 0.003f) core_.FillRound(all, kRowRound, IslandUI::White((Fill::kCard * lit + 0.03f * press) * alpha));
		DrawTick(circle, kTick, r.tickedAt > 0.0, ticked, kit_.Hover(ids.tick), alpha);
		const D2D1_COLOR_F gray = SystemColor::A(SystemColor::kSecondaryLabel, alpha);
		kit_.Label(ui, r.message.empty() ? std::wstring(L"Reminder") : r.message, 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, words.Top(14.0f).Inset(0.0f, -1.5f).Moved(0.0f, 0.5f * (kWords - 14.0f) * row.alone.To(due.empty() ? 1.0f : 0.0f, Springs::kSlide)),
				   IslandUI::Mix(IslandUI::White((Ink::kPrimary + (1.0f - Ink::kPrimary) * lit) * alpha), gray, ticked));
		const std::wstring wait = DescribeWait(r);
		const std::wstring when = wait.empty() ? due : FormatIslandTime(LocalFromUnix(r.dueUnix), settings.clockFollowSystem, settings.use24HourClock, false);
		row.when.Step(when, TimeStyle(settings));
		kit_.RollLabel(ui, row.when, when, 10.5f, DWRITE_FONT_WEIGHT_NORMAL, words.Bottom(14.0f), gray, DWRITE_TEXT_ALIGNMENT_LEADING, true);
		const Box aside{words.left, words.top, std::min(words.right, all.right - 6.0f), words.bottom};
		// Ticked off, the wait rolls out, and back in if that is undone.
		const bool done = r.tickedAt > 0.0;
		row.wait.Step(done ? std::wstring() : wait, done);
		row.wait.Draw(10.5f, [&](const std::wstring& text, float seen, float dy) {
			kit_.Label(ui, text, 10.5f, DWRITE_FONT_WEIGHT_NORMAL, aside.Bottom(14.0f).Moved(0.0f, dy), SystemColor::A(Accent::kReminder, alpha * seen), DWRITE_TEXT_ALIGNMENT_TRAILING, true);
		});
	}

	// The row of the reminder that was clicked beside the calendar or just saved, `top` down the list: scrolled to, and lit for a
	// moment. Returns how lit.
	float StepFound(ScrollList& scroll, float top) {
		constexpr double kHold = 1.2;
		Ui::Found& found = g_ui.found;
		if (found.since < 0.0) found.since = g_frame.now, scroll.Show(top, top + kReminderRowH);
		const double since = g_frame.now - found.since;
		if (since < kHold) {
			DrawAgainAt(found.since + kHold);
			return 1.0f;
		}
		const float left = 1.0f - SmoothStep01(static_cast<float>(since - kHold) / Fades::kRow.sec);
		if (left > 0.0f) KeepAnimating();
		else found = {};
		return left;
	}

	Ticked Ticking(const State& tools, const Reminder& r, Row& row, double now) {
		const float on = SmoothStep01(row.tick.Ramp(r.tickedAt > 0.0 ? 1.0f : 0.0f, Fades::kIn.sec));
		float alpha = std::clamp<float>(row.shown, 0.0f, 1.0f);
		if (r.tickedAt > 0.0) {
			const double left = tools.LastTick() + kTickSec - now;
			alpha *= FadeIn(static_cast<float>(left), Fades::kRow);
			if (left > Fades::kRow.sec) DrawAgainAt(now + left - Fades::kRow.sec);
			else KeepAnimating();
		}
		return {on, alpha};
	}

	// The circle in front of a reminder. Done: a dot grows inside the ring, which takes its color. Undone: the dot is
	// gone at once and the ring fades back. Pointing at it shows where the dot goes.
	void DrawTick(D2D1_POINT_2F c, float r, bool done, float on, float hover, float alpha) {
		if (ID2D1SolidColorBrush* b = core_.AcquireBrush(IslandUI::Mix(IslandUI::White((0.35f + 0.15f * hover) * alpha), SystemColor::A(Accent::kReminder, alpha), on))) {
			core_.target_->DrawEllipse(D2D1::Ellipse(c, r, r), b, 1.4f);
		}
		constexpr float kDot = 0.64f, kFirst = 0.34f;   // of the ring
		const float hint = 0.22f * hover * (1.0f - on) * alpha;
		if (hint > 0.004f) core_.FillCircle(c, r * kDot, IslandUI::White(hint));
		if (!done) return;
		const float grown = ReduceMotion() ? 1.0f : on;
		core_.FillCircle(c, r * (kFirst + (kDot - kFirst) * grown), SystemColor::A(Accent::kReminder, (ReduceMotion() ? on : std::min(1.0f, on * 6.0f)) * alpha));
	}

	// @testing
	std::optional<std::wstring_view> WaitRollingFrom(int64_t id) const {
		const auto row = rows_.now.find(id);
		if (row != rows_.now.end() && row->second.wait.Rolls()) return row->second.wait.Before();
		return std::nullopt;
	}
	// @end testing

   private:
	RowSet rows_;   // on their page
	Animated turned_;   // the plus, into a cross
	static constexpr float kTick = 7.0f, kWords = 27.0f, kRowRound = 11.0f, kBeyond = 8.0f;   // the circle, how tall both lines are, and how far the light on a row goes past it
	RowSet upcoming_;   // beside the calendar
	RollingText nextDue_;    // on the card
	std::wstring nextWhen_;  // kept while it fades out
	Animated packed_;        // how far the calendar's day has made room for them
};

}
