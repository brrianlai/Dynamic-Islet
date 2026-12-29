// What the pages of the control center share: labels, times, buttons, rings, and words that change.
namespace Tools {

constexpr float kRight = kIslandWidth - IslandSpacing::kEdge;
// A page: its name and the chips beside it along the top, the rest underneath.
constexpr Box kPage{IslandSpacing::kEdge, 23.0f, kRight, 162.0f};
constexpr float kRound = 22.0f;
constexpr Box kHeader = kPage.Top(26.0f);
// Something that fades between two looks, by key: a control's id * 4 + 1..3, or one of the pages' own below, all of them less than 0.
enum : int { kMixTimer = -20, kMixTimerRuns, kMixPaused, kMixStopwatch, kMixStopwatchRuns, kMixNoReminders, kMixLate, kMixTimerBadge, kMixStopwatchBadge, kMixNextUp, kMixReady, kMixHalf, kMixLaps, kMixRoom };
// Places for text that changes; buttons use their own id.
enum : int { kSwapNote = -2, kSwapTitle = -10, kSwapCardName = -20, kSwapCardValue = -21, kSwapWeekday = -30, kSwapDay = -31 };
// The same on the timer and the stopwatch.
constexpr float kTimeY = 78.0f, kLapsLeft = 212.0f;
constexpr D2D1_POINT_2F kMain{kRight - kRound, kTimeY}, kOther{kRight - 3.0f * kRound - 8.0f, kTimeY};

// kPageTop: below the title. kApart: between things on a page. kRowH: a row of buttons at its end.
constexpr float kPageTop = 58.0f, kApart = 8.0f, kRowH = 26.0f;
constexpr Box kLastRow = kPage.Bottom(kRowH);

// How far down a line has to move for its capitals to be centered, and how tall they are.
struct Caps { float shift = 0.0f, height = 0.0f; };
// For what is on a round button.
struct Pushed { float size, alpha; };
// One of the three cards at the top.
struct CardText { const wchar_t* name; std::wstring value, note; float size = 22.0f; };

class ToolKit {
   public:
    explicit ToolKit(RenderCore& core) : core_(core) {}
    RenderCore& core_;

    static constexpr float kRaisedSize = 0.54f, kRaisedGap = 0.05f;
    // Changing text
    //
    // A word that turns into another cross-fades. `key` says which place on the page it is. Words with an `order`, like
    // days, also slide: the later one comes in from the right, the earlier one from the left.
    struct Swap {
        std::wstring text, before;
        double at = -10.0;
        Presence seen;
        int64_t order = 0;
        float way = 0.0f;                             // 1 going forward, -1 going back, 0 in place
        float beforeAlpha = 1.0f, beforeDx = 0.0f;    // where the old word was, if it had not quite arrived itself
        static constexpr float kSlide = 14.0f;        // short enough to be gone before it reaches what is beside it
        struct Look { float alpha, dx; };
        Look In(double now) const {
            const float el = MotionSince(at, now);
            if (way == 0.0f) return {FadeIn(el, Fades::kIn), 0.0f};
            return {FadeIn(el, Fades::kFollow), kSlide * way * (1.0f - SpringCurve(el, Springs::kSlide))};
        }
        Look Out(double now) const {
            const float el = MotionSince(at, now);
            if (way == 0.0f) return {beforeAlpha * FadeOut(el, Fades::kIn), beforeDx};
            return {beforeAlpha * FadeOut(el, Fades::kOut), beforeDx - kSlide * way * SpringCurve(el, Springs::kSlide)};
        }
    };

    Caps CapsOf(IslandUI::Ui& ui, float px, DWRITE_FONT_WEIGHT weight) {
        if (capFamily_ != ui.family || capSize_ != ui.size) {
            capFamily_ = ui.family;
            capSize_ = ui.size;
            caps_.clear();
        }
        const auto [it, added] = caps_.try_emplace(static_cast<int>(px * 10.0f) * 1000 + static_cast<int>(weight), Caps{0.0f, 0.7f * px});
        IDWriteTextFormat* font = added ? ui.Font(px, weight) : nullptr;
        ComPtr<IDWriteTextLayout> layout;
        if (font && SUCCEEDED(core_.dwriteFactory_->CreateTextLayout(L"H", 1, font, 100.0f, 100.0f, &layout))) {
            layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            DWRITE_OVERHANG_METRICS ink{};
            if (SUCCEEDED(layout->GetOverhangMetrics(&ink))) it->second = {(ink.top - ink.bottom) * 0.5f, 100.0f + ink.top + ink.bottom};   // both are negative insets
        }
        return it->second;
    }

