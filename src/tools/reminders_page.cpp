// The reminders: their page, the card of the next one among the tools, and those beside the calendar.
namespace Tools {

class RemindersPage : ToolPart {
   public:
    using ToolPart::ToolPart;

    // The rows of a list of reminders, by id. They glide to where they belong when one goes, and a new one fades in.
    struct Row { Animated place, shown, tick; };
    struct RowSet {
        std::unordered_map<int64_t, Row> now, next;
        bool known = false;   // drawn before, so a row it doesn't know is new
        Row& Step(int64_t id, float place) {
            const auto was = now.find(id);
            Row& row = next[id];
            if (was != now.end()) row = was->second;
            else if (known) row.shown = 0.0f;
            row.place.To(place, Springs::kSlide, 0.05f);
            row.shown.To(1.0f, 0.55f);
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
        const std::vector<Reminder> list = settings.controlCentre ? UpcomingReminders(tools) : std::vector<Reminder>{};
        const float room = Clamp(packed_.To(list.empty() ? 0.0f : 1.0f, Springs::kSlide), 0.0f, 1.0f);
        const RenderCore::CardSpace card(core_.target_.Get(), rect);
        IslandUI::Ui& ui = core_.IslandUiFor(settings, 1.0f);
        constexpr float kRowH = 29.0f;
        constexpr size_t kMost = ToolHit::kUpcomingCount;
        // The rows share out the room between the day and the foot of the month, up to a comfortable gap.
        const size_t rows = std::min(list.size(), kMost);
        constexpr float kFrom = 77.0f, kTo = 171.0f, kMostGap = 12.0f;
        const float gap = Clamp((kTo - kFrom - kRowH * rows) / (rows + 1), 0.0f, kMostGap);
        for (size_t i = 0; i < rows; ++i) {
            const Reminder& r = list[i];
            Row& row = upcoming_.Step(r.id, kFrom + gap + static_cast<float>(i) * (kRowH + gap));
            const auto [ticked, shown] = Ticking(tools, r, row, now);
            const float a = shown * room;
            const int tickId = ToolHit::kReminderTick + static_cast<int>(i);
            const Box line{IslandSpacing::kEdge, row.place, 148.0f, row.place + kRowH};
            const auto [tick, words] = Columns(line, {Fixed(20.0f), Share()});
            const int id = ToolHit::kUpcoming + static_cast<int>(i);
            const float lit = kit_.Hover(id, tickId), press = kit_.Press(id);
            // As on their page. Clear of the month beside it and of the others, and so is the keys' light.
            const Box all{line.left - 8.0f, line.top - 0.5f, line.right, line.bottom + 0.5f};
            if (lit > 0.003f || press > 0.003f) core_.FillRound(all, 11.0f, IslandUI::White((0.09f * lit + 0.03f * press) * a));
            DrawTick(D2D1::Point2F(line.left + 7.0f, line.Centre().y), 7.0f, r.tickedAt > 0.0, ticked, kit_.Hover(tickId), a);
            kit_.Label(ui, r.message.empty() ? std::wstring(L"Reminder") : r.message, 12, DWRITE_FONT_WEIGHT_NORMAL, words.Top(15.0f).Inset(0.0f, -1.5f),
                       kit_.Between(IslandUI::White((Ink::kPrimary + (1.0f - Ink::kPrimary) * lit) * a), SystemColor::A(SystemColor::kSecondaryLabel, a), ticked));
            const bool soon = r.dueUnix - UnixNowSeconds() < 3600;
            kit_.Label(ui, DescribeDueShort(r.dueUnix, settings), 10.5f, DWRITE_FONT_WEIGHT_NORMAL, words.Bottom(14.0f),
                       SystemColor::A(soon ? SystemColor::kOrange : SystemColor::kSecondaryLabel, a), DWRITE_TEXT_ALIGNMENT_LEADING, true);
            core_.AddHit(HitKind::Tool, id, all, 0, RenderCore::Whole(all, 11.0f));
            if (HitRegion* part = core_.AddHit(HitKind::Tool, tickId, Around({line.left + 7.0f, line.Centre().y}, 13.0f), 0, RenderCore::Round({line.left + 7.0f, line.Centre().y}, 7.0f))) part->partOf = id;
        }
        upcoming_.Done();
        return room;
    }

