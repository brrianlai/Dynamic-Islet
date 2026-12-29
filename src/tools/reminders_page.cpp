// The reminders: their page, the card of the next one, and those beside the calendar.
namespace Tools {

class RemindersPage : ToolPart {
   public:
    using ToolPart::ToolPart;

    // By id. Rows glide to where they belong when one goes, and a new one fades in.
    struct Row { Animated place, shown, tick; RollingText when, wait; };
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
        constexpr float kFrom = 76.0f, kTo = 171.0f, kPad = 6.0f;
        const float high = std::min(kWords + 2.0f * kPad, (kTo - kFrom - 1.0f * (std::max<size_t>(rows, 1) - 1)) / std::max<size_t>(rows, 1));
        const float gap = std::clamp((kTo - kFrom - high * rows) / (rows + 1), rows > 2 ? 1.0f : 0.0f, kApart), before = rows > 2 ? 0.0f : gap;
        for (size_t i = 0; i < rows; ++i) {
            const Reminder& r = list[i];
            Row& row = upcoming_.Step(r.id, kFrom + before + static_cast<float>(i) * (high + gap));
            const auto [ticked, shown] = Ticking(tools, r, row, now);
            const float a = shown * room;
            const int tickId = ToolHit::kReminderTick + static_cast<int>(i);
            const Box line{IslandSpacing::kEdge, row.place, 148.0f, row.place + high};
            const Box words = Box{line.left + 20.0f, line.top, line.right, line.bottom}.MiddleRow(kWords);
            const int id = ToolHit::kUpcoming + static_cast<int>(i);
            // Clear of the month beside it and of the other rows.
            const Box all{line.left - kBeyond, line.top, line.right, line.bottom};
            const D2D1_POINT_2F circle{line.left + kTick, line.Center().y};
            DrawRow(ui, r, row, {id, tickId}, all, circle, words, ticked, a, DescribeDueShort(r.dueUnix, settings), settings);
            core_.AddHit(HitKind::Tool, id, all, 0, RenderCore::Whole(all, kRowRound));
            if (HitRegion* part = core_.AddHit(HitKind::Tool, tickId, Around(circle, 13.0f), 0, RenderCore::Round(circle, kTick))) part->partOf = id;
        }
        upcoming_.Done();
        return room;
    }

    // A click opens the list.
    void DrawNextCard(const State& tools, IslandUI::Ui& ui, const Box& card, bool live) {
        std::vector<Reminder> list = UpcomingReminders(tools);
        std::erase_if(list, [](const Reminder& r) { return r.removed; });   // only the menu could bring them back here
        CardText text{L"Reminders", L"None", L"Add one", 14.0f};
        if (!list.empty()) {
            const Reminder& next = list.front();
            std::wstring when = DescribeDueShort(next.dueUnix, *CurrentSettings());
            if (IslandUI::WidthOf(ui, when, 11.0f, DWRITE_FONT_WEIGHT_NORMAL) > card.W() - 22.0f) when = DescribeDay(LocalFromUnix(next.dueUnix));   // no room for the time as well
            nextDue_.Step(when, TimeStyle(*CurrentSettings()));
            text = {L"Next up", next.message.empty() ? std::wstring(L"Reminder") : next.message, std::move(when), 14.0f};
        }
        kit_.DrawCard(ui, ToolHit::kReminders, FluentGlyphs::kReminder, card, text, kit_.Mix(kMixNextUp, !list.empty()), IslandUI::White(Ink::kPrimary), live, nextDue_);
    }

