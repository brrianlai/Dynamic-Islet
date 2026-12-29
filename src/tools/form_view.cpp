// The forms: a timer of any length, a reminder, and the month to pick its day from. What is typed is in forms.cpp.
namespace Tools {

class FormView : ToolPart {
   public:
    using ToolPart::ToolPart;

    static constexpr float kLinePad = 10.0f;
    static constexpr float kFade = 22.0f, kSeen = 16.0f;   // for a name that is too long: its fade, and what shows beside the caret
    static constexpr float kTileRadius = 20.0f, kDayRadius = 14.0f;

    // Enter with nothing to start or save shakes the fields.
    float Shake(double now) {
        const float el = MotionSince(g_form.refusedAt, now);
        if (el < 0.0f || el > 0.5f) return 0.0f;
        KeepAnimating();
        return 6.0f * std::exp(-el * 7.0f) * std::sin(el * 38.0f);
    }

    // It scrolls to keep the caret in view: at once for what is typed, and gliding when the keys come, go, or leap to an end.
    void DrawField(IslandUI::Ui& ui, int id, D2D1_RECT_F box, float px, const wchar_t* hint, double now, bool live) {
        TextField& field = *g_form.Text(id);
        const bool typing = live && IslandKeys::active && g_form.focus == id;
        const float round = 9.0f;
        core_.FillRound(box, round, IslandUI::White(Fill::kCard * kit_.Hover(id) * (1.0f - kit_.Focused(id, live))));
        if (live) core_.AddHit(HitKind::Tool, id, box);
        kit_.KeysHere(id, box, round, live && g_form.tabbed);

        const float inner = box.right - box.left - 2.0f * kLinePad;
        IDWriteTextFormat* font = ui.Font(px, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        if (!font || !core_.dwriteFactory_ || inner <= 0.0f) return;
        font->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        font->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        font->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        IDWriteTextLayout* layout = TextCache::Get(core_.dwriteFactory_.Get(), field.text, font, 8000.0f, box.bottom - box.top);
        auto xOf = [&](size_t pos) {
            DWRITE_HIT_TEST_METRICS m{};
            float x = 0.0f, y = 0.0f;
            if (layout) layout->HitTestTextPosition(static_cast<UINT32>(pos), FALSE, &x, &y, &m);
            return x;
        };
        const float width = xOf(field.text.size());
        float left = box.left + kLinePad;
        // A click lands where it was made, before the line scrolls under it.
        if (typing && g_form.clickFraction >= 0.0f) {
            const float x = box.left + g_form.clickFraction * (box.right - box.left) - left + fieldScroll_;
            BOOL trailing = FALSE, inside = FALSE;
            DWRITE_HIT_TEST_METRICS m{};
            size_t pos = 0;
            if (layout && SUCCEEDED(layout->HitTestPoint(x, 1.0f, &trailing, &inside, &m))) {
                pos = m.textPosition + (trailing ? m.length : 0);
            }
            field.MoveTo(pos, false);
        }
        if (typing) {
            const float caret = xOf(field.caret);
            const float ahead = caret < width - 0.5f ? kSeen : 0.0f;   // some of what comes next, clear of the fade
            field.scroll = std::clamp(field.scroll, caret - inner + ahead, std::max(caret - inner + ahead, caret - kSeen));
        } else {
            field.scroll = 0.0f;   // left alone, it shows its beginning
        }
        field.scroll = std::clamp(field.scroll, 0.0f, std::max(0.0f, width - inner));
        const float scroll = GlideTo(field, typing);
        left -= scroll;
        if (typing) g_form.clickFraction = -1.0f;

        const float cy = (box.top + box.bottom) * 0.5f, half = px * 0.64f, textTop = box.top + kit_.CapsOf(ui, px, DWRITE_FONT_WEIGHT_SEMI_BOLD).shift;
        core_.target_->PushAxisAlignedClip(D2D1::RectF(box.left + kLinePad - 2.0f, box.top, box.right - kLinePad + 2.0f, box.bottom),
                                           D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        const float caretSeen = SmoothStep01(caretSeen_.Ramp(typing ? 1.0f : 0.0f, Fades::kGone.sec));   // the selection's too
        if (field.HasSelection() && caretSeen > 0.003f) {
            if (ID2D1SolidColorBrush* b = core_.AcquireBrush(SystemColor::A(SystemColor::kOrange, 0.42f * caretSeen))) {
                core_.target_->FillRoundedRectangle(
                    D2D1::RoundedRect(D2D1::RectF(left + xOf(field.SelStart()) - 1.0f, cy - half, left + xOf(field.SelEnd()) + 1.0f, cy + half),
                                      3.0f, 3.0f), b);
            }
        }
        if (layout) {
            // It fades out at the end where there is more. The fade grows with what is cut off, so it never pops in.
            const float from = box.left + kLinePad - 2.0f, to = box.right - kLinePad + 2.0f, long_ = to - from;
            const float before = std::clamp(2.0f * scroll, 0.0f, kFade) / long_, after = std::clamp(2.0f * (width - inner - scroll), 0.0f, kFade) / long_;
            const D2D1_COLOR_F ink = IslandUI::White(Ink::kPrimary), none = IslandUI::White(0.0f);
            const D2D1_GRADIENT_STOP stops[] = {{0.0f, before > 0.0f ? none : ink}, {before, ink}, {1.0f - after, ink}, {1.0f, after > 0.0f ? none : ink}};
            ID2D1Brush* b = core_.AcquireBrush(ink);
            if (before > 0.0f || after > 0.0f) b = core_.UseLinearGradient(fieldFade_, stops, 4, {from, 0.0f}, {to, 0.0f});
            if (b) {
                TextCache::DrawLayout(core_.target_.Get(), D2D1::Point2F(left, textTop), layout, b);
            }
        }
        const float blink = static_cast<float>(std::fmod(std::max(0.0, now - g_form.caretAt), 1.06));
        const float caretA = caretSeen * (1.0f - SmoothStep01((blink - 0.46f) / 0.12f) + SmoothStep01((blink - 0.94f) / 0.12f));
        if (!field.HasSelection() && caretA > 0.01f) {
            if (ID2D1SolidColorBrush* b = core_.AcquireBrush(SystemColor::A(SystemColor::kOrange, caretA))) {
                const float x = left + xOf(field.caret);
                core_.target_->FillRectangle(D2D1::RectF(x - 0.8f, cy - half, x + 0.8f, cy + half), b);
            }
        }
        core_.target_->PopAxisAlignedClip();
        if (field.text.empty() && hint) {
            kit_.Label(ui, hint, px, DWRITE_FONT_WEIGHT_MEDIUM, D2D1::RectF(box.left + kLinePad, box.top, box.right - kLinePad, box.bottom),
                       SystemColor::kFaintLabel);
        }
        if (typing) KeepAnimatingGently();
    }

    // Where the field shows its text from.
    float GlideTo(TextField& field, bool typing) {
        const bool turned = std::exchange(fieldTyping_, typing) != typing, leapt = std::exchange(field.leapt, false);
        const bool typed = std::exchange(fieldText_, field.text) != field.text;
        fieldGlides_ = !typed && (fieldGlides_ || turned || leapt);
        if (!fieldGlides_) fieldScroll_ = field.scroll;
        fieldScroll_.To(field.scroll, Springs::kSlide, 0.05f);
        fieldGlides_ = fieldScroll_.Moving();
        return fieldScroll_;
    }
    Animated fieldScroll_;   // on its way to the field's own

    // A cross to leave the form, its name to type where a page has its title, and a check mark that finishes it.
    void FormHeader(IslandUI::Ui& ui, const wchar_t* hint, double now, bool live, bool changing = false) {
        constexpr float kR = 14.0f;
        // In the place of other pages' arrow: a circle only under the pointer.
        const D2D1_POINT_2F leave{kHeader.left + 5.0f, kHeader.Center().y}, finish{kHeader.right - kR, leave.y};
        const float hover = kit_.Hover(ToolHit::kBack), size = 1.0f - 0.5f * PointerMotion::kSink * kit_.Press(ToolHit::kBack);
        if (hover > 0.003f) core_.FillCircle(leave, kR * size, IslandUI::White(Fill::kButton * hover));
        kit_.KeysHere(ToolHit::kBack, Around(leave, 11.0f), 11.0f, live);
        kit_.Icon(FluentGlyphs::kDismiss, leave, 15.5f * size, IslandUI::White(0.9f + 0.1f * hover));
        if (live) core_.AddHit(HitKind::Tool, ToolHit::kBack, Around(leave, 16.0f));
        Box line{kHeader.left + kBackIndent - kLinePad, kHeader.top, finish.x - kR - (changing ? 12.0f : 6.0f), kHeader.bottom};
        if (changing) {
            // Turns red once the pointer or the keys are on it.
            const D2D1_POINT_2F bin = line.CutRight(2.0f * kR, 4.0f).Center();
            const float over = kit_.Hover(ToolHit::kDelete), warns = std::max(over, kit_.Focused(ToolHit::kDelete, live)), sunk = 1.0f - 0.5f * PointerMotion::kSink * kit_.Press(ToolHit::kDelete);
            if (over > 0.003f) core_.FillCircle(bin, kR * sunk, SystemColor::A(SystemColor::kSoftRed, Tint::kTrack * over));
            kit_.KeysHere(ToolHit::kDelete, Around(bin, 11.0f), 11.0f, live);
            kit_.Icon(FluentGlyphs::kDelete, bin, 17.0f * sunk, IslandUI::Mix(SystemColor::kSecondaryLabel, SystemColor::kSoftRed, warns));
            if (live) core_.AddHit(HitKind::Tool, ToolHit::kDelete, Around(bin, 16.0f));
        }
        DrawField(ui, ToolHit::kFieldMessage, line, 15.0f, hint, now, live);
        const float ready = kit_.Mix(kMixReady, g_form.CanFinish());
        const Pushed b = kit_.RoundButton(ToolHit::kSubmit, finish, kR, IslandUI::Mix(IslandUI::White(Fill::kCard), SystemColor::kOrange, ready), live);
        kit_.KeysHere(ToolHit::kSubmit, Around(finish, kR), kR, live);
        kit_.Icon(FluentGlyphs::kCheck, finish, 17.0f * b.size, SystemColor::A(IslandUI::Mix(IslandUI::White(0.35f), IslandUI::Black(Ink::kOnTint), ready), b.alpha));
    }

    // Large numbers
    //
    // Each has two places that stay where they are, whatever is typed. A digit fades into its place, and the orange behind the
    // number that the keys go to glides from one to the next.
    struct Place {
        wchar_t shown = 0, before = 0;
        double at = -10.0, changed = -10.0;
        Presence seen;
    };
    static constexpr float kNumberPad = 4.0f, kNumberHalf = 25.0f, kUnset = 0.32f;   // how much of a zero that isn't typed shows
    float DigitWidth(IslandUI::Ui& ui) { return std::round(kit_.WidthOfTime(ui, L"0", kFigurePx, true)); }
    void DrawPlace(IslandUI::Ui& ui, Place& place, wchar_t digit, float x, float y, float width, const D2D1_COLOR_F& ink) {
		const TextCache::Row textRow(&place, 0);
        const bool here = place.seen.Here();
        if (digit != place.shown) {
            // One after another, as with the wheel, they are there at once: there is no time to fade.
            const bool quick = MotionSince(std::exchange(place.changed, g_frame.now), g_frame.now) < 0.15f;
            place.before = std::exchange(place.shown, digit);
            place.at = here && !quick ? g_frame.now : -10.0;
        }
        const float since = MotionSince(place.at, g_frame.now);
        const TextTurn turn = TextTurn::At(since, kFigurePx);
        if (since < TextTurn::kSec) KeepAnimating();
        const auto draw = [&](wchar_t c, float alpha, float dy) {
            if (c && alpha > 0.003f) kit_.Label(ui, std::wstring(1, c), kFigurePx, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{x - 10.0f, y - 36.0f + dy, x + width + 10.0f, y + 36.0f + dy},
                                                SystemColor::A(ink, alpha), DWRITE_TEXT_ALIGNMENT_CENTER, true);
        };
        draw(place.before, turn.goneAlpha, turn.goneDy);
        draw(place.shown, turn.alpha, turn.dy);
    }
    // Returns where it ends. `clock`: of a time of day. `tile`: what it lies on, and takes the click for it.
    float BigNumber(IslandUI::Ui& ui, int id, float left, float y, bool live, const D2D1_COLOR_F& ink, bool clock, const Box* tile = nullptr) {
        const NumberField& number = *g_form.Number(id);
        const bool out = number.text.empty();
        const std::wstring& text = out ? number.before : number.text;
        const bool one = text.size() < 2, bare = clock && g_form.use12 && id == ToolHit::kFieldHours;   // "9", not "09"
        const wchar_t first = !one ? text[0] : bare ? 0 : L'0', second = text.empty() ? L'0' : text.back();
        // Faint: a leading zero that nobody typed, a number that was taken out, and a timer's hours without any.
        const bool faintFirst = out || (first == L'0' && (!clock || one)), faintSecond = out || (!clock && number.fresh && number.Value() == 0);
        const float width = DigitWidth(ui), end = left + 2.0f * width;
        const Box box{left - kNumberPad, y - kNumberHalf, end + kNumberPad, y + kNumberHalf};
        if (!tile) core_.FillRound(box, 9.0f, IslandUI::White(Fill::kCard * kit_.Hover(id) * (1.0f - kit_.Focused(id, live))));
        if (live) core_.AddHit(HitKind::Tool, id, tile ? *tile : box);
        const size_t place = static_cast<size_t>(id - ToolHit::kFieldHours) * 2;
        const auto shown = [&](int key, bool faint) { return SystemColor::A(ink, 1.0f - (1.0f - kUnset) * kit_.Mix(id * 4 + key, faint)); };
        DrawPlace(ui, places_[place], first, left, y, width, shown(1, faintFirst));
        DrawPlace(ui, places_[place + 1], second, left + width, y, width, shown(2, faintSecond));
        return end;
    }
    // Behind the number, or AM and PM, that the keys go to. Coming from somewhere else, it fades in in place.
    void NumberFocus(const std::optional<Box>& at, float aside, float radius = 9.0f) {
        const float on = std::clamp(focusOn_.To(at ? 1.0f : 0.0f, Springs::kChange), 0.0f, 1.0f);
        if (at) {
            const float to[] = {at->left, at->top, at->right, at->bottom};
            for (size_t i = 0; i < focus_.size(); ++i) {
                if (on < 0.15f || g_store.keys.held) focus_[i] = to[i];
                else focus_[i].Travel(to[i], Springs::kFocus, 0.05f);
            }
        }
        if (on > 0.01f) core_.FillRound(Box{focus_[0], focus_[1], focus_[2], focus_[3]}.Moved(aside, 0.0f), radius, SystemColor::A(SystemColor::kOrange, Tint::kSelected * on));
    }
    // nullopt: the keys go elsewhere, or nowhere.
    std::optional<Box> FocusOn(float width, float y, bool live, const std::function<float(int)>& leftOf, const std::optional<Box>& half) {
        if (!live || !IslandKeys::active) return {};
        if (g_form.Number(g_form.focus)) return Box{leftOf(g_form.focus) - kNumberPad, y - kNumberHalf, leftOf(g_form.focus) + 2.0f * width + kNumberPad, y + kNumberHalf};
        return g_form.focus == ToolHit::kAmPm ? half : std::nullopt;
    }
    void DrawTimerForm(IslandUI::Ui& ui, double now, bool live) {
        FormHeader(ui, L"Timer name", now, live);
        static constexpr const wchar_t* kUnits[3] = {L"hours", L"minutes", L"seconds"};
        const Box all{kPage.left, kPageTop, kPage.right, kPage.bottom};
        const float aside = Shake(now), width = DigitWidth(ui);
        const auto tile = [&](int i) { return Cell(all, 3, 1, i, kApart); };
        for (int i = 0; i < 3; ++i) {
            const int id = ToolHit::kFieldHours + i;
            const float fill = Fill::kCard + (Fill::kLit - Fill::kCard) * kit_.Hover(id);
            core_.FillRound(tile(i).Moved(aside, 0.0f), kTileRadius, IslandUI::White(fill * (1.0f - kit_.Focused(id, live))));
        }
        const bool typing = live && IslandKeys::active && g_form.Number(g_form.focus);
        NumberFocus(typing ? std::optional(tile(g_form.focus - ToolHit::kFieldHours)) : std::nullopt, aside, kTileRadius);
        for (int i = 0; i < 3; ++i) {
            const Box box = tile(i).Moved(aside, 0.0f);
            const int id = ToolHit::kFieldHours + i, count = g_form.Number(id)->Value();
            const float lit = kit_.Focused(id, live);
            BigNumber(ui, id, box.Center().x - width, box.top + 45.0f, live, IslandUI::Mix(IslandUI::White(Ink::kPrimary), SystemColor::kOrange, lit), false, &box);
            const std::wstring unit = kUnits[i];
            kit_.SwapLabel(ui, id, count == 1 ? unit.substr(0, unit.size() - 1) : unit, 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{box.left, box.top + 72.0f, box.right, box.top + 90.0f},
                           IslandUI::Mix(SystemColor::kSecondaryLabel, SystemColor::kOrange, lit), DWRITE_TEXT_ALIGNMENT_CENTER);
        }
    }

    void ArrowButton(int id, D2D1_POINT_2F c, bool back, bool live, bool enabled) {
        const float on = kit_.Mix(id * 4 + 1, enabled), hv = kit_.Hover(id) * on;
        core_.FillCircle(c, 13.0f * (1.0f - 0.5f * PointerMotion::kSink * kit_.Press(id)), IslandUI::White((Fill::kButton + (Fill::kLit - Fill::kButton) * hv) * (0.4f + 0.6f * on)));
        D2D1_MATRIX_3X2_F old;
        core_.target_->GetTransform(&old);
        if (!back) core_.target_->SetTransform(D2D1::Matrix3x2F::Scale(-1.0f, 1.0f, c) * old);
        kit_.Icon(FluentGlyphs::kChevronLeft, c, 16.0f, IslandUI::White(0.25f + 0.68f * on));
        core_.target_->SetTransform(old);
        kit_.KeysHere(id, Around(c, 13.0f), 13.0f, live && enabled);
        if (live && enabled) core_.AddHit(HitKind::Tool, id, Around(c, 16.0f));
    }

    // The time to type, and the days to click.
    static constexpr float kSoonW = 84.0f;
    static constexpr Box kDays = kPage.Bottom(44.0f);
    void DrawReminderForm(IslandUI::Ui& ui, const Settings& settings, double now, bool live) {
        FormHeader(ui, L"New reminder", now, live, g_form.reminderId != 0);

        g_form.UseClock(Uses12Hours(settings));
        g_form.Settle();
        if (g_form.Typing()) DrawAgainAt(g_form.typedAt + ToolForm::kTypingSec + 0.01);   // then the day goes along
        if (const int64_t left = g_form.Due() - UnixNowSeconds(); left > 0 && left < kDaySec) DrawAgainAt(now + static_cast<double>(left) + 0.5);   // then it has passed
        DrawTimeOfDay(ui, now, live);
        static constexpr const wchar_t* kSoon[ToolHit::kSoonCount] = {L"In 15 min", L"In 1 hour"};
        for (int k = 0; k < ToolHit::kSoonCount; ++k) {
            const Box soon = Cell(Box{kPage.right - kSoonW, kPageTop, kPage.right, kDays.top - kApart}, 1, ToolHit::kSoonCount, k, kApart);
            kit_.PillButton(ui, ToolHit::kSoonFirst + k, soon, kSoon[k], IslandUI::White(Ink::kPrimary), live);
        }
        DrawDays(ui, live);
    }
    void DrawTimeOfDay(IslandUI::Ui& ui, double now, bool live) {
        const float width = DigitWidth(ui), colon = std::round(kit_.WidthOfTime(ui, L":", kFigurePx, true)), aside = Shake(now), left = kPage.left - 2.0f + aside;
        const float minutes = left + 2.0f * width + colon, end = minutes + 2.0f * width, half = end + 6.0f;
        const auto onLine = [&](float px) { return kit_.OnLine(ui, kTimeY, kFigurePx, px); };   // smaller words beside the digits
        constexpr float kHalfPx = 22.0f;
        const Box amPm{half, onLine(kHalfPx) - 15.0f, half + 46.0f, onLine(kHalfPx) + 15.0f};
        NumberFocus(FocusOn(width, kTimeY, live, [&](int id) { return (id == ToolHit::kFieldHours ? left : minutes) - aside; }, g_form.use12 ? std::optional(amPm.Moved(-aside, 0.0f)) : std::nullopt), aside);
        BigNumber(ui, ToolHit::kFieldHours, left, kTimeY, live, SystemColor::kOrange, true);
        kit_.Label(ui, L":", kFigurePx, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{left + 2.0f * width, kTimeY - 36.0f, minutes + 20.0f, kTimeY + 36.0f}, SystemColor::kOrange, DWRITE_TEXT_ALIGNMENT_LEADING, true);
        BigNumber(ui, ToolHit::kFieldMinutes, minutes, kTimeY, live, SystemColor::kOrange, true);
        if (const float there = kit_.Mix(kMixHalf, g_form.use12); there > 0.003f) {
            const float hover = kit_.Hover(ToolHit::kAmPm), press = kit_.Press(ToolHit::kAmPm);
            const D2D1_COLOR_F ink = IslandUI::Mix(IslandUI::Mix(SystemColor::kSecondaryLabel, IslandUI::White(1.0f), 0.6f * hover), SystemColor::kOrange, kit_.Focused(ToolHit::kAmPm, live));
            kit_.SwapLabel(ui, ToolHit::kAmPm, g_form.pm ? L"PM" : L"AM", kHalfPx, DWRITE_FONT_WEIGHT_SEMI_BOLD, amPm, SystemColor::A(ink, there * (1.0f - Ink::kPressed * press)), DWRITE_TEXT_ALIGNMENT_CENTER);
            if (live && g_form.use12) core_.AddHit(HitKind::Tool, ToolHit::kAmPm, amPm);
        }
        // Today was picked, and that time is over: it says so beside the time, and louder if it is to be saved anyway.
        if (const float late = kit_.Mix(kMixLate, g_form.Passed()); late > 0.003f) {
            const float since = MotionSince(g_form.refusedAt, now), loud = since < 0.0f || since > 1.4f ? 0.0f : FadeIn(since, Fades::kGone) * FadeOut(since, Fades::kHint), y = onLine(12.0f);
            if (since >= 0.0f && since < 1.4f) KeepAnimating();
            kit_.Label(ui, L"In the past", 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{(g_form.use12 ? half + 52.0f : end + 14.0f), y - 9.0f, kPage.right - kSoonW - 4.0f, y + 9.0f},
                       SystemColor::A(IslandUI::Mix(SystemColor::kSecondaryLabel, IslandUI::White(Ink::kPrimary), loud), late));
        }
    }
    // Today and the four days after it, and then the calendar, which shows the day that was picked there.
    void DrawDays(IslandUI::Ui& ui, bool live) {
        const SYSTEMTIME today = Today();
        int chosen = ToolHit::kDayCount;
        for (int k = 0; k < ToolHit::kDayCount; ++k) if (SameDay(g_form.day, AddDays(today, k))) chosen = k;
        constexpr int kTiles = ToolHit::kDayCount + 1;
        const auto tile = [](int k) { return Cell(kDays, kTiles, 1, k, kApart); };
        const float step = tile(1).left - tile(0).left;
        std::wstring names[kTiles], numbers[kTiles];
        const auto nameAt = [&](int k) { return tile(k).Top(16.0f).Moved(0.0f, 5.0f); };
        const auto number = [&](int k, const D2D1_COLOR_F& color) {
            kit_.Label(ui, numbers[k], 14.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, tile(k).Bottom(20.0f).Moved(0.0f, -4.0f), color, DWRITE_TEXT_ALIGNMENT_CENTER, true);
        };
        const auto name = [&](int k, const D2D1_COLOR_F& color) {
            kit_.SwapLabel(ui, k < ToolHit::kDayCount ? ToolHit::kDayRow + k : ToolHit::kDayLabel, names[k], 11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, nameAt(k), color, DWRITE_TEXT_ALIGNMENT_CENTER);
        };
        // The last one is a calendar until a day has been picked there.
        const auto calendar = [&](const D2D1_COLOR_F& color, float alpha) {
            if (alpha > 0.003f) kit_.Icon(FluentGlyphs::kCalendar, tile(ToolHit::kDayCount).Bottom(20.0f).Moved(0.0f, -4.0f).Center(), 16.0f, SystemColor::A(color, alpha));
        };
        for (int k = 0; k < kTiles; ++k) {
            const bool other = k == ToolHit::kDayCount, picked = k == chosen;
            const int id = other ? ToolHit::kDayLabel : ToolHit::kDayRow + k;
            const SYSTEMTIME day = other ? g_form.day : AddDays(today, k);
            const float on = kit_.Mix(id * 4 + 2, picked), solid = 1.0f - Ink::kPressed * kit_.Press(id);
            core_.FillRound(tile(k), kDayRadius, IslandUI::White(Fill::kCard + (Fill::kLit - Fill::kCard) * kit_.Hover(id) * (1.0f - on)));
            names[k] = k == 0 ? L"Today" : other && !picked ? L"Date" : FormatIslandDate(day, L"", other ? L"MMM" : L"ddd");
            name(k, SystemColor::A(SystemColor::kSecondaryLabel, solid));
            if (!other || picked) numbers[k] = std::to_wstring(day.wDay);
            if (other) otherDay_ = picked ? numbers[k] : otherDay_, numbers[k] = otherDay_;
            const D2D1_COLOR_F ink = IslandUI::White(Ink::kPrimary * solid);
            number(k, other ? SystemColor::A(ink, on) : ink);
            if (other) calendar(ink, 1.0f - on);
            if (live) core_.AddHit(HitKind::Tool, id, tile(k).Inset(-0.5f * kApart, 0.0f), 0, RenderCore::Outline{tile(k), kDayRadius});
        }
        // What is on a tile is black where the orange is over it, also while that slides.
        const float at = std::clamp(chosen_.Travel(static_cast<float>(chosen), Springs::kMark), 0.0f, static_cast<float>(ToolHit::kDayCount));
        const Box pill = tile(0).Moved(step * at, 0.0f);
        core_.FillRound(pill, kDayRadius, SystemColor::kOrange);
        core_.target_->PushAxisAlignedClip(pill, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        const float away = kit_.Mix(ToolHit::kDayLabel * 4 + 2, chosen == ToolHit::kDayCount);
        for (int k = 0; k < kTiles; ++k) {
            name(k, IslandUI::Black(Ink::kOnTint));
            number(k, IslandUI::Black(k == ToolHit::kDayCount ? Ink::kOnTint * away : Ink::kOnTint));
        }
        calendar(IslandUI::Black(Ink::kOnTint), 1.0f - away);
        core_.target_->PopAxisAlignedClip();
        for (int k = 0; k < kTiles; ++k) kit_.KeysHere(k == ToolHit::kDayCount ? ToolHit::kDayLabel : ToolHit::kDayRow + k, tile(k), kDayRadius, live);
    }

    // The month and its arrows along the top, the day at the left, its month at the right. Days gone by are dim, today
    // is orange, and the light is where the keys are.
    static constexpr Box kMonth{kMonthLeft, 48.0f, kPage.right, 164.0f};
    static constexpr float kFirstWeek = 73.0f, kLastWeek = 155.0f, kDayRound = 10.0f;   // the middles of a month's first and last row
    int WeeksOf(const SYSTEMTIME& at) const {
        return (DaysBeforeMonth(at.wYear, at.wMonth, monthFirstDay_) + GetDaysInMonth(at.wYear, at.wMonth) + 6) / 7;
    }
    void DrawDatePicker(IslandUI::Ui& ui, bool live) {
        const SYSTEMTIME& at = g_form.picking;
        kit_.BackButton(ui, FormatIslandDate(at, L"", at.wYear == Today().wYear ? L"MMMM" : L"MMMM yyyy").c_str(), live, at.wYear * 12 + at.wMonth, 80.0f);
        const D2D1_POINT_2F next{kPage.right - 13.0f, kHeader.Center().y}, back{next.x - 26.0f - kApart, next.y};
        ArrowButton(ToolHit::kMonthBack, back, true, live, !PickerAtFirstMonth());
        ArrowButton(ToolHit::kMonthNext, next, false, live, true);

        const SYSTEMTIME& day = g_form.pickingByKeys ? at : g_form.day;
        const int64_t order = UnixFromLocal({day.wYear, day.wMonth, 0, day.wDay, 12, 0, 0, 0}) / kDaySec;
        kit_.SwapLabel(ui, kSwapWeekday, Capitals(FormatIslandDate(day, L"", L"dddd")), 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{kPage.left, 60.0f, kMonth.left - 4.0f, 76.0f}, SystemColor::kOrange,
                       DWRITE_TEXT_ALIGNMENT_LEADING, order);
        kit_.SwapLabel(ui, kSwapDay, std::to_wstring(day.wDay), kFigurePx, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{kPage.left - 2.0f, 62.0f, kMonth.left - 4.0f, 134.0f}, IslandUI::White(1.0f),
                       DWRITE_TEXT_ALIGNMENT_LEADING, order);
        kit_.PillButton(ui, ToolHit::kMonthToday, kLastRow.Left(62.0f), L"Today", SystemColor::kOrange, live);

        const int first = FirstWeekday(*CurrentSettings());
        const bool starts = std::exchange(monthFirstDay_, first) != first;   // on another day of the week
        std::vector<GlidingText> weekdays;
        for (int i = 0; i < 7; ++i) {
            const int weekday = (first + i) % 7;
            weekdays.push_back(InMonth(weekday, WeekdayInitial(weekday), Cell(kMonth.Top(16.0f), 7, 1, i).Center(), kWeekdayPx,
                                       IsWeekend(weekday) ? SystemColor::kSecondaryLabel : IslandUI::White(1.0f)));
        }
        weekdays_.Step(std::move(weekdays), starts);
        weekdays_.Draw(core_.target_.Get(), [&](const GlidingText& text, D2D1_POINT_2F at, float, float alpha) { DrawInMonth(ui, text, at, alpha); });
        monthDays_.Step(DaysOf(at), starts);
        // The next month comes in from the right, the previous one from the left.
        const int month = at.wYear * 12 + at.wMonth;
        const bool here = monthSeen_.Here();
        if (month != monthShown_) {
            const ToolKit::Swap::Look was = monthSwap_.In(g_frame.now);   // it may not have quite arrived itself
            monthSwap_ = {.at = here ? g_frame.now : -10.0, .way = month > monthShown_ ? 1.0f : -1.0f, .beforeAlpha = was.alpha, .beforeDx = was.dx};
            monthPrev_ = here ? monthPicked_ : at;
            monthShown_ = month;
        }
        monthPicked_ = at;
        if (MotionSince(monthSwap_.at, g_frame.now) >= 0.6f) return DrawMonth(ui, at, live);
        KeepAnimating();
        const SYSTEMTIME before = monthPrev_;
        const ToolKit::Swap::Look out = monthSwap_.Out(g_frame.now), in = monthSwap_.In(g_frame.now);
        DrawFaded(core_, out.alpha, Shift(out.dx), [&] {
            for (const GlidingText& day : DaysOf(before)) DrawDay(ui, before, day, day.at, 1.0f, false);
        });
        DrawFaded(core_, in.alpha, Shift(in.dx), [&] { DrawMonth(ui, at, live); });
    }
    static constexpr float kColumn = kMonth.W() / 7.0f;
    // One that changes ends as the week starts on another day fades there.
    static GlidingText InMonth(int key, std::wstring text, D2D1_POINT_2F at, float px, const D2D1_COLOR_F& ink, bool ticks = false) {
        return {.key = key, .text = std::move(text), .at = at, .px = px, .ink = ink, .ticks = ticks, .longest = {3.0f * kColumn, kIslandHeight}, .aside = kColumn};
    }
    void DrawInMonth(IslandUI::Ui& ui, const GlidingText& text, D2D1_POINT_2F at, float alpha) {
		const TextCache::Row textRow(this, text.key);
        kit_.Label(ui, text.text, text.px, text.weight, Around(at, 0.5f * kColumn, kDayRound), SystemColor::A(text.ink, alpha), DWRITE_TEXT_ALIGNMENT_CENTER, text.ticks);
    }
    // The weeks take the same room, however many there are.
    Box CellOf(const SYSTEMTIME& month, int day) const {
        const int weeks = WeeksOf(month), lead = DaysBeforeMonth(month.wYear, month.wMonth, monthFirstDay_);
        const float half = 0.5f * (kLastWeek - kFirstWeek) / static_cast<float>(weeks - 1);
        return Cell(Box{kMonth.left, kFirstWeek - half, kMonth.right, kLastWeek + half}, 7, weeks, lead + day - 1);
    }
    // By their number.
    std::vector<GlidingText> DaysOf(const SYSTEMTIME& at) const {
        const SYSTEMTIME today = Today();
        const int lead = DaysBeforeMonth(at.wYear, at.wMonth, monthFirstDay_);
        const int days = GetDaysInMonth(at.wYear, at.wMonth);
        std::vector<GlidingText> out;
        for (int d = 1; d <= days; ++d) {
            const SYSTEMTIME day = DayOf(at, d);
            const D2D1_COLOR_F ink = SameDay(day, g_form.day) ? IslandUI::Black(Ink::kOnTint)
                                     : EarlierDay(day, today) ? SystemColor::kFaintLabel
                                     : SameDay(day, today)    ? SystemColor::kOrange
                                     : IsWeekend((monthFirstDay_ + lead + d - 1) % 7) ? SystemColor::kSecondaryLabel
                                                              : IslandUI::White(Ink::kPrimary);
            out.push_back(InMonth(d, std::to_wstring(d), CellOf(at, d).Center(), kMonthDayPx, ink, true));
        }
        return out;
    }
    static SYSTEMTIME DayOf(SYSTEMTIME month, int day) {
        month.wDay = static_cast<WORD>(day);
        return month;
    }
    void DrawMonth(IslandUI::Ui& ui, const SYSTEMTIME& at, bool live) {
        monthDays_.Draw(core_.target_.Get(), [&](const GlidingText& day, D2D1_POINT_2F place, float, float alpha) { DrawDay(ui, at, day, place, alpha, live); });
        if (!live) return;
        const SYSTEMTIME today = Today();
        for (int d = 1; d <= GetDaysInMonth(at.wYear, at.wMonth); ++d) {
            if (!EarlierDay(DayOf(at, d), today)) core_.AddHit(HitKind::Tool, ToolHit::kDayFirst + d, CellOf(at, d));
        }
    }
    void DrawDay(IslandUI::Ui& ui, const SYSTEMTIME& month, const GlidingText& text, D2D1_POINT_2F at, float alpha, bool live) {
        const SYSTEMTIME day = DayOf(month, text.key);
        const float over = kit_.Hover(ToolHit::kDayFirst + text.key);
        if (SameDay(day, g_form.day)) core_.FillCircle(at, kDayRound, SystemColor::A(SystemColor::kOrange, alpha));
        else if (!EarlierDay(day, Today()) && over > 0.003f) core_.FillCircle(at, kDayRound, IslandUI::White(Fill::kLit * over * alpha));
        if (text.key == month.wDay && g_form.pickingByKeys) kit_.KeysHere(ToolHit::kDayFirst, Around(at, kDayRound), kDayRound, live);
        DrawInMonth(ui, text, at, alpha);
    }

   private:
    RenderCore::LinearGradientSlot fieldFade_;
    Animated caretSeen_;
    bool fieldGlides_ = false, fieldTyping_ = false;
    std::wstring fieldText_;
    std::array<Place, 6> places_;   // of the hours, the minutes, and the seconds
    std::array<Animated, 4> focus_;   // the orange behind the one the keys go to: left, top, right, and bottom
    Animated focusOn_;
    std::wstring otherDay_;   // the day picked in the calendar; it stays while it fades
    Animated chosen_;   // where the orange behind the day is, in days from today
    SYSTEMTIME monthPrev_{}, monthPicked_{};
    int monthShown_ = 0;
    ToolKit::Swap monthSwap_;
    Presence monthSeen_;
    int monthFirstDay_ = 0;
    GlidingTexts weekdays_, monthDays_;
};

}