    // The next reminder, or that there is none. A click opens the list.
    void DrawNextCard(const State& tools, IslandUI::Ui& ui, const Box& card, bool live) {
        std::vector<Reminder> list = UpcomingReminders(tools);
        std::erase_if(list, [](const Reminder& r) { return r.removed; });   // there is nothing here to bring them back with but the menu
        CardText text{L"Reminders", L"None", L"Add one", 14.0f};
        if (!list.empty()) {
            const Reminder& next = list.front();
            std::wstring when = DescribeDueShort(next.dueUnix, *CurrentSettings());
            if (IslandUI::WidthOf(ui, when, 11.0f, DWRITE_FONT_WEIGHT_NORMAL) > card.W() - 22.0f) when = DescribeDay(LocalFromUnix(next.dueUnix));   // no room for the time as well
            text = {L"Next up", next.message.empty() ? std::wstring(L"Reminder") : next.message, std::move(when), 14.0f};
        }
        kit_.DrawCard(ui, ToolHit::kReminders, FluentGlyphs::kReminder, card, text, kit_.Mix(kMixNextUp, !list.empty()), IslandUI::White(Ink::kPrimary), live);
    }

    // What is coming up, soonest first. A click opens one for changing; its circle ticks it off.
    void DrawReminders(const State& tools, IslandUI::Ui& ui, double now, bool live) {
        kit_.BackButton(ui, L"Reminders", live);
        const D2D1_POINT_2F add{kHeader.right - 14.0f, kHeader.Centre().y};
        const std::vector<Reminder> list = UpcomingReminders(tools);
        const float empty = kit_.Mix(kMixNoReminders, list.empty());   // the button is in the middle then, and not up here
        const Pushed plus = kit_.RoundButton(ToolHit::kReminderNew, add, 14.0f, SystemColor::A(SystemColor::kOrange, 0.92f * (1.0f - empty)), live && !list.empty());
        kit_.Icon(FluentGlyphs::kAdd, add, 15.0f * plus.size, IslandUI::Black(0.9f * plus.alpha * (1.0f - empty)));
        if (empty > 0.01f || list.empty()) {   // it takes clicks from the start
            constexpr float kMiddle = 190.0f;
            kit_.Icon(FluentGlyphs::kReminder, {kMiddle, 78.0f}, 30.0f, SystemColor::A(SystemColor::kOrange, empty));
            kit_.Label(ui, L"No reminders", 15, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(IslandSpacing::kEdge, 98.0f, kRight, 118.0f), IslandUI::White(empty), DWRITE_TEXT_ALIGNMENT_CENTER);
            const wchar_t* const words = L"New reminder";
            const float wide = std::ceil(IslandUI::WidthOf(ui, words, 13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD));
            const Box button = Around({kMiddle, 142.0f}, (wide + 42.0f) * 0.5f, 14.0f);
            kit_.FillPill(button, SystemColor::A(SystemColor::kOrange, 0.92f * plus.alpha * empty));
            const D2D1_COLOR_F ink = IslandUI::Black(0.9f * plus.alpha * empty);
            kit_.Icon(FluentGlyphs::kAdd, {button.left + 18.0f, button.Centre().y}, 13.0f, ink);
            kit_.Label(ui, words, 13, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{button.left + 28.0f, button.top, button.right, button.bottom}, ink);
            if (live && list.empty()) core_.AddHit(HitKind::Tool, ToolHit::kReminderNew, button);
        }

        // The circles are in line with the arrow at the top, and the names with the page's.
        const auto settings = CurrentSettings();
        constexpr float kRowH = kReminderRowH, kBeyond = 8.0f;   // kBeyond: how far the light on a row goes past the page
        const Box view{kPage.left - kBeyond, 55.0f, kRight + kBeyond, 55.0f + 3.0f * kRowH};
        ScrollList& scroll = g_ui.reminderScroll;
        if (live && !list.empty()) core_.AddHit(HitKind::Tool, ToolHit::kReminderList, view);   // empty, the button is there
        BeginList(core_, scroll, view, kRowH * list.size());
        for (size_t i = 0; i < list.size(); ++i) {
            const Reminder& r = list[i];
            Row& row = rows_.Step(r.id, static_cast<float>(i) * kRowH);
            const float y = view.top + row.place - scroll.at;
            const int id = ToolHit::kReminderFirst + static_cast<int>(i), tickId = ToolHit::kReminderTick + static_cast<int>(i);
            const Box box = Box{view.left, y, view.right, y + kRowH}.Inset(0.0f, 1.0f);
            const auto [tick, words] = Columns(box.Inset(kBeyond, 0.0f), {Fixed(kBackIndent), Share()});
            if (live) {
                const D2D1_POINT_2F circle{tick.left + 8.0f, box.Centre().y};
                ListHit(view, id, box, RenderCore::Whole(box, 11.0f));
                if (HitRegion* part = ListHit(view, tickId, Around(circle, 15.0f), RenderCore::Round(circle, 8.0f))) part->partOf = id;
            }
            if (y > view.bottom || y + kRowH < view.top) continue;
            const auto [ticked, a] = Ticking(tools, r, row, now);
            if (ID2D1SolidColorBrush* b = i + 1 < list.size() ? core_.AcquireBrush(IslandUI::White(Fill::kLine * a)) : nullptr) {
                core_.target_->DrawLine({words.left, y + kRowH}, {kRight, y + kRowH}, b, 1.0f);
            }
            const float hv = kit_.Hover(id, tickId);
            if (hv > 0.003f || kit_.Press(id) > 0.003f) {
                if (ID2D1SolidColorBrush* b = core_.AcquireBrush(IslandUI::White((0.09f * hv + 0.03f * kit_.Press(id)) * a))) {
                    core_.target_->FillRoundedRectangle(D2D1::RoundedRect(box, 11.0f, 11.0f), b);
                }
            }
            DrawTick(D2D1::Point2F(tick.left + 8.0f, box.Centre().y), 8.0f, r.tickedAt > 0.0, ticked, kit_.Hover(tickId), a);
            kit_.Label(ui, r.message.empty() ? std::wstring(L"Reminder") : r.message, 13, DWRITE_FONT_WEIGHT_SEMI_BOLD, words.MiddleRow(30.0f).Top(16.0f).Inset(0.0f, -1.5f),
                       kit_.Between(IslandUI::White(Ink::kPrimary * a), SystemColor::A(SystemColor::kSecondaryLabel, a), ticked));
            const bool soon = r.dueUnix - UnixNowSeconds() < 3600;
            kit_.Label(ui, DescribeDue(r.dueUnix, *settings), 11, DWRITE_FONT_WEIGHT_NORMAL, words.MiddleRow(30.0f).Bottom(14.0f),
                       SystemColor::A(soon ? SystemColor::kOrange : SystemColor::kSecondaryLabel, a), DWRITE_TEXT_ALIGNMENT_LEADING, true);
        }
        rows_.Done();
        EndList(core_, scroll, view);
    }

