// What a tab with pages of its own needs: pages that turn into each other, and lists that scroll on them.

// Draws something fainter, and moved a little.
template <typename Draw>
void DrawFaded(RenderCore& core, float alpha, float dx, Draw&& draw, float dy = 0.0f) {
    if (alpha <= 0.01f) return;
    D2D1_MATRIX_3X2_F to;
    core.target_->GetTransform(&to);
    const TextCache::Ahead rest({-dy * to._22}, true);
    const Transformed placed(core.target_.Get(), D2D1::Matrix3x2F::Translation(dx, dy));
    const RenderCore::Fade fade(core, alpha);
    draw();
}

// Turns a tab's pages. A sheet comes up from below and goes back down; the other pages slide across.
struct PageTurn {
    struct Place { int depth = 0; bool sheet = false; };   // how many steps in from the first page
    int shown = 0, before = 0;
    double at = -10.0;
    Presence seen;

    // Draws both pages while one turns into the other. False when `page` has settled, which is left to the caller.
    template <typename Where, typename Draw>
    bool Turning(RenderCore& core, int page, const Where& where, const Draw& draw) {
        const bool here = seen.Here(0.0);
        if (page != shown) {
            before = std::exchange(shown, page);
            at = here ? g_frame.now : -10.0;   // it opens on this page, with nothing to come from
        }
        const float el = MotionSince(at, g_frame.now);
        if (el >= 0.55f) return false;
        KeepAnimating();
        const float way = where(shown).depth >= where(before).depth ? 1.0f : -1.0f;
        const float slide = SpringCurve(el, Springs::kSlide);
        const bool sheet = where(way > 0.0f ? shown : before).sheet;
        const float gone = Shift(sheet && way > 0.0f ? 0.0f : sheet ? 34.0f : -18.0f * way) * slide;
        const float yet = (sheet && way < 0.0f ? 0.0f : sheet ? 34.0f : 26.0f * way) * (1.0f - slide);
        const auto drawPage = [&](int number, float alpha, float away, bool live) {
            DrawFaded(core, alpha, sheet ? 0.0f : away, [&] {
                const RenderCore::OnPage on(core, number, alpha);
                draw(number, live);
            }, sheet ? away : 0.0f);
        };
        drawPage(before, FadeOut(el, Fades::kOut), gone, false);
        drawPage(shown, FadeIn(el, Fades::kFollow), yet, true);
        return true;
    }
};

// Clips to `view` and moves the list along; rows are then drawn at their place minus scroll.at.
void BeginList(RenderCore& core, ScrollList& scroll, const D2D1_RECT_F& view, float contentHeight) {
    scroll.Lay(contentHeight, view.bottom - view.top);
    if (scroll.Step(g_frame.dt)) KeepAnimating();
    core.target_->PushAxisAlignedClip(view, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
}
// Fades the ends that have more behind them into what the list lies on.
void EndList(RenderCore& core, const ScrollList& scroll, const D2D1_RECT_F& view, const D2D1_COLOR_F& ground = IslandUI::Black(1.0f), float length = 30.0f) {
    const D2D1_GRADIENT_STOP stops[2] = {{0.0f, ground}, {1.0f, SystemColor::A(ground, 0.0f)}};
    auto fade = [&](RenderCore::LinearGradientSlot& slot, float from, float to, float strength) {
        if (strength < 0.01f) return;
        if (ID2D1LinearGradientBrush* g = core.UseLinearGradient(slot, stops, 2, D2D1::Point2F(view.left, from), D2D1::Point2F(view.left, to))) {
            g->SetOpacity(strength);
            core.target_->FillRectangle(D2D1::RectF(view.left, std::min(from, to), view.right, std::max(from, to)), g);
            g->SetOpacity(1.0f);
        }
    };
    fade(core.listFadeTop_, view.top, view.top + length, scroll.FadeAbove());
    fade(core.listFadeBottom_, view.bottom, view.bottom - length, scroll.FadeBelow());
    core.target_->PopAxisAlignedClip();
}

// The arrow that leads back to a tab's first page. Its name goes beside it, at kBackIndent from the arrow's edge.
constexpr float kBackIndent = 28.0f;
void DrawBackArrow(RenderCore& core, D2D1_POINT_2F c, float hover, float press) {
    const float size = 1.0f - 0.5f * PointerMotion::kSink * press;
    if (hover > 0.003f) core.FillCircle(c, 14.0f * size, IslandUI::White(Fill::kButton * hover));
    core.glyphs_.DrawIcon(FluentGlyphs::kChevronLeft, c, 20.0f * size, IslandUI::White(0.9f + 0.1f * hover));
}

// Something is on its way. Fluent's progress ring: an arc that grows to half the circle and shrinks again while it goes round. It
// goes by the clock alone, so it turns on evenly while it comes and goes. `much`: how much of it there is, 0..1.
void DrawSpinner(RenderCore& core, D2D1_RECT_F rect, float alpha, float much, double now, float scale = 1.0f) {
    constexpr double kRound = 2.0;
    constexpr float kRadius = 11.0f, kStroke = 3.0f, kTurns = 2.5f, kLongest = 0.5f, kShortest = 0.04f;
    const float t = static_cast<float>(std::fmod(now, kRound) / kRound);
    const float head = kLongest * SmoothStep01(t * 2.0f), tail = kLongest * SmoothStep01(t * 2.0f - 1.0f);
    const float size = (0.7f + 0.3f * much) * scale;
    core.DrawArc(D2D1::Point2F((rect.left + rect.right) * 0.5f, (rect.top + rect.bottom) * 0.5f), kRadius * size, kStroke * size,
                 kTurns * t + tail, head - tail + kShortest, IslandUI::White(Ink::kPrimary * alpha));
    KeepAnimating();
}
