// Titles that are too long, and the change from one song to the next
//
// Every place that shows the title asks here, so they scroll in step and change together.
class ScrollingText {
   public:
    explicit ScrollingText(Canvas& canvas) : canvas_(canvas) {}

    // Notes a song change (title or artist). Safe to call from every surface each frame.
    const SongSwap& UpdateSongSwap(const Media::State& media, double now) {
        SongSwap& sw = songSwap_;
        const std::wstring key = media.title + L"\x1f" + media.artist + L"\x1f" + media.sourceAppUserModelId;
        if (key == sw.key) return sw;
        // A blank title is usually a player between songs, so it waits; but switching to
        // another app that has nothing playing still animates.
        if (!sw.key.empty() && (!media.title.empty() || media.sourceAppUserModelId != sw.source)) {
            sw.prevTitle = sw.title;
            sw.prevArtist = sw.artist;
            sw.at = now;
            sw.dir = (now - media.skips.at < 4.0 && media.skips.direction < 0) ? -1 : 1;
            // The expanded player's marquees still hold the old song; keep them for the fade-out.
            marqueeTitleOld_ = marqueeTitleCache_;
            marqueeArtistOld_ = sw.prevArtist.empty() ? MarqueeLayoutCache{} : marqueeArtistCache_;   // with no artist it still has an older one
        }
        sw.key = key;
        sw.title = media.title;
        sw.artist = media.artist;
        sw.source = media.sourceAppUserModelId;
        return sw;
    }

    // Song-change text motion: the old text slides out (toward -dir) and fades, the new
    // one slides in from +dir and fades up. Returns false once the change has settled.
    struct SongTextMotion { float outA = 0.0f, outDx = 0.0f, inA = 1.0f, inDx = 0.0f; };
    bool SongTextMotionAt(double now, SongTextMotion& m, float distance = 10.0f) {
        const SongSwap& sw = songSwap_;
        const float el = MotionSince(sw.at, now);
        if (el < 0.0f || el >= 0.9f) { m = SongTextMotion{}; return false; }
        const float slide = SpringCurve(el, Springs::kLyrics);
        const float d = Shift(distance) * static_cast<float>(sw.dir);
        m.outA = FadeOut(el, Fades::kSlowOut);
        m.outDx = -d * slide;
        m.inA = FadeIn(el, Fades::kSlowIn);
        m.inDx = d * (1.0f - slide);
        KeepAnimating();
        return true;
    }

    // Marquee motion: rest 3 s at the start, ease into the glide, then keep scrolling at
    // a steady pace for good (the text repeats seamlessly). Returns the distance
    // traveled; the draw offset is that modulo the repeat cycle. With animations off, it stays, and fades out at the end.
    static float MarqueeTravel(double sinceStart, float speed) {
        if (ReduceMotion()) return 0.0f;
        constexpr double kAccel = 0.45;
        const double v = std::max(1.0f, speed);
        const double t = sinceStart - kMarqueeHold;
        if (t <= 0.0) return 0.0f;
        return static_cast<float>(t < kAccel ? v * t * t / (2.0 * kAccel) : v * kAccel * 0.5 + v * (t - kAccel));
    }