    // Soonest first. A click opens one for changing; its circle ticks it off.
    void DrawReminders(const State& tools, IslandUI::Ui& ui, double now, bool live) {
        kit_.BackButton(ui, L"Reminders", live);
        const D2D1_POINT_2F add{kHeader.right - 14.0f, kHeader.Center().y};
        const std::vector<Reminder> list = UpcomingReminders(tools);
        const float empty = kit_.Mix(kMixNoReminders, list.empty());   // the button is in the middle then, and not up here
        const float room = kit_.Mix(kMixRoom, !tools.Full());          // without any, it is as dim as a form's check mark, and says why
        const D2D1_COLOR_F fill = IslandUI::Mix(IslandUI::White(Fill::kCard), SystemColor::A(SystemColor::kOrange, 0.92f), room);
        const Pushed plus = kit_.RoundButton(ToolHit::kReminderNew, add, 14.0f, SystemColor::A(fill, 1.0f - empty), live && !list.empty() && !tools.Full());
        kit_.Icon(FluentGlyphs::kAdd, add, 15.0f * plus.size, SystemColor::A(IslandUI::Mix(IslandUI::White(0.35f), IslandUI::Black(Ink::kOnTint), room), plus.alpha * (1.0f - empty)));
        if (room < 0.997f) {
            const float y = kit_.OnLine(ui, add.y, 15.0f, 12.0f), right = add.x - 22.0f;
            kit_.Label(ui, std::format(L"Maximum of {}", kMaxReminders), 12.0f, DWRITE_FONT_WEIGHT_NORMAL, Box{right - 120.0f, y - 10.0f, right, y + 10.0f},
                       SystemColor::A(SystemColor::kSecondaryLabel, (1.0f - room) * (1.0f - empty)), DWRITE_TEXT_ALIGNMENT_TRAILING);
        }
        if (empty > 0.01f || list.empty()) {   // it takes clicks from the start
            constexpr float kMiddle = 190.0f;
            kit_.Icon(FluentGlyphs::kReminder, {kMiddle, 78.0f}, 30.0f, SystemColor::A(SystemColor::kOrange, empty));
            kit_.Label(ui, L"No reminders", 15, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(IslandSpacing::kEdge, 98.0f, kRight, 118.0f), IslandUI::White(empty), DWRITE_TEXT_ALIGNMENT_CENTER);
            const wchar_t* const words = L"New reminder";
            const float wide = std::ceil(IslandUI::WidthOf(ui, words, 13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD));
            const Box button = Around({kMiddle, 142.0f}, (wide + 42.0f) * 0.5f, 14.0f);
            kit_.FillPill(button, SystemColor::A(SystemColor::kOrange, 0.92f * plus.alpha * empty));
            const D2D1_COLOR_F ink = IslandUI::Black(Ink::kOnTint * plus.alpha * empty);
            kit_.Icon(FluentGlyphs::kAdd, {button.left + 18.0f, button.Center().y}, 13.0f, ink);
            kit_.Label(ui, words, 13, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{button.left + 28.0f, button.top, button.right, button.bottom}, ink);
            if (live && list.empty()) core_.AddHit(HitKind::Tool, ToolHit::kReminderNew, button, 0, RenderCore::Pill(button));
        }

        // The circles are in line with the arrow at the top, and the names with the page's.
        const auto settings = CurrentSettings();
        const Box view{kPage.left - kBeyond, 55.0f, kRight + kBeyond, 55.0f + 3.0f * kReminderRowH};
        ScrollList& scroll = g_ui.reminderScroll;
        if (live && !list.empty()) core_.AddHit(HitKind::Tool, ToolHit::kReminderList, view);   // empty, the button is there
        const ListView shown(core_, scroll, view, kReminderRowH * static_cast<float>(list.size()));
        for (size_t i = 0; i < list.size(); ++i) {
            const Reminder& r = list[i];
            Row& row = rows_.Step(r.id, static_cast<float>(i) * kReminderRowH);
            const float y = view.top + row.place - scroll.at;
            const int id = ToolHit::kReminderFirst + static_cast<int>(i), tickId = ToolHit::kReminderTick + static_cast<int>(i);
            const Box box = Box{view.left, y, view.right, y + kReminderRowH}.Inset(0.0f, 1.0f);
            const auto [tick, words] = Columns(box.Inset(kBeyond, 0.0f), {Fixed(kBackIndent), Share()});
            const D2D1_POINT_2F circle{tick.left + 8.0f, box.Center().y};
            if (live) {
                ListHit(view, id, box, RenderCore::Whole(box, kRowRound));
                if (HitRegion* part = ListHit(view, tickId, Around(circle, 15.0f), RenderCore::Round(circle, kTick))) part->partOf = id;
            }
            const float found = r.id == g_ui.found.id ? StepFound(scroll, static_cast<float>(i) * kReminderRowH) : 0.0f;
            if (y > view.bottom || y + kReminderRowH < view.top) continue;
            const auto [ticked, a] = Ticking(tools, r, row, now);
            DrawRow(ui, r, row, {id, tickId}, box, circle, words.MiddleRow(kWords), ticked, a, DescribeDue(r.dueUnix, *settings), *settings, found);
        }
        rows_.Done();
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
        kit_.Label(ui, r.message.empty() ? std::wstring(L"Reminder") : r.message, 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, words.Top(14.0f).Inset(0.0f, -1.5f),
                   IslandUI::Mix(IslandUI::White((Ink::kPrimary + (1.0f - Ink::kPrimary) * lit) * alpha), gray, ticked));
        const std::wstring wait = DescribeWait(r.dueUnix);
        const std::wstring when = wait.empty() ? due : FormatIslandTime(LocalFromUnix(r.dueUnix), settings.clockFollowSystem, settings.use24HourClock, false);
        row.when.Step(when, TimeStyle(settings));
        kit_.RollLabel(ui, row.when, when, 10.5f, DWRITE_FONT_WEIGHT_NORMAL, words.Bottom(14.0f), gray, DWRITE_TEXT_ALIGNMENT_LEADING, true);
        const Box aside{words.left, words.top, std::min(words.right, all.right - 6.0f), words.bottom};
        // Ticked off, the wait rolls out, and back in if that is undone.
        const bool done = r.tickedAt > 0.0;
        row.wait.Step(done ? std::wstring() : wait, done);
        row.wait.Draw(10.5f, [&](const std::wstring& text, float seen, float dy) {
            kit_.Label(ui, text, 10.5f, DWRITE_FONT_WEIGHT_NORMAL, aside.Bottom(14.0f).Moved(0.0f, dy), SystemColor::A(SystemColor::kOrange, alpha * seen), DWRITE_TEXT_ALIGNMENT_TRAILING, true);
        });
    }

