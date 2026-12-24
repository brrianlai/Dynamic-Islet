// The reminders: their page, the card of the next one, and those beside the calendar.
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
    // Semibold words on one line or two, with an ellipsis if they need more.
    struct Lines { IDWriteTextLayout* layout = nullptr; float height = 0.0f, line = 0.0f; };
    // How far a reminder is ticked off, and how solid it is: it fades just before it goes. A repeating one stays.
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
            kit_.Label(ui, r.message.empty() ? std::wstring(L"Reminder") : r.message, 12, DWRITE_FONT_WEIGHT_NORMAL, words.Top(15.0f),
                       kit_.Between(IslandUI::White((Ink::kPrimary + (1.0f - Ink::kPrimary) * lit) * a), SystemColor::A(SystemColor::kSecondaryLabel, a), ticked));
            const bool again = r.ComesBack(), soon = r.dueUnix - UnixNowSeconds() < 3600;
            kit_.Label(ui, DescribeDueShort(again ? TimeAfterThis(r, UnixNowSeconds()) : r.dueUnix, settings), 10.5f, DWRITE_FONT_WEIGHT_NORMAL, words.Bottom(14.0f),
                       SystemColor::A(soon && !again ? SystemColor::kOrange : SystemColor::kSecondaryLabel, a), DWRITE_TEXT_ALIGNMENT_LEADING, true);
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
        const Pushed plus = kit_.RoundButton(ToolHit::kReminderNew, add, 14.0f, SystemColor::A(SystemColor::kOrange, 0.92f), live);
        kit_.Icon(FluentGlyphs::kAdd, add, 15.0f * plus.size, IslandUI::Black(0.9f * plus.alpha));
        const std::vector<Reminder> list = UpcomingReminders(tools);
        const float empty = kit_.Mix(kMixNoReminders, list.empty());
        if (empty > 0.01f) {
            kit_.Icon(FluentGlyphs::kReminder, D2D1::Point2F(190.0f, 90.0f), 30.0f, IslandUI::White(0.26f * empty));
            kit_.Label(ui, L"Nothing coming up", 13, DWRITE_FONT_WEIGHT_MEDIUM, D2D1::RectF(IslandSpacing::kEdge, 114.0f, kRight, 134.0f),
                       SystemColor::A(SystemColor::kSecondaryLabel, empty), DWRITE_TEXT_ALIGNMENT_CENTER);
            if (live) core_.AddHit(HitKind::Tool, ToolHit::kReminderNew, D2D1::RectF(110.0f, 66.0f, 270.0f, 142.0f));
        }

        // The next one has a card of its own, the width of the page when it is alone. The rest are listed beside it.
        const auto settings = CurrentSettings();
        const float alone = kit_.Mix(kMixOneReminder, list.size() == 1);
        const Box body{kPage.left, 56.0f, kPage.right, 168.0f};
        const Box card = body.Left(154.0f + (body.W() - 154.0f) * alone);
        constexpr float kRowH = kReminderRowH;
        if (!list.empty()) DrawNextUp(tools, list[0], rows_.Step(list[0].id, -kRowH), ui, card, *settings, now, live, std::all_of(list.begin(), list.end(), [](const Reminder& r) { return r.Leaves(); }));

        const Box view{card.right + 8.0f, body.top, kRight + 8.0f, body.bottom};
        ScrollList& scroll = g_ui.reminderScroll;
        if (live) core_.AddHit(HitKind::Tool, ToolHit::kReminderList, view);
        BeginList(core_, scroll, view, kRowH * (list.empty() ? 0 : list.size() - 1));
        for (size_t i = 1; i < list.size(); ++i) {
            const Reminder& r = list[i];
            Row& row = rows_.Step(r.id, static_cast<float>(i - 1) * kRowH);
            const float y = view.top + row.place - scroll.at;
            const int id = ToolHit::kReminderFirst + static_cast<int>(i), tickId = ToolHit::kReminderTick + static_cast<int>(i);
            const Box box = Box{view.left, y, view.right, y + kRowH}.Inset(0.0f, 1.0f);
            const auto [tick, words] = Columns(box.Inset(8.0f, 0.0f), {Fixed(25.0f), Share()});
            if (live) {
                const D2D1_POINT_2F circle{tick.left + 8.0f, box.Centre().y};
                ListHit(view, id, box, RenderCore::Whole(box, 11.0f));
                if (HitRegion* part = ListHit(view, tickId, Around(circle, 15.0f), RenderCore::Round(circle, 8.0f))) part->partOf = id;
            }
            if (y > view.bottom || y + kRowH < view.top) continue;
            const auto [ticked, a] = Ticking(tools, r, row, now);
            const float hv = kit_.Hover(id, tickId);
            if (hv > 0.003f || kit_.Press(id) > 0.003f) {
                if (ID2D1SolidColorBrush* b = core_.AcquireBrush(IslandUI::White((0.09f * hv + 0.03f * kit_.Press(id)) * a))) {
                    core_.target_->FillRoundedRectangle(D2D1::RoundedRect(box, 11.0f, 11.0f), b);
                }
            }
            DrawTick(D2D1::Point2F(tick.left + 8.0f, box.Centre().y), 8.0f, r.tickedAt > 0.0, ticked, kit_.Hover(tickId), a);
            const bool again = r.repeat != Repeat::Never;
            // Ticked off, a repeating one already says when it is back.
            std::wstring when = r.ComesBack() ? L"Next: " + DescribeDue(TimeAfterThis(r, UnixNowSeconds()), *settings) : DescribeDue(r.dueUnix, *settings);
            if (again) {
                const std::wstring often = std::wstring(L"  \u00B7  ") + kRepeatNames[static_cast<int>(r.repeat)];
                if (!r.ComesBack() && IslandUI::WidthOf(ui, when + often, 11.0f, DWRITE_FONT_WEIGHT_NORMAL) > kRight - words.left) {
                    when = DescribeDueShort(r.dueUnix, *settings);   // no room for the time as well
                }
                when += often;
            }
            kit_.Label(ui, r.message.empty() ? std::wstring(L"Reminder") : r.message, 13, DWRITE_FONT_WEIGHT_SEMI_BOLD, words.MiddleRow(30.0f).Top(16.0f),
                       kit_.Between(IslandUI::White(Ink::kPrimary * a), SystemColor::A(SystemColor::kSecondaryLabel, a), ticked));
            const bool soon = r.dueUnix - UnixNowSeconds() < 3600 && !r.ComesBack();
            kit_.Label(ui, when, 11, DWRITE_FONT_WEIGHT_NORMAL, words.MiddleRow(30.0f).Bottom(14.0f),
                       SystemColor::A(soon ? SystemColor::kOrange : SystemColor::kSecondaryLabel, a), DWRITE_TEXT_ALIGNMENT_LEADING, true);
        }
        rows_.Done();
        EndList(core_, scroll, view);
    }

    // The card of the next reminder: the day or how soon, its name on up to two lines, the time, and in front of it a circle
    // to tick it off. `last`: nothing stays after it, so the card fades with it.
    void DrawNextUp(const State& tools, const Reminder& r, Row& row, IslandUI::Ui& ui, const Box& card, const Settings& settings, double now, bool live, bool last) {
        const int id = ToolHit::kReminderFirst, tickId = ToolHit::kReminderTick;
        const auto [ticked, solid] = Ticking(tools, r, row, now);
        const bool here = nextUpSeen_.Here();
        if (std::exchange(nextUp_, r.id) != r.id) nextUpIn_ = here ? 0.0f : 1.0f;   // another one has moved up: it fades in
        const float a = solid * Clamp(nextUpIn_.To(1.0f, Springs::kChange), 0.0f, 1.0f);
        if (ID2D1SolidColorBrush* b = core_.AcquireBrush(IslandUI::White((Fill::kCard + Fill::kHover * kit_.Hover(id, tickId)) * (last ? solid : 1.0f)))) {
            core_.target_->FillRoundedRectangle(D2D1::RoundedRect(card, 18.0f, 18.0f), b);
        }

        const int64_t nowUnix = UnixNowSeconds();
        const bool again = r.repeat != Repeat::Never, back = r.ComesBack();
        const int64_t at = back ? TimeAfterThis(r, nowUnix) : r.dueUnix;
        const bool soon = at - nowUnix < 3600;
        const SYSTEMTIME due = LocalFromUnix(at);
        std::wstring time = FormatIslandTime(due, settings.clockFollowSystem, settings.use24HourClock, false);
        if (again) time += std::wstring(L"  \u00B7  ") + kRepeatNames[static_cast<int>(r.repeat)];

        // In the middle of the card, whether the name takes one line or two. The circle is on the first.
        const auto [tick, words] = Columns(card.Inset(12.0f, 0.0f), {Fixed(27.0f), Share()});
        const D2D1_COLOR_F quiet = SystemColor::A(SystemColor::kSecondaryLabel, a);
        const Lines name = TwoLines(ui, r.message.empty() ? std::wstring(L"Reminder") : r.message, 16.0f, words.W());
        constexpr float kSmall = 16.0f, kGap = 2.0f;
        const float top = card.Centre().y - 0.5f * (2.0f * (kSmall + kGap) + name.height), title = top + kSmall + kGap;
        kit_.Label(ui, (back ? L"Next: " : L"") + (soon ? DescribeDue(at, settings) : DescribeDay(due)), 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{words.left, top, words.right, top + kSmall},
                   soon ? SystemColor::A(SystemColor::kOrange, a) : quiet, DWRITE_TEXT_ALIGNMENT_LEADING, true);
        if (ID2D1SolidColorBrush* b = name.layout ? core_.AcquireBrush(kit_.Between(IslandUI::White(a), quiet, ticked)) : nullptr) {
            TextCache::DrawLayout(core_.target_.Get(), {words.left, title}, name.layout, b, D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }
        const float under = title + name.height + kGap;
        kit_.Label(ui, time, 12, DWRITE_FONT_WEIGHT_NORMAL, Box{words.left, under, words.right, under + kSmall}, quiet, DWRITE_TEXT_ALIGNMENT_LEADING, true);
        const D2D1_POINT_2F circle{tick.left + 9.0f, title + name.line * 0.5f + 0.5f};
        DrawTick(circle, 9.0f, r.tickedAt > 0.0, ticked, kit_.Hover(tickId), a);
        if (live) {
            core_.AddHit(HitKind::Tool, id, card, 0, RenderCore::Outline(RenderCore::Whole(card, 18.0f)));
            if (HitRegion* part = core_.AddHit(HitKind::Tool, tickId, Around(circle, 16.0f), 0, RenderCore::Round(circle, 9.0f))) part->partOf = id;
        }
    }
    Lines TwoLines(IslandUI::Ui& ui, const std::wstring& text, float px, float width) {
        IDWriteTextFormat* font = ui.Font(px, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        if (!font) return {};
        font->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        font->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        font->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
        IDWriteTextLayout* layout = TextCache::Get(ui.dw, text, font, width, px * 2.8f);
        ComPtr<IDWriteInlineObject> dots;
        UINT32 lines = 0;
        if (layout && SUCCEEDED(ui.dw->CreateEllipsisTrimmingSign(font, &dots))) {
            const DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
            layout->SetTrimming(&trim, dots.Get());
        }
        font->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        if (!layout) return {};
        layout->GetLineMetrics(nullptr, 0, &lines);
        std::vector<DWRITE_LINE_METRICS> line(lines);
        if (lines == 0 || FAILED(layout->GetLineMetrics(line.data(), lines, &lines))) return {};
        return {layout, line[0].height * static_cast<float>(std::min(lines, 2u)), line[0].height};
    }
    Ticked Ticking(const State& tools, const Reminder& r, Row& row, double now) {
        const float on = SmoothStep01(row.tick.Ramp(r.tickedAt > 0.0 ? 1.0f : 0.0f, 0.22f));
        float alpha = Clamp(row.shown, 0.0f, 1.0f);
        if (r.Leaves()) {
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
        const bool there = seen.H() > 6.0f;
        HitRegion* hit = core_.AddHit(HitKind::Tool, id, there ? seen : inside(box), 0, outline);
        if (hit) hit->outOfSight = !there;
        return hit;
    }

   private:
    RowSet rows_, upcoming_;   // on their page, and beside the calendar
    Animated packed_;        // how far the calendar's day has made room for them
    int64_t nextUp_ = 0;   // the one on the card, which fades in
    Animated nextUpIn_;
    Presence nextUpSeen_;
};

}  // namespace Tools