    // The hundredths of a second: small, their top level with the time's. `middle` is the middle of the time's digits.
    void Raised(IslandUI::Ui& ui, const std::wstring& text, float px, float left, float middle, D2D1_COLOR_F color) {
        if (text.empty()) return;
        const float size = kRaisedSize * px;
        const float y = middle - 0.5f * (CapsOf(ui, px, DWRITE_FONT_WEIGHT_SEMI_BOLD).height - CapsOf(ui, size, DWRITE_FONT_WEIGHT_SEMI_BOLD).height);
        left += kRaisedGap * px;
        Label(ui, text, size, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(left, y - 40.0f, left + 100.0f, y + 40.0f), color, DWRITE_TEXT_ALIGNMENT_LEADING, true);
    }
    float RaisedWidth(IslandUI::Ui& ui, const std::wstring& text, float px) {
        return text.empty() ? 0.0f : kRaisedGap * px + WidthOfTime(ui, text, kRaisedSize * px, true);
    }
    float WidthOfTime(IslandUI::Ui& ui, const std::wstring& text, float px, bool tabular) {
        IDWriteTextLayout* layout = TextCache::Get(core_.dwriteFactory_.Get(), text, ui.Font(px, DWRITE_FONT_WEIGHT_SEMI_BOLD), 1000.0f, 80.0f, tabular);
        DWRITE_TEXT_METRICS m{};
        if (layout) layout->GetMetrics(&m);
        return std::max(m.width, 1.0f);
    }

    // Started and not reset, going or paused.
    static bool LiveTimer(const State& tools) { return tools.timer.phase != TimerState::Phase::Idle; }
    float Mix(int key, bool on) { return std::clamp(mix_[key].To(on ? 1.0f : 0.0f, Springs::kChange), 0.0f, 1.0f); }

    // `button`: one that lies on it. With the pointer there, it is still on this.
    float Hover(int id, int button = -1) {
        const int on = g_store.pointer.Hovered(HitKind::Tool);
        return std::clamp(PointerMotion::Hover(hover_[id], on >= 0 && (on == id || on == button)), 0.0f, 1.0f);
    }
    float Press(int id) {
        return 2.0f * std::clamp(PointerMotion::Press(press_[id], id == g_store.pointer.Pressed(HitKind::Tool)), 0.0f, 1.0f);
    }