    // The row of the reminder that was clicked beside the calendar, `top` down the list: scrolled to, and lit for a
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
        if (ID2D1SolidColorBrush* b = core_.AcquireBrush(IslandUI::Mix(IslandUI::White((0.35f + 0.15f * hover) * alpha), SystemColor::A(SystemColor::kOrange, alpha), on))) {
            core_.target_->DrawEllipse(D2D1::Ellipse(c, r, r), b, 1.4f);
        }
        constexpr float kDot = 0.64f, kFirst = 0.34f;   // of the ring
        const float hint = 0.22f * hover * (1.0f - on) * alpha;
        if (hint > 0.004f) core_.FillCircle(c, r * kDot, IslandUI::White(hint));
        if (!done) return;
        const float grown = ReduceMotion() ? 1.0f : on;
        core_.FillCircle(c, r * (kFirst + (kDot - kFirst) * grown), SystemColor::A(SystemColor::kOrange, (ReduceMotion() ? on : std::min(1.0f, on * 6.0f)) * alpha));
    }

    // A row's click area, as far as it shows. The keys get to the others too: those wait at the end of the list that
    // they will come in from.
    HitRegion* ListHit(const Box& view, int id, const Box& box, RenderCore::Outline outline) {
        const auto inside = [&](const Box& b) { return b.Moved(0.0f, std::max(0.0f, view.top - b.top) - std::max(0.0f, b.bottom - view.bottom)); };
        const Box seen{box.left, std::max(box.top, view.top), box.right, std::min(box.bottom, view.bottom)};
        outline.box = inside(outline.box);
        constexpr float kLeast = 6.0f;
        const bool there = seen.H() > kLeast;
        // No taller than what may still show of the row at that end, so that it never comes before that one.
        const Box waiting = box.top < view.top ? Box{box.left, view.top, box.right, view.top + kLeast} : Box{box.left, view.bottom - kLeast, box.right, view.bottom};
        HitRegion* hit = core_.AddHit(HitKind::Tool, id, there ? seen : waiting, 0, outline);
        if (hit) hit->outOfSight = !there;
        return hit;
    }

    std::optional<std::wstring_view> WaitRollingFrom(int64_t id) const {
        const auto row = rows_.now.find(id);
        if (row != rows_.now.end() && row->second.wait.Rolls()) return row->second.wait.Before();
        return std::nullopt;
    }

   private:
    RowSet rows_;   // on their page
    static constexpr float kTick = 7.0f, kWords = 27.0f, kRowRound = 11.0f, kBeyond = 8.0f;   // the circle, how tall both lines are, and how far the light on a row goes past it
    RowSet upcoming_;   // beside the calendar
    RollingText nextDue_;    // on the card
    Animated packed_;        // how far the calendar's day has made room for them
};

}