    Ticked Ticking(const State& tools, const Reminder& r, Row& row, double now) {
        const float on = SmoothStep01(row.tick.Ramp(r.tickedAt > 0.0 ? 1.0f : 0.0f, 0.22f));
        float alpha = Clamp(row.shown, 0.0f, 1.0f);
        if (r.tickedAt > 0.0) {
            constexpr double kFade = 0.35;
            const double left = tools.LastTick() + kTickSec - now;
            alpha *= SmoothStep01(static_cast<float>(left / kFade));
            if (left > kFade) DrawAgainAt(now + left - kFade);
            else KeepAnimating();
        }
        return {on, alpha};
    }

    // The circle in front of a reminder. Done: a dot grows inside the ring while the ring takes its colour. Undone: the dot is gone at once and the ring fades
    // back. Pointing at it shows where the dot goes.
    void DrawTick(D2D1_POINT_2F c, float r, bool done, float on, float hover, float alpha) {
        if (ID2D1SolidColorBrush* b = core_.AcquireBrush(kit_.Between(IslandUI::White((0.35f + 0.15f * hover) * alpha), SystemColor::A(SystemColor::kOrange, alpha), on))) {
            core_.target_->DrawEllipse(D2D1::Ellipse(c, r, r), b, 1.4f);
        }
        constexpr float kDot = 0.64f, kFirst = 0.34f;   // of the ring
        const float hint = 0.22f * hover * (1.0f - on) * alpha;
        if (hint > 0.004f) core_.FillCircle(c, r * kDot, IslandUI::White(hint));
        if (!done) return;
        const float grown = ReduceMotion() ? 1.0f : on;
        core_.FillCircle(c, r * (kFirst + (kDot - kFirst) * grown), SystemColor::A(SystemColor::kOrange, (ReduceMotion() ? on : std::min(1.0f, on * 6.0f)) * alpha));
    }

    // A row's click area, as far as it shows. The keys get to the others too: those wait at the end of the list that they will
    // come in from, and so does the light on one of them, which never leaves the list.
    HitRegion* ListHit(const Box& view, int id, const Box& box, RenderCore::Outline outline) {
        const auto inside = [&](const Box& b) { return b.Moved(0.0f, std::max(0.0f, view.top - b.top) - std::max(0.0f, b.bottom - view.bottom)); };
        const Box seen{box.left, std::max(box.top, view.top), box.right, std::min(box.bottom, view.bottom)};
        outline.box = inside(outline.box);
        constexpr float kLeast = 6.0f;
        const bool there = seen.H() > kLeast;
        // Waiting, it is no taller than what may still show of the row at that end, so that it never comes before that one.
        const Box waiting = box.top < view.top ? Box{box.left, view.top, box.right, view.top + kLeast} : Box{box.left, view.bottom - kLeast, box.right, view.bottom};
        HitRegion* hit = core_.AddHit(HitKind::Tool, id, there ? seen : waiting, 0, outline);
        if (hit) hit->outOfSight = !there;
        return hit;
    }

   private:
    RowSet rows_, upcoming_;   // on their page, and beside the calendar
    Animated packed_;        // how far the calendar's day has made room for them
};

}  // namespace Tools