    // One line of text whose capitals and digits sit in the middle of `r`. DirectWrite centers the line with room for
    // the tail of a g, so the words end up a little off.
    void Label(IslandUI::Ui& ui, const std::wstring& text, float px, DWRITE_FONT_WEIGHT weight, D2D1_RECT_F r, D2D1_COLOR_F color,
               DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING, bool tabular = false, TextCache::LineId line = std::source_location::current()) {
        const float shift = CapsOf(ui, px, weight).shift;
        r.top += shift;
        r.bottom += shift;
        IslandUI::Text(ui, text, px, weight, r, color, align, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, tabular, line);
    }
    // Once the settings write its time in another way, only that rolls, and the words before it stay.
    void RollLabel(IslandUI::Ui& ui, const RollingText& rolling, const std::wstring& text, float px, DWRITE_FONT_WEIGHT weight, const Box& r, const D2D1_COLOR_F& color,
                   DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING, bool tabular = false) {
        if (!rolling.Rolls()) return Label(ui, text, px, weight, r, color, align, tabular);
        const auto width = [&](const std::wstring& words) { return IslandUI::WidthOf(ui, words, px, weight, tabular); };
        const std::wstring kept = rolling.Kept();
        const float wide = width(kept);
        const auto start = [&](const std::wstring& whole) { return align == DWRITE_TEXT_ALIGNMENT_TRAILING ? std::max(r.left, r.right - width(whole)) : r.left; };
        const float from = std::lerp(start(rolling.Before()), start(text), rolling.Slid());
        if (!kept.empty()) Label(ui, kept, px, weight, Box{from, r.top, r.right, r.bottom}, color, DWRITE_TEXT_ALIGNMENT_LEADING, tabular);
        rolling.Draw(px, [&](const std::wstring& whole, float alpha, float dy) {
            Label(ui, whole.substr(kept.size()), px, weight, Box{start(whole) + wide, r.top + dy, r.right, r.bottom + dy}, SystemColor::A(color, alpha),
                  DWRITE_TEXT_ALIGNMENT_LEADING, tabular);
        });
    }
    // The same for a text that fades when it changes in any other way.
    void RollOrSwapLabel(IslandUI::Ui& ui, int key, const RollingText& rolling, const std::wstring& text, float px, DWRITE_FONT_WEIGHT weight, const Box& r,
                         const D2D1_COLOR_F& color, DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING) {
        if (!rolling.Rolls()) return SwapLabel(ui, key, text, px, weight, r, color, align);
        swaps_[key].text = text;
        RollLabel(ui, rolling, text, px, weight, r, color, align);
    }
    // The middle of a smaller line on the same baseline as a larger one around `y`.
    float OnLine(IslandUI::Ui& ui, float y, float px, float smaller) {
        return y + 0.5f * (CapsOf(ui, px, DWRITE_FONT_WEIGHT_SEMI_BOLD).height - CapsOf(ui, smaller, DWRITE_FONT_WEIGHT_SEMI_BOLD).height);
    }
    // At the right of a page's title, on the same line.
    void HeaderNote(IslandUI::Ui& ui, const std::wstring& text, DWRITE_FONT_WEIGHT weight, float room, const D2D1_COLOR_F& ink, const RollingText& rolling = {}) {
        const float y = OnLine(ui, kHeader.Center().y, 15.0f, 12.0f);
        RollOrSwapLabel(ui, kSwapNote, rolling, text, 12.0f, weight, Box{kHeader.right - room, y - 10.0f, kHeader.right, y + 10.0f}, ink, DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
    void FillPill(D2D1_RECT_F box, D2D1_COLOR_F color) {
        core_.FillRound(box, std::min(box.right - box.left, box.bottom - box.top) * 0.5f, color);
    }
    void Icon(const char* glyph, D2D1_POINT_2F c, float size, D2D1_COLOR_F color) {
        core_.glyphs_.DrawIcon(glyph, c, size, color);
    }
    void DrawRing(D2D1_POINT_2F c, float r, float stroke, float t, D2D1_COLOR_F color) {
        core_.DrawArc(c, r, stroke, 0.0f, t, color);
    }
    // `turn`: 0..1 round from the top. `from` and `to` are counted from the axis.
    void DrawHand(D2D1_POINT_2F axis, float turn, float from, float to, float width, D2D1_COLOR_F color) {
        ID2D1SolidColorBrush* brush = core_.AcquireBrush(color);
        if (!brush || color.a < 0.01f) return;
        const float x = std::sin(turn * kTau), y = -std::cos(turn * kTau);
        core_.target_->DrawLine(D2D1::Point2F(axis.x + x * from, axis.y + y * from), D2D1::Point2F(axis.x + x * to, axis.y + y * to), brush, width, core_.RoundEnds());
    }
    static Swap& Changed(Swap& s, const std::wstring& text, double now) {
        const bool here = s.seen.Here(1.5);
        if (s.text != text) {
            s.at = here ? now : -10.0;   // it wasn't on screen: nothing to change from
            s.before = std::exchange(s.text, text);
        }
        return s;
    }
    void SwapLabel(IslandUI::Ui& ui, int key, const std::wstring& text, float px, DWRITE_FONT_WEIGHT weight, D2D1_RECT_F r,
                   D2D1_COLOR_F color, DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING, int64_t order = 0) {
        const double now = g_frame.now;
        Swap& s = swaps_[key];
        if (s.text != text) {
            const Swap::Look was = s.In(now);
            s.beforeAlpha = was.alpha;
            s.beforeDx = was.dx;
            s.way = ReduceMotion() ? 0.0f : order > s.order ? 1.0f : order < s.order ? -1.0f : 0.0f;
        }
        s.order = order;
        Changed(s, text, now);
        if (MotionSince(s.at, now) >= (s.way == 0.0f ? 0.22f : 0.6f)) return Label(ui, text, px, weight, r, color, align);
        KeepAnimating();
        const auto put = [&](const std::wstring& word, Swap::Look look) {
            Label(ui, word, px, weight, Box(r).Moved(look.dx, 0.0f), SystemColor::A(color, look.alpha), align);
        };
        put(s.before, s.Out(now));
        put(text, s.In(now));
    }

    // The pointer brightens it; pressing makes it sink and dim. `fill` is its color at rest.
    Pushed RoundButton(int id, D2D1_POINT_2F c, float r, D2D1_COLOR_F fill, bool live, float enabled = 1.0f) {
        const Pushed p{1.0f - 0.5f * PointerMotion::kSink * Press(id), (0.4f + 0.6f * enabled) * (1.0f - Ink::kPressed * Press(id))};
        fill.a = std::min(1.0f, fill.a * (1.0f + 0.35f * Hover(id) * enabled)) * p.alpha;
        core_.FillCircle(c, r * p.size, fill);
        if (live && enabled > 0.5f) core_.AddHit(HitKind::Tool, id, Around(c, r + 4.0f), 0, RenderCore::Round(c, r));
        return p;
    }

    // `pause`: 0 play .. 1 pause.
    void PlayPause(D2D1_POINT_2F c, float size, float pause, D2D1_COLOR_F ink) {
        if (!play_) play_ = core_.glyphs_.BuildSvgGlyph(SharedGlyphs::kPlay, SharedGlyphs::kPlayPauseScale, 1.3f);
        if (!pause_) pause_ = core_.glyphs_.BuildSvgGlyph(SharedGlyphs::kPause, SharedGlyphs::kPlayPauseScale, 0.0f);
        auto draw = [&](ID2D1Geometry* shape, float on) {
            ID2D1SolidColorBrush* b = on > 0.01f && shape ? core_.AcquireBrush(SystemColor::A(ink, on)) : nullptr;
            if (!b) return;
            const float scale = size * (0.6f + 0.4f * on);
            const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(scale, scale) * D2D1::Matrix3x2F::Translation(c.x, c.y));
            core_.target_->FillGeometry(shape, b);
        };
        draw(play_.Get(), 1.0f - pause);
        draw(pause_.Get(), pause);
    }

    // The arrow's own edge is in line with what is below it.
    void BackButton(IslandUI::Ui& ui, const wchar_t* title, bool live, int64_t order = 0, float beside = 160.0f) {   // `beside`: the room taken at the right
        const D2D1_POINT_2F c = D2D1::Point2F(kHeader.left + 4.5f, kHeader.Center().y);
        DrawBackArrow(core_, c, Hover(ToolHit::kBack), Press(ToolHit::kBack));
        SwapLabel(ui, kSwapTitle - drawing_, title, 15, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(kHeader.left + kBackIndent, c.y - 12.0f, kHeader.right - beside, c.y + 12.0f), IslandUI::White(1.0f),
                  DWRITE_TEXT_ALIGNMENT_LEADING, order);
        KeysHere(ToolHit::kBack, Around(c, 13.0f), 13.0f, live);
        if (live) core_.AddHit(HitKind::Tool, ToolHit::kBack, D2D1::RectF(c.x - 16.0f, c.y - 16.0f, c.x + 106.0f, c.y + 16.0f), 0, RenderCore::Round(c, 13.0f));
    }

    // Returns how solid to draw what is on it: a little less while it is pressed.
    float FillCard(int id, const Box& card, bool live) {
        const float press = Press(id);
        core_.FillRound(card.Inset(1.2f * press, 0.8f * press), kCardRound, IslandUI::White(Fill::kCard + Fill::kHover * Hover(id)));
        if (live) core_.AddHit(HitKind::Tool, id, card, 0, RenderCore::Outline(RenderCore::Whole(card, kCardRound)));
        return 1.0f - Ink::kPressed * press;
    }

    // One of the three at the top. `lit`: how far it has the color of something that is going.
    void DrawCard(IslandUI::Ui& ui, int id, const char* icon, const Box& card, const CardText& text, float lit, const D2D1_COLOR_F& ink, bool live, const RollingText& note = {}) {
        const float solid = FillCard(id, card, live);
        const float left = card.left + 12.0f, right = card.right - 10.0f;
        const D2D1_COLOR_F head = SystemColor::A(IslandUI::Mix(SystemColor::kSecondaryLabel, SystemColor::kOrange, lit), solid);
        Icon(icon, {left + 8.0f, card.top + 19.0f}, 16.0f, head);
        const Box name{left + 22.0f, card.top + 11.0f, right, card.top + 27.0f};
        const bool time = text.size > 16.0f;   // the others hold words, which fade into each other
        if (time) Label(ui, text.name, 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, name, head);
        else SwapLabel(ui, kSwapCardName, text.name, 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, name, head);
        if (!time) SwapLabel(ui, kSwapCardValue, text.value, text.size, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{left, card.top + 33.0f, right, card.top + 61.0f}, SystemColor::A(ink, solid));
        else Label(ui, text.value, text.size, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{left - 1.0f, card.top + 33.0f, right, card.top + 61.0f}, SystemColor::A(ink, solid),
              DWRITE_TEXT_ALIGNMENT_LEADING, true);
        RollOrSwapLabel(ui, kSwapNote - 1 - id, note, text.note, 11, DWRITE_FONT_WEIGHT_NORMAL, Box{left, card.top + 60.0f, right, card.top + 76.0f}, SystemColor::A(SystemColor::kSecondaryLabel, solid));
    }

    void CardButton(int id, const Box& card, float lit, float runs, bool live) {
        const D2D1_POINT_2F c{card.left + 88.0f, card.top + 52.0f};
        const Pushed p = RoundButton(id, c, 11.0f, SystemColor::A(SystemColor::kOrange, 1.0f - 0.72f * lit), live);
        PlayPause(c, 0.42f * p.size, runs, SystemColor::A(IslandUI::Mix(IslandUI::Black(Ink::kOnTint), SystemColor::kOrange, lit), p.alpha));
    }

    // Smaller from an hour on, so that it stays clear of the button.
    static float CardTimeSize(const std::wstring& time) { return time.size() > 6 ? 16.5f : time.size() > 5 ? 19.0f : 22.0f; }
    // As large as its room allows.
    float BigSize(IslandUI::Ui& ui, const std::wstring& text, const std::wstring& hundredths) {
        const float room = (hundredths.empty() ? kOther.x - kRound : kLapsLeft) - 12.0f - kPage.left;
        return std::min(kFigurePx, std::floor(kFigurePx * room / (WidthOfTime(ui, text, kFigurePx, true) + RaisedWidth(ui, hundredths, kFigurePx))));
    }
    void BigTime(IslandUI::Ui& ui, const std::wstring& text, D2D1_COLOR_F color, const std::wstring& hundredths = {}) {
        if (timeTravels_) return;
        // Moved by the blank edge a large digit has, so it lines up with what is above and below.
        const float px = BigSize(ui, text, hundredths);
        Label(ui, text, px, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{kPage.left - 2.0f, kTimeY - 36.0f, kPage.right, kTimeY + 36.0f}, color,
              DWRITE_TEXT_ALIGNMENT_LEADING, true);
        Raised(ui, hundredths, px, kPage.left - 2.0f + WidthOfTime(ui, text, px, true), kTimeY, color);
    }

    void PillButton(IslandUI::Ui& ui, int id, const Box& box, const std::wstring& text, const D2D1_COLOR_F& ink, bool live, float alpha = 1.0f) {
        const float press = Press(id);
        FillPill(box.Inset(1.2f * press, 0.8f * press), IslandUI::White(Fill::kButton * (1.0f + 0.35f * Hover(id)) * alpha));
        KeysHere(id, box, box.H() * 0.5f, live);
        Label(ui, text, 12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, box, SystemColor::A(ink, alpha * (1.0f - Ink::kPressed * press)), DWRITE_TEXT_ALIGNMENT_CENTER);
        if (live) core_.AddHit(HitKind::Tool, id, box, 0, RenderCore::Pill(box));
    }

    // How much of the look a field has while the keys go to it, 0..1.
    float Focused(int id, bool live) { return Mix(id * 4 + 3, live && IslandKeys::active && g_form.focus == id); }

    // Where a form's button is, for the light on the one that the keys have reached.
    void KeysHere(int id, const Box& box, float radius, bool live) {
        if (live && IslandKeys::active && g_form.KeysOn() == id) core_.KeysAreOn({box, radius});
    }

    // The running time is on its way between the small pill and its page (LiveView), so neither of the two draws it. The
    // renderer sets both; the way is as in Journey.
    bool timeTravels_ = false;
    float timeWay_ = 0.0f;
    std::unordered_map<int, Animated> mix_;
    std::unordered_map<int, Animated> hover_, press_;
    std::wstring capFamily_;
    float capSize_ = 0.0f;
    std::unordered_map<int, Caps> caps_;
    int drawing_ = 0;   // two are while they change over
    std::unordered_map<int, Swap> swaps_;
    ComPtr<ID2D1PathGeometry> play_, pause_;
};

// A page, or something else that is drawn with it.
struct ToolPart {
    explicit ToolPart(ToolKit& kit) : kit_(kit), core_(kit.core_) {}
    ToolKit& kit_;
    RenderCore& core_;
};

}