    // The playing title scrolls in step everywhere it shows: the pill, the player and the lyrics pane. This is how far
    // it has gone, in whole trips, so each place multiplies by its own length and opening the island doesn't start
    // it over. A title that hasn't been on screen for a moment starts from its beginning again.
    float TitleTrips(const std::wstring& text, double now) {
        IDWriteTextFormat* format = canvas_.mediaTitleFormat_.Get();
        const bool here = titleScroll_.seen.Here(0.5);   // while it rests no frames are drawn
        if (text != titleScroll_.text || format != titleScroll_.format || !here) {
            titleScroll_ = {.text = text, .format = format, .startedAt = now, .seen = titleScroll_.seen};
            ComPtr<IDWriteTextLayout> layout;
            DWRITE_TEXT_METRICS m{};
            if (format && SUCCEEDED(canvas_.dwriteFactory_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), format,
                                                                     TextCache::kNoEnd, 40.0f, &layout)) && layout) {
                layout->GetMetrics(&m);
            }
            titleScroll_.trip = m.widthIncludingTrailingWhitespace + kMarqueeGap;
        }
        return MarqueeTravel(now - titleScroll_.startedAt, kTitleSpeed) / titleScroll_.trip;
    }
    // Asks for the next picture of a text that goes round: none while it rests at its start, and few, as it is slow.
    static void KeepScrolling(double startedAt, double now) {
        if (ReduceMotion()) return;
        if (now - startedAt < kMarqueeHold) DrawAgainAt(startedAt + kMarqueeHold);
        else KeepAnimatingGently();
    }
    static constexpr float kMarqueeGap = 40.0f;   // between the end of a scrolling text and its start coming round
    struct TitleScroll {
        std::wstring text;
        IDWriteTextFormat* format = nullptr;
        double startedAt = 0.0;
        float trip = kMarqueeGap;   // px from one start to the next, at the player's size
        Presence seen;
    } titleScroll_;

    // Soft black edges for scrolling text on the island (0..1 strength each side).
    static constexpr float kMarqueeEdge = 14.0f;
    void DrawMarqueeEdges(D2D1_RECT_F rect, float top, float bottom, float left, float right, float fw = kMarqueeEdge) {
        const D2D1_GRADIENT_STOP stops[2] = {{0.0f, IslandUI::Black(1.0f)},
                                             {1.0f, IslandUI::Black(0.0f)}};
        if (right > 0.01f) {
            if (ID2D1LinearGradientBrush* g = canvas_.UseLinearGradient(marqueeEdgeGrad_, stops, 2,
                    D2D1::Point2F(rect.right, rect.top), D2D1::Point2F(rect.right - fw, rect.top))) {
                g->SetOpacity(right);
                canvas_.target_->FillRectangle(D2D1::RectF(rect.right - fw, top, rect.right, bottom), g);
                g->SetOpacity(1.0f);
            }
        }
        if (left > 0.01f) {
            if (ID2D1LinearGradientBrush* g = canvas_.UseLinearGradient(marqueeEdgeGrad_, stops, 2,
                    D2D1::Point2F(rect.left, rect.top), D2D1::Point2F(rect.left + fw, rect.top))) {
                g->SetOpacity(left);
                canvas_.target_->FillRectangle(D2D1::RectF(rect.left, top, rect.left + fw, bottom), g);
                g->SetOpacity(1.0f);
            }
        }
    }

    // Its own: scrolls at `speed`. Title: in step with the other places that show the title (TitleTrips).
    // Frozen: stays where it was last drawn, for a title that is leaving.
    enum class Marquee { Own, Title, Frozen };
    struct MarqueeLook {
        float scrolls = 0.0f;   // 1: too long for its room, 0: all of it shows. Between the two on the way from one to the other
        float px = 1.0f;        // the gap and the soft edges are this much larger
        Marquee mode = Marquee::Own;
    };
    // How wide it is, on one line. The layout is made anew only when the text, the format or the height changed: scrolling
    // moves the place it is drawn at instead.
    float MeasureMarquee(const std::wstring& text, IDWriteTextFormat* format, float height, MarqueeLayoutCache& cache) {
        if (!format || text.empty()) return 0.0f;
        if (cache.text != text || cache.format != format || cache.fontsMade != canvas_.fontsMade_ ||
            std::fabs(cache.wrapWidth - height) > 0.01f || !cache.layout) {
            cache.layout.Reset();
            canvas_.dwriteFactory_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), format, 2000.0f, height, &cache.layout);
            cache.text = text;
            cache.startedAt = -1.0;   // a new title rests at the start first
            cache.format = format;
            cache.fontsMade = canvas_.fontsMade_;
            cache.wrapWidth = height;
            cache.metrics = {};
            if (cache.layout) cache.layout->GetMetrics(&cache.metrics);
        }
        return cache.metrics.widthIncludingTrailingWhitespace;
    }
    // Draws what MeasureMarquee has laid out.
    void DrawMarqueeText(D2D1_RECT_F rect, ID2D1Brush* brush, double now, float speed, MarqueeLayoutCache& cache, const MarqueeLook& look) {
        if (!brush || !cache.layout) return;
        const float width = cache.metrics.widthIncludingTrailingWhitespace;
        const auto draw = [&](float x) {
            TextCache::DrawLayout(canvas_.target_.Get(), D2D1::Point2F(rect.left + x, rect.top), cache.layout.Get(), brush, D2D1_DRAW_TEXT_OPTIONS_NONE);
        };
        canvas_.target_->PushAxisAlignedClip(D2D1::RectF(rect.left, rect.top - 10.0f, rect.right, rect.bottom + 10.0f), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        cache.scrolls = look.scrolls;
        if (look.scrolls <= 0.0f) {
            draw(0.0f);
            cache.startedAt = -1.0;
            cache.offset = 0.0f;
            cache.forward = false;
        } else {
            const float cycle = width + kMarqueeGap * look.px;
            if (cache.startedAt < 0.0) cache.startedAt = now;
            if (look.mode != Marquee::Frozen) {
                const float trips = look.mode == Marquee::Title ? TitleTrips(cache.text, now) : MarqueeTravel(now - cache.startedAt, speed) / cycle;
                cache.moved = std::clamp(trips * cycle / (10.0f * look.px), 0.0f, 1.0f);
                const float at = (trips - std::floor(trips)) * cycle;
                // Where all of it shows, it stands at its start: the nearer one, its own or the one that comes round.
                if (look.scrolls >= 1.0f) cache.forward = at > cycle * 0.5f;
                else if (at < cycle * 0.5f) cache.forward = false;
                cache.offset = cache.forward ? cycle - (cycle - at) * look.scrolls : at * look.scrolls;
            }
            const float x = -cache.offset;
            draw(x);
            const float second = cache.forward ? 1.0f : look.scrolls;
            brush->SetOpacity(second);
            draw(x + cycle);
            brush->SetOpacity(1.0f);
            // The right edge fades, and the left one once the text is moving. Only on this line: another one is close by.
            const float edge = kMarqueeEdge * look.px, end = x + width + (cache.forward ? cycle : 0.0f);
            const float cutLeft = std::clamp(std::min(cache.offset, width - cache.offset) / (10.0f * look.px), 0.0f, 1.0f);
            const float cutRight = std::clamp((end - (rect.right - rect.left)) / edge, 0.0f, 1.0f);
            DrawMarqueeEdges(rect, rect.top, rect.bottom, std::max(cache.moved * look.scrolls, cutLeft), std::max(look.scrolls, cutRight), edge);
            if (look.mode != Marquee::Frozen) KeepScrolling(look.mode == Marquee::Title ? titleScroll_.startedAt : cache.startedAt, now);
        }
        canvas_.target_->PopAxisAlignedClip();
    }

    SongSwap songSwap_;
    MarqueeLayoutCache marqueeTitleOld_, marqueeArtistOld_;
    MarqueeLayoutCache marqueeTitleCache_;
    MarqueeLayoutCache marqueeArtistCache_;
    Canvas::LinearGradientSlot marqueeEdgeGrad_;                   // soft ends on scrolling titles
    Canvas& canvas_;
};
