// One pre-built lyric line. Built once when the line changes, then reused every
// frame, so animating it costs a DrawTextLayout and nothing else.
namespace Lyrics {

struct CollapsedLyricLine {
    std::wstring text;
    ComPtr<IDWriteTextLayout> layout;
    float width = 0.0f;
    float height = 0.0f;
    bool isNote = false;   // nobody sings here: the music note is drawn instead of the text
    bool isTitle = false;  // true when this is the media-title fallback, not a lyric line
    float x = 0.0f;        // where it was last drawn, so the outgoing line leaves from there
    float seen = 0.0f, cutLeft = 0.0f, cutRight = 0.0f;   // and how: how solid, and how soft its ends
};

// One wrapped lyric line, and one scrolling lyric list: its line layouts and
// its scroll and highlight state.
struct LyricLayout { ComPtr<IDWriteTextLayout> layout; float height = 0.0f; UINT32 length = 0; bool note = false; };   // note: the music note is drawn
struct LyricList {
    // `scrollPos` counts in lines, or for lyrics without times in pixels.
    std::unordered_map<int, LyricLayout> layouts;
    std::wstring layoutsKey;
    float scrollPos = 0.0f, scrollSpeed = 0.0f;
    bool placed = false;   // it has been at a line of lyrics with times
    std::wstring track;
    int highlight = -1, prevHighlight = -1;
    double highlightAt = -1.0;
};

ScrollList g_plainScroll;   // of the lyrics without times in the open island, for the wheel. Window thread

// Lyrics with times follow the song. The wheel looks further up or down, and a few seconds later they are back at the line that
// is sung. Window thread.
struct LyricsBrowse {
    static constexpr double kStays = 3.0;
    bool on = false;
    float at = 0.0f;              // the line at the top, or between two
    float first = 0.0f, last = 0.0f;   // the ends
    bool turned = false;          // since the last frame
    double until = 0.0;
    bool By(float lines) {   // false: there is nothing to look at
        if (last <= first) return false;
        at = std::clamp(at + lines, first, last);
        on = turned = true;
        return true;
    }
} g_browse;

// How a list is set: its type and margins, in design px. `anchor` is how far down the current line is.
struct ListType { float scale = 1.0f, px = 0.0f, sidePad = 0.0f, anchor = 0.0f, fadeZone = 0.0f; };
// How a lyric list was drawn, so a frozen copy of it can fade out after the content changes.
struct LyricsListLook {
    D2D1_RECT_F rect{};
    ListType type;
    bool plain = false;   // without times: every line looks the same
};

// Content hand-over for a lyrics view: the outgoing content (a frozen list or a message)
// fades out and drifts up while the new content fades in and rises into place.
struct LyricsSwap {
    std::wstring key;
    int curKind = -1;  // last frame: 0 list, 1 message, 2 spinner
    std::wstring curMsg;
    D2D1_COLOR_F curMsgColor{};
    D2D1_RECT_F curMsgRect{};
    LyricsListLook curLook;
    int prevKind = -1;
    std::wstring prevMsg;
    D2D1_COLOR_F prevMsgColor{};
    D2D1_RECT_F prevMsgRect{};
    LyricList prevList;
    LyricsListLook prevLook;
    float spinner = 0.0f, prevSpinner = 0.0f;   // how much of it there was, 0..1
    D2D1_RECT_F spinnerRect{};
    // Since when each of them comes or goes. Lyrics may be found before what the spinner took over from has gone.
    double at = -10.0, prevAt = -10.0, spinnerAt = -10.0;
};

// Every lyrics surface: the lyrics pane and the collapsed-pill line, plus their
// shared list, swaps and sing-along.
class View {
   public:
    explicit View(RenderCore& core) : core_(core) {}
    RenderCore& core_;
    // The music note of a stretch nobody sings, about as tall as the letters beside it look.
    void DrawNote(D2D1_POINT_2F centre, float fontPx, float opacity) {
        core_.glyphs_.DrawIcon(FluentGlyphs::kMusicNote, centre, fontPx * 1.2f, IslandUI::White(opacity));
    }

    static constexpr float kPlainLine = 0.85f;
    static constexpr float kNextLines = 0.32f, kSungLines = 0.20f;   // beside the current line's 1
    static constexpr float kBrowsed = 0.45f, kPointed = 0.70f;       // any line while the wheel looks around, and the one under the pointer

    static constexpr int64_t kIntroMs = 2000;
    // The list as it is drawn in this frame.
    struct ListFrame {
        LyricList& list;
        const AppState& state;
        const Settings& settings;
        D2D1_RECT_F rect;
        ListType type;
        IDWriteTextFormat* format;
        double now;

        float Left() const { return rect.left + type.sidePad * type.scale; }
        float Right() const { return rect.right - type.sidePad * type.scale; }
        float LineGap() const { return type.px * 0.41f * type.scale; }
        int Count() const { return static_cast<int>(state.lyrics->lines.size()); }
        const LyricsLine& Line(int i) const { return state.lyrics->lines[static_cast<size_t>(i)]; }
        // -1 is the music before the first line, if there is enough of it.
        int First() const { return Count() > 0 && Line(0).timeMs >= kIntroMs && !Line(0).text.empty() ? -1 : 0; }
        bool IsNote(int i) const { return i < 0 || Line(i).text.empty(); }
        // A line that leaves at the top fades as a whole. The bottom edge fades pixel by pixel, by the mask.
        float Seen(float top, float bottom) const {
            if (bottom < rect.top || top > rect.bottom) return 0.0f;
            return SmoothStep01(((top + bottom) * 0.5f - rect.top) / (type.fadeZone * type.scale));
        }
    };

    // Each line is laid out once, until the song, the width or the font changes.
    void KeepLayouts(const ListFrame& f, const IslandUI::Ui& ui) {
        std::wstring key = std::format(L"{}|{}|{}|{}|{}|{}", f.state.lyrics->matchedArtist, f.state.lyrics->matchedTitle, static_cast<int>((f.Right() - f.Left()) * 4.0f),
                                       static_cast<int>(f.type.px * f.type.scale * 10.0f), ui.size, ui.family);
        if (key == f.list.layoutsKey) return;
        f.list.layouts.clear();
        f.list.layoutsKey = std::move(key);
    }
    const LyricLayout& LayoutOf(const ListFrame& f, int i) {
        auto [at, isNew] = f.list.layouts.try_emplace(i);
        LyricLayout& line = at->second;
        if (!isNew) return line;
        line.note = f.IsNote(i);
        const std::wstring text = line.note ? L" " : f.Line(i).text;   // the note is drawn over it
        if (FAILED(core_.dwriteFactory_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), f.format, f.Right() - f.Left(), 2000.0f, &line.layout))) return line;
        line.layout->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
        line.layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        line.layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        DWRITE_TEXT_METRICS metrics{};
        if (SUCCEEDED(line.layout->GetMetrics(&metrics))) line.height = metrics.height;
        line.length = static_cast<UINT32>(text.size());
        return line;
    }
    void DrawLine(const ListFrame& f, const LyricLayout& line, float top, float opacity) {
        if (ID2D1SolidColorBrush* b = core_.AcquireBrush(IslandUI::White(opacity))) TextCache::DrawLayout(core_.target_.Get(), {f.Left(), top}, line.layout.Get(), b);
    }
    // Its left edge lines up with the text's.
    void DrawNoteLine(const ListFrame& f, const LyricLayout& line, float top, float opacity) { DrawNoteAt(f.Left(), f.type, line, top, opacity); }
    void DrawNoteAt(float left, const ListType& type, const LyricLayout& line, float top, float opacity) {
        const float px = type.px * type.scale;
        DrawNote({left + px * 0.40f, top + line.height * 0.5f}, px, opacity);
    }

    void DrawLyricList(LyricList& list, const AppState& state, D2D1_RECT_F rect, const Settings& settings, double now, const ListType& type, bool snap) {
        IslandUI::Ui& ui = core_.IslandUiFor(settings, type.scale);
        const ListFrame f{list, state, settings, rect, type, ui.Font(type.px, DWRITE_FONT_WEIGHT_SEMI_BOLD), now};
        if (!f.format || !core_.dwriteFactory_) return;
        KeepLayouts(f, ui);

        // Down to nothing at the bottom, so a long line that comes up dissolves instead of running into what is under the list.
        const float bottomFade = std::max(type.fadeZone, 24.0f) * type.scale;
        ID2D1Layer* layer = core_.AcquireLayer();
        ID2D1LinearGradientBrush* mask = nullptr;
        if (layer && rect.bottom - rect.top > bottomFade) {
            const D2D1_GRADIENT_STOP stops[] = {{0.0f, IslandUI::White(1)}, {1.0f, IslandUI::White(0)}};
            mask = core_.UseLinearGradient(lyricsBottomMask_, stops, 2, {rect.left, rect.bottom - bottomFade}, {rect.left, rect.bottom});
        }
        if (mask) core_.target_->PushLayer(D2D1::LayerParameters(rect, nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), 1.0f, mask), layer);
        else core_.target_->PushAxisAlignedClip(rect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        if (state.lyrics->synced) DrawTimedLines(f, snap);
        else ScrollPlainLines(f, bottomFade), DrawPlainLines(f);
        if (mask) core_.target_->PopLayer();
        else core_.target_->PopAxisAlignedClip();
    }

    // Without times they start at the top, and the wheel scrolls them. They stay there while the island is closed.
    void ScrollPlainLines(const ListFrame& f, float bottomFade) {
        const std::wstring track = f.state.lyrics->matchedArtist + L"|" + f.state.lyrics->matchedTitle;
        if (std::exchange(f.list.track, track) != track) g_plainScroll = {};
        float height = std::min(20.0f, f.type.anchor) * f.type.scale - f.LineGap();
        for (int i = 0; i < f.Count(); ++i) height += LayoutOf(f, i).height + f.LineGap();
        g_plainScroll.Lay(height, f.rect.bottom - f.rect.top - bottomFade);   // the last line comes up out of the fade
        if (g_plainScroll.Step(g_frame.dt)) KeepAnimating();
        f.list.scrollPos = g_plainScroll.at.value;
        core_.AddHit(HitKind::LyricsList, 0, f.rect);
    }
    void DrawPlainLines(const ListFrame& f) {
        f.list.highlight = -1;
        f.list.placed = false;   // the next ones with times start at their line
        g_browse = {};
        float top = f.rect.top + std::min(20.0f, f.type.anchor) * f.type.scale - f.list.scrollPos;
        for (int i = 0; i < f.Count() && top < f.rect.bottom; ++i) {
            const LyricLayout& line = LayoutOf(f, i);
            if (!line.layout) continue;
            const float opacity = kPlainLine * f.Seen(top, top + line.height);
            if (f.Line(i).text.empty()) DrawNoteLine(f, line, top, opacity);
            else DrawLine(f, line, top, opacity);
            top += line.height + f.LineGap();
        }
    }

    // Scrolls to the current line, or to where the wheel looks, as the light goes over to the current one. Returns how far that
    // is, from 0 to 1.
    static float StepScroll(const ListFrame& f, int current, bool snap) {
        constexpr float kLightSec = 0.45f;
        LyricList& s = f.list;
        LyricsBrowse& b = g_browse;
        const std::wstring track = f.state.lyrics->matchedArtist + L"|" + f.state.lyrics->matchedTitle;
        const bool fresh = track != s.track || !s.placed || snap;   // just come on screen: there already
        b.first = static_cast<float>(f.First()), b.last = static_cast<float>(f.Count() - 1);
        if (std::exchange(b.turned, false)) b.until = f.now + LyricsBrowse::kStays;
        if (fresh || f.now >= b.until) b.on = false;
        if (b.on) DrawAgainAt(b.until);
        else b.at = static_cast<float>(current);
        SpringFloat scroll(s.scrollPos);
        scroll.velocity = s.scrollSpeed;
        if (fresh || ReduceMotion()) scroll = b.at;
        else if (scroll.Step(b.at, g_frame.dt, LyricsMotion::kResponse, LyricsMotion::kDamping, 0.001f)) KeepAnimating();
        s.scrollPos = scroll.value, s.scrollSpeed = scroll.velocity;
        if (fresh) {
            s.placed = true;
            s.track = track;
            s.highlight = s.prevHighlight = current;
            s.highlightAt = -10.0;
        } else if (current != s.highlight) {
            s.prevHighlight = std::exchange(s.highlight, current);
            s.highlightAt = f.now;
        }
        const float lit = SmoothStep01(MotionSince(s.highlightAt, f.now) / kLightSec);
        if (lit < 1.0f) KeepAnimating();
        return lit;
    }
    void DrawTimedLines(const ListFrame& f, bool snap) {
        const int64_t posMs = LyricsPositionMs(f.state);
        const int count = f.Count(), before = f.First(), current = std::max(before, LyricLineAt(f.state.lyrics->lines, posMs));
        if (count == 0) return;
        const bool sameSong = f.list.placed && f.list.track == f.state.lyrics->matchedArtist + L"|" + f.state.lyrics->matchedTitle;
        if (!sameSong) lineHover_.clear();
        const float lit = StepScroll(f, current, snap), browsed = Clamp(browsing_.To(g_browse.on ? 1.0f : 0.0f, Springs::kChange), 0.0f, 1.0f);
        core_.AddHit(HitKind::LyricsList, 0, f.rect);

        const int first = std::clamp(static_cast<int>(std::floor(f.list.scrollPos)), before, count - 1);
        const float past = Clamp(f.list.scrollPos - static_cast<float>(first), 0.0f, 1.0f);
        const float start = f.rect.top + f.type.anchor * f.type.scale - past * (LayoutOf(f, first).height + f.LineGap());
        ForEachLine(f.rect, first, start, f.LineGap(), [&](int i) { return i >= before && i < count ? &LayoutOf(f, i) : nullptr; }, [&](int i, float top) {
            const float light = i == f.list.highlight ? lit : i == f.list.prevHighlight ? 1.0f - lit : 0.0f;
            const float rest = i < current ? kSungLines : kNextLines;
            DrawTimedLine(f, i, top, rest + (kBrowsed - rest) * browsed, light, posMs);
        });
    }
    // Every line that shows in `rect`, when the top of line `first` is at `start`.
    template <class LayoutAt, class Draw>
    static void ForEachLine(const D2D1_RECT_F& rect, int first, float start, float gap, const LayoutAt& layoutAt, const Draw& draw) {
        float top = start;
        for (int i = first; top < rect.bottom; ++i) {
            const LyricLayout* line = layoutAt(i);
            if (!line) break;
            draw(i, top);
            top += line->height + gap;
        }
        top = start;
        for (int i = first - 1;; --i) {
            const LyricLayout* line = layoutAt(i);
            if (!line) break;
            top -= line->height + gap;
            if (top + line->height < rect.top) break;
            draw(i, top);
        }
    }
    // `rest`: how bright it is when it isn't the current one. `light`: how far it is that, from 0 to 1.
    void DrawTimedLine(const ListFrame& f, int i, float top, float rest, float light, int64_t posMs) {
        const LyricLayout& line = LayoutOf(f, i);
        const float seen = line.layout ? f.Seen(top, top + line.height) : 0.0f;
        if (seen <= 0.01f) return;
        // A click goes there in the song.
        if (seen > 0.35f && i >= 0 && f.Line(i).timeMs >= 0 && f.state.media->CanSeek()) {
            core_.AddHit(HitKind::LyricLine, i, D2D1::RectF(f.Left(), top - f.LineGap() * 0.5f, f.Right(), top + line.height + f.LineGap() * 0.5f));
        }
        rest += (std::max(rest, kPointed) - rest) * PointerMotion::Hover(lineHover_[i], i >= 0 && g_store.pointer.Hovered(HitKind::LyricLine) == i);
        const float opacity = (rest + (1.0f - rest) * light) * seen;
        if (line.note) return DrawNoteLine(f, line, top, opacity);
        if (!f.settings.karaokeLyrics || i != f.list.highlight) return DrawLine(f, line, top, opacity);
        DrawLine(f, line, top, (rest + (0.38f - rest) * light) * seen);
        DrawSungPart(f, line, top, light * seen, Clamp(Sung(f.state, i).Gliding(posMs), 0.0, static_cast<double>(line.length)));
    }
    // Sing-along: up to `sung`, in letters, the line lights up behind a soft edge, row by row.
    void DrawSungPart(const ListFrame& f, const LyricLayout& line, float top, float opacity, double sung) {
        if (sung <= 0.0) return;
        const UINT32 letter = std::min(static_cast<UINT32>(sung), line.length - 1);
        FLOAT x = 0, y = 0, nextX = 0, nextY = 0;
        DWRITE_HIT_TEST_METRICS row{};
        line.layout->HitTestTextPosition(letter, FALSE, &x, &y, &row);
        line.layout->HitTestTextPosition(letter, TRUE, &nextX, &nextY, &row);
        const float within = static_cast<float>(sung - static_cast<double>(letter));
        const float at = x + (std::fabs(nextY - y) < 0.5f ? (nextX - x) * within : 0.0f), edge = 14.0f * f.type.scale;
        const auto [from, to] = RowOf(line, letter);
        const float rowTop = top + y;
        const auto clipped = [&](float from, float to, ID2D1Brush* brush) {
            core_.target_->PushAxisAlignedClip(D2D1::RectF(f.rect.left, from, f.rect.right, to), D2D1_ANTIALIAS_MODE_ALIASED);
            TextCache::DrawLayout(core_.target_.Get(), {f.Left(), top}, line.layout.Get(), brush);
            core_.target_->PopAxisAlignedClip();
        };
        if (rowTop > top) if (ID2D1SolidColorBrush* b = core_.AcquireBrush(IslandUI::White(opacity))) clipped(top, rowTop, b);   // the rows before
        if (ID2D1Brush* wipe = WipeAt(f.Left() + EdgeAt(from, to, at, edge), rowTop, edge, opacity)) clipped(rowTop, rowTop + row.height, wipe);
    }
    // Where the row that `letter` is on begins and ends.
    static std::pair<float, float> RowOf(const LyricLayout& line, UINT32 letter) {
        std::array<DWRITE_LINE_METRICS, 12> rows;
        UINT32 count = 0, first = 0;
        if (FAILED(line.layout->GetLineMetrics(rows.data(), static_cast<UINT32>(rows.size()), &count))) return {0.0f, 0.0f};
        for (UINT32 i = 0; i < count; first += rows[i++].length) {
            if (letter >= first + rows[i].length && i + 1 < count) continue;
            const UINT32 letters = rows[i].length - std::min(rows[i].trailingWhitespaceLength, rows[i].length);
            FLOAT from = 0, to = 0, y = 0;
            DWRITE_HIT_TEST_METRICS box{};
            line.layout->HitTestTextPosition(first, FALSE, &from, &y, &box);
            line.layout->HitTestTextPosition(first + (letters ? letters - 1 : 0), TRUE, &to, &y, &box);
            return {from, to};
        }
        return {0.0f, 0.0f};
    }

    // White up to `x`, with a soft edge. nullptr if there is no brush to be had.
    ID2D1Brush* WipeAt(float x, float y, float edge, float opacity) {
        const D2D1_GRADIENT_STOP stops[] = {{0.0f, IslandUI::White(1)}, {1.0f, IslandUI::White(0)}};
        ID2D1LinearGradientBrush* brush = core_.UseLinearGradient(lyricWipe_, stops, 2, {x - edge, y}, {x + edge * kEdgeAhead, y});
        if (brush) brush->SetOpacity(opacity);
        return brush;
    }

    // The lyrics bubble, bare like the transport glyphs: the halo only comes up on
    // hover or press. Full white while the lyrics view is open, dimmer when not.
    // Fades in and out with the source, like shuffle and repeat.
    void DrawLyricsButton(D2D1_POINT_2F c, float mix, bool available) {
        if (!glyphQuote_) glyphQuote_ = core_.glyphs_.BuildSvgGlyph(kSvgQuoteBubble, 15.0f / 60.52f, 0.0f);
        const bool pressed = g_store.pointer.Pressed(HitKind::LyricsButton) == 0;
        PointerMotion::Hover(lyricsBtnHover_, g_store.pointer.Hovered(HitKind::LyricsButton) == 0);
        PointerMotion::Press(lyricsBtnPress_, pressed);
        const float vis = Clamp(lyricsBtnShown_.To(available ? 1.0f : 0.0f, PointerMotion::kHover), 0.0f, 1.0f);
        if (vis < 0.004f) return;

        const float hover = lyricsBtnHover_, press = lyricsBtnPress_;
        const float highlight = std::max(Fill::kCard * hover, MediaLayout::kPressedHalo * press);   // same halo as the transport buttons
        if (highlight > 0.003f) {
            const float hr = MediaLayout::kSmallHaloRadius * (1.0f - PointerMotion::kSink * press);
            if (ID2D1SolidColorBrush* bg = core_.AcquireBrush(IslandUI::White(highlight * vis))) {
                core_.target_->FillEllipse(D2D1::Ellipse(c, hr, hr), bg);
            }
        }
        const float rest = 0.60f + 0.25f * hover;
        const float opacity = (rest + (1.0f - rest) * Clamp(mix, 0.0f, 1.0f)) * vis;
        core_.glyphs_.FillTransportGlyph(glyphQuote_.Get(), c, 1.0f - PointerMotion::kSink * press, opacity);
    }

    // The lyrics pane, below the small cover and the title (DrawSongText): big bold left-aligned lines, the current one
    // white, the rest dim, fading out at the top and bottom of the zone. Same list, motion and sing-along as the
    // collapsed line.
    void DrawLyricsPane(const AppState& state, D2D1_RECT_F rect, const Settings& settings,
                                 double now, float mix) {
        if (mix <= 0.003f || !core_.dwriteFactory_) return;
        const bool fresh = immSeen_.Here();
        // The lyrics come in once the title and the artist are on their way up, and go before those are back.
        const float shown = SmoothStep01(Clamp((mix - 0.35f) / 0.6f, 0.0f, 1.0f));
        LyricsOnScreen(state, now);

        const RenderCore::Fade fade(core_, shown);
        IslandUI::Ui& ui = core_.IslandUiFor(settings, 1.0f);

        // Lyrics zone, between the header and the scrubber. As wide as the open island also while that is still growing,
        // so that no line wraps anew.
        const D2D1_RECT_F zone = D2D1::RectF(rect.left, rect.top + LyricsPaneLayout::kLyricsTop, rect.left + MediaLayout::kExpandedWidth,
                                             rect.top + LyricsPaneLayout::kLyricsBottom);
        const bool matched = state.lyrics->matchedTitle == state.media->title &&
                             state.lyrics->matchedArtist == state.media->artist;
        const D2D1_RECT_F msg = D2D1::RectF(zone.left + LyricsPaneLayout::kArtLeft, zone.top,
                                            zone.right - LyricsPaneLayout::kArtLeft, zone.bottom);
        const bool loading = state.lyrics->fetching || (state.lyrics->hasData && !matched);
        const bool none = !loading && (!state.lyrics->hasData || state.lyrics->lines.empty());
        const std::wstring swapKey = loading ? std::wstring(L"loading") : none ? std::wstring(state.lyrics->instrumental ? L"instrumental" : L"none")
            : L"L|" + state.lyrics->matchedArtist + L"|" + state.lyrics->matchedTitle;
        float swapDy = 0.0f;
        const float swapIn = BeginLyricsSwap(lyricsPaneSwap_, lyricsPane_, ui, swapKey, now, !fresh, swapDy);
        const RenderCore::Fade swapFade(core_, swapIn);
        const Transformed swapMoved(core_.target_.Get(), D2D1::Matrix3x2F::Translation(0.0f, loading ? 0.0f : swapDy));   // the spinner grows in place
        if (loading && !ReduceMotion()) {
            DrawSpinner(core_, msg, 1.0f, swapIn, now);
            lyricsPaneSwap_.curKind = 2;
            lyricsPaneSwap_.spinnerRect = msg;
            lyricsPaneSwap_.spinner = swapIn;
        } else if (loading || none) {   // a spinner that stands still would look stuck, so then it is said in words
            const std::wstring text = loading ? L"Loading lyrics" : state.lyrics->instrumental && matched ? L"Instrumental" : L"Lyrics not available";
            IslandUI::Text(ui, text, 15, DWRITE_FONT_WEIGHT_SEMI_BOLD, msg, SystemColor::kSecondaryLabel, DWRITE_TEXT_ALIGNMENT_CENTER);
            NoteLyricsMessage(lyricsPaneSwap_, text, SystemColor::kSecondaryLabel, msg);
        } else {
            const ListType type{1.0f, LyricsPaneLayout::kLinePx, LyricsPaneLayout::kArtLeft, LyricsPaneLayout::kLineTop, 12.0f};
            DrawLyricList(lyricsPane_, state, zone, settings, now, type, !fresh);
            lyricsPaneSwap_.curKind = 0;
            lyricsPaneSwap_.curLook = LyricsListLook{zone, type, !state.lyrics->synced};
        }
    }

    // When a line's parts light up. Kept for as long as the song is the same.
    const SungLine& Sung(const AppState& state, int i) {
        const LyricsLines& lines = state.lyrics->lines;
        if (!lines.SameAs(sungLines_)) {
            sungLines_ = lines;
            sungPace_ = SongPace(lines.vec());
            sung_.clear();
        }
        const int64_t endMs = LyricEndMs(state, i);
        auto& [before, line] = sung_[i];
        if (!line || before != endMs) {   // the length of the song can come late
            before = endMs;
            line.emplace(lines[i], endMs, sungPace_);
        }
        return *line;
    }

    // Builds the cached layout for one lyric line.
    void BuildCollapsedLyricLine(CollapsedLyricLine& out, const std::wstring& text,
                                 IDWriteTextFormat* fmt) {
        out.text = text;
        out.layout.Reset();
        out.width = 0.0f;
        out.height = 0.0f;
        if (SUCCEEDED(core_.dwriteFactory_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()),
                                                       fmt, 4096.0f, 40.0f, &out.layout)) &&
            out.layout) {
            // Other draw code flips the shared format's alignment temporarily;
            // pin it here so positioning below never depends on that.
            out.layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            out.layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
            DWRITE_TEXT_METRICS tm{};
            out.layout->GetMetrics(&tm);
            out.width = tm.widthIncludingTrailingWhitespace;
            out.height = tm.height;
        }
    }

    // When the next line starts, or the song ends.
    static int64_t LyricEndMs(const AppState& state, int i) {
        const auto& lines = state.lyrics->lines;
        if (i + 1 < static_cast<int>(lines.size())) return lines[i + 1].timeMs;
        return state.media->endTicks > 0 ? state.media->endTicks / 10000 : lines[i].timeMs + 4000;
    }
    // Where the sung part of the pill's line ends, along its layout.
    float CollapsedWipe(const AppState& state, const CollapsedLyricLine& c, int i, int64_t posMs) {
        return ReachOf(c.layout.Get(), Sung(state, i).Gliding(posMs), static_cast<UINT32>(c.text.size()), c.width);
    }
    // How far a line that is too long for the pill should have moved to the left: along with the wipe (< 0: there is
    // none), kept a little right of the centre, or else with the time.
    static float CollapsedPan(const AppState& state, int i, int64_t posMs, float room, float overflow, float wipe) {
        if (wipe >= 0.0f) return Clamp(wipe - room * 0.62f, 0.0f, overflow);
        const int64_t startMs = state.lyrics->lines[i].timeMs, span = LyricEndMs(state, i) - startMs;
        const float prog = span > 0 ? Clamp(static_cast<float>(posMs - startMs) / static_cast<float>(span), 0.0f, 1.0f) : 1.0f;
        return overflow * SmoothStep01((prog - 0.12f) / 0.70f);
    }

    // The line on the closed island, in `area`. On a new one the old line rises and fades as the new one comes up from below.
    void DrawCollapsedLyrics(const AppState& state, D2D1_RECT_F area, double now, float alpha, bool karaoke, bool title) {
        IDWriteTextFormat* format = core_.textFormat_.Get();
        if (!format || !core_.dwriteFactory_ || alpha <= 0.01f || area.right - area.left < 40.0f) return;
        if (std::exchange(fontsSeen_, core_.fontsMade_) != core_.fontsMade_) {   // the lines were laid out in the old font
            collapsedLyricCur_ = collapsedLyricPrev_ = CollapsedLyricLine{};
            collapsedLyricIdx_ = -2;
        }
        const bool timed = HasSyncedLyrics(state);
        const int64_t posMs = timed ? LyricsPositionMs(state) : 0;
        const int line = title || !timed ? kTitleLine : LyricLineAt(state.lyrics->lines, posMs);
        ChangePillLine(state, line, format, now);
        if (!collapsedLyricCur_.layout) return;

        const float since = MotionSince(collapsedLyricAnimStart_, now);
        const PillChange change = since >= 1.1f ? PillChange{} : PillChangeAt(std::max(since, 0.0f));
        if (since < 1.1f) KeepAnimating();
        alpha *= collapsedLyricPlayMix_.To(state.media->playing.Shown() ? 1.0f : 0.5f, 0.4f);   // paused it stays put, muted

        core_.target_->PushAxisAlignedClip(area, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        const float middle = (area.top + area.bottom) * 0.5f, px = format->GetFontSize();
        if (const CollapsedLyricLine& old = collapsedLyricPrev_; old.layout && change.oldSeen > 0.0f) {
            DrawPillLine(old, old.x, middle - old.height * 0.5f - change.way * kRise, px, alpha * change.oldSeen * old.seen);
            core_.titles_.DrawMarqueeEdges(area, area.top, area.bottom, old.cutLeft * change.oldSeen, old.cutRight * change.oldSeen);
        }
        DrawCurrentPillLine(state, area, line, posMs, karaoke, px, alpha, change, now);
        core_.target_->PopAxisAlignedClip();
    }

    static constexpr int kTitleLine = -3;   // in place of a line of the lyrics. -1 is before the first one
    static constexpr float kRise = 12.0f;
    // Lays out what is shown when that changes.
    void ChangePillLine(const AppState& state, int line, IDWriteTextFormat* format, double now) {
        const bool here = collapsedLyricSeen_.Here(), title = line == kTitleLine;
        const auto& media = *state.media;
        if (title && media.title.empty()) return;   // on its way out: what was there fades
        std::wstring text = title ? media.title : line >= 0 ? state.lyrics->lines[static_cast<size_t>(line)].text : L"";
        const bool note = !title && text.empty();
        if (note) text = L" ";
        if (line == collapsedLyricIdx_ && text == collapsedLyricCur_.text && media.title == collapsedLyricTitle_ && media.artist == collapsedLyricArtist_) return;
        const bool first = collapsedLyricIdx_ == -2 || !here;   // it was away, so there is nothing to come from
        collapsedLyricPrev_ = first ? CollapsedLyricLine{} : std::move(collapsedLyricCur_);
        collapsedLyricAnimStart_ = first ? now - 100.0 : now;
        collapsedLyricTitle_ = media.title;
        collapsedLyricArtist_ = media.artist;
        collapsedLyricIdx_ = line;
        BuildCollapsedLyricLine(collapsedLyricCur_, text, format);
        collapsedLyricCur_.isNote = note;
        collapsedLyricCur_.isTitle = title;
        collapsedLyricPan_ = 0.0f;   // each starts at its left edge
    }
    // As in the open island: the new line comes as dim as a next line there and lights up, and the old one dims to a sung one.
    struct PillChange { float way = 1.0f, newSeen = 1.0f, oldSeen = 0.0f; };
    static PillChange PillChangeAt(float since) {
        constexpr float kNext = 0.50f, kSung = 0.36f;
        const float light = SmoothStep01(since / 0.45f), comes = SmoothStep01(since / 0.16f), goes = SmoothStep01(since / 0.40f);
        return {SpringCurve(since, LyricsMotion::kResponse, LyricsMotion::kDamping), comes * (kNext + (1.0f - kNext) * light),
                (1.0f - goes) * (1.0f - (1.0f - kSung) * light)};
    }
    void DrawPillText(const CollapsedLyricLine& line, float x, float y, float opacity) {
        if (ID2D1SolidColorBrush* b = core_.AcquireBrush(SystemColor::A(SystemColor::kLabel, opacity))) TextCache::DrawLayout(core_.target_.Get(), {x, y}, line.layout.Get(), b);
    }
    void DrawPillLine(const CollapsedLyricLine& line, float x, float y, float px, float opacity) {
        if (line.isNote) DrawNote({x + line.width * 0.5f, y + line.height * 0.5f}, px, opacity);
        else DrawPillText(line, x, y, opacity);
    }
    void DrawCurrentPillLine(const AppState& state, const D2D1_RECT_F& area, int index, int64_t posMs, bool karaoke, float px, float alpha,
                             const PillChange& change, double now) {
        CollapsedLyricLine& line = collapsedLyricCur_;
        const float room = area.right - area.left, over = line.width - room;
        const bool sung = !line.isTitle && !line.isNote && index >= 0;
        const float wipe = karaoke && sung ? CollapsedWipe(state, line, index, posMs) : -1.0f;

        float x = area.left + (room - line.width) * 0.5f, scrolled = over * 0.5f, cycle = 0.0f;   // cycle: only of a title that goes round
        if (over > 0.0f && line.isTitle) {
            // In step with the player's, so opening the island carries on from here.
            cycle = line.width + ScrollingText::kMarqueeGap;
            scrolled = core_.titles_.TitleTrips(line.text, now) * cycle;
            x = area.left - std::fmod(scrolled, cycle);
            core_.titles_.KeepScrolling(core_.titles_.titleScroll_.startedAt, now);
        } else if (over > 0.0f && index >= 0) {
            // On a spring, which evens out the letters' steps and any correction of the position.
            scrolled = Clamp(collapsedLyricPan_.To(CollapsedPan(state, index, posMs, room, over, wipe), 0.6f), 0.0f, over);
            x = area.left - scrolled;
        }
        line.x = x;
        const float y = (area.top + area.bottom) * 0.5f - line.height * 0.5f + (1.0f - change.way) * kRise;
        line.seen = change.newSeen * (line.isTitle ? 0.90f : 0.97f);
        const float opacity = alpha * line.seen;
        DrawPillLine(line, x, y, px, wipe >= 0.0f ? opacity * 0.38f : opacity);
        if (wipe >= 0.0f && wipe < line.width && state.media->playing.Shown()) KeepAnimatingGently();   // the light needs more pictures than the waveform
        if (wipe > 0.0f) {
            constexpr float kEdge = 14.0f;
            if (ID2D1Brush* b = WipeAt(x + EdgeAt(0.0f, line.width, wipe, kEdge), y, kEdge, opacity)) TextCache::DrawLayout(core_.target_.Get(), {x, y}, line.layout.Get(), b);
        }
        if (cycle > 0.0f) DrawPillText(line, x + cycle, y, opacity);
        // Soft edges, as in the player: right while text runs past it, left while it is scrolled.
        line.cutLeft = over > 0.0f ? Clamp(scrolled / 10.0f, 0.0f, 1.0f) * change.newSeen : 0.0f;
        line.cutRight = over <= 0.0f ? 0.0f : cycle > 0.0f ? change.newSeen : Clamp((over - scrolled) / 10.0f, 0.0f, 1.0f) * change.newSeen;
        core_.titles_.DrawMarqueeEdges(area, area.top, area.bottom, line.cutLeft, line.cutRight);
    }

    // Glyph outlines from Microsoft's Fluent UI System Icons (MIT, copyright Microsoft
    // Corporation), filled style, converted to path data (y up) and sized to the units the
    // scales below expect. Transport: play, pause, next and previous; the lyrics button is
    // comment_note.
    static constexpr const char* kSvgQuoteBubble =
        "M 41.306 71.285 C 38.377 71.285 36.003 68.911 36.003 65.982 L 36.003 50.074 C 36.003 47.146 38.377 44.772 41.306 44.772 L 59.865 44.772 C 62.794 44.772 65.168 47.146 65.168 50.074 L 65.168 65.982 C 65.168 68.911 62.794 71.285 59.865 71.285 L 41.306 71.285 Z M 41.306 62.005 C 41.306 62.737 41.9 63.331 42.632 63.331 L 58.54 63.331 C 59.272 63.331 59.865 62.737 59.865 62.005 C 59.865 61.273 59.272 60.68 58.54 60.68 L 42.632 60.68 C 41.9 60.68 41.306 61.273 41.306 62.005 Z M 41.306 54.051 C 41.306 54.783 41.9 55.377 42.632 55.377 L 58.54 55.377 C 59.272 55.377 59.865 54.783 59.865 54.051 C 59.865 53.319 59.272 52.726 58.54 52.726 L 42.632 52.726 C 41.9 52.726 41.306 53.319 41.306 54.051 Z M 18.107 65.982 L 33.352 65.982 L 33.352 50.074 C 33.352 45.681 36.913 42.12 41.306 42.12 L 59.865 42.12 C 60.795 42.12 61.687 42.28 62.517 42.573 L 62.517 34.829 C 62.517 30.07 58.659 26.212 53.9 26.212 L 38.655 26.212 L 25.398 16.27 C 23.213 14.631 20.095 16.19 20.095 18.921 L 20.095 26.212 L 18.107 26.212 C 13.348 26.212 9.49 30.07 9.49 34.829 L 9.49 57.365 C 9.49 62.124 13.348 65.982 18.107 65.982 Z";
    // Lyrics view content hand-over (see LyricsSwap). Call before drawing the view's
    // content with that content's key; draws the outgoing content and returns how far
    // the incoming one has come in (alpha, and dy to offset it by).
    float BeginLyricsSwap(LyricsSwap& sw, const LyricList& list, IslandUI::Ui& ui, const std::wstring& key,
                          double now, bool snap, float& dy) {
        dy = 0.0f;
        if (key != sw.key) {
            if (!snap && !sw.key.empty() && sw.curKind >= 0) {
                if (sw.curKind == 2) {
                    sw.prevSpinner = sw.spinner;
                    sw.spinnerAt = now;
                } else {
                    sw.prevKind = sw.curKind;
                    sw.prevAt = now;
                    if (sw.curKind == 0) {
                        sw.prevList = list;
                        sw.prevLook = sw.curLook;
                    } else {
                        sw.prevMsg = sw.curMsg;
                        sw.prevMsgColor = sw.curMsgColor;
                        sw.prevMsgRect = sw.curMsgRect;
                    }
                }
                sw.at = now;
            } else {
                sw.at = -10.0;
            }
            sw.key = key;
        }
        sw.curKind = -1;
        const float el = MotionSince(sw.at, now);
        if (el < 0.0f || el >= 0.9f) {
            if (sw.prevKind == 0) sw.prevList = LyricList{};
            sw.prevKind = -1;
            sw.prevSpinner = 0.0f;
            return 1.0f;
        }
        KeepAnimating();
        const auto left = [now](double since) { return 1.0f - SmoothStep01(MotionSince(since, now) / 0.26f); };
        const float outA = left(sw.prevAt);
        const float outDy = Shift(-8.0f) * SpringCurve(MotionSince(sw.prevAt, now), 0.40f, 1.0f);
        if (outA > 0.0f) {
            if (sw.prevKind == 0) {
                DrawFrozenLyricsList(sw.prevList, sw.prevLook, outA, outDy);
            } else if (sw.prevKind == 1) {
                D2D1_COLOR_F c = sw.prevMsgColor;
                c.a *= outA;
                D2D1_RECT_F r = sw.prevMsgRect;
                r.top += outDy;
                r.bottom += outDy;
                IslandUI::Text(ui, sw.prevMsg, 15, DWRITE_FONT_WEIGHT_SEMI_BOLD, r, c, DWRITE_TEXT_ALIGNMENT_CENTER);
            }
        }
        if (const float much = sw.prevSpinner * left(sw.spinnerAt); much > 0.0f) DrawSpinner(core_, sw.spinnerRect, much, much, now);
        dy = 12.0f * (1.0f - SpringCurve(std::max(0.0f, el - 0.08f), 0.55f, 1.0f));
        return SmoothStep01((el - 0.10f) / 0.35f);
    }

    void NoteLyricsMessage(LyricsSwap& sw, const std::wstring& msg, D2D1_COLOR_F color, D2D1_RECT_F rect) {
        sw.curKind = 1;
        sw.curMsg = msg;
        sw.curMsgColor = color;
        sw.curMsgRect = rect;
    }

    // The list on its way out, as it was in its last frame: the same lines in the same places, without the sing-along.
    void DrawFrozenLyricsList(const LyricList& list, const LyricsListLook& look, float alpha, float dy) {
        const D2D1_RECT_F& rect = look.rect;
        const float scale = look.type.scale, gap = look.type.px * 0.41f * scale, fadeZone = look.type.fadeZone * scale;
        const auto layoutAt = [&](int i) -> const LyricLayout* {
            const auto at = list.layouts.find(i);
            return at != list.layouts.end() && at->second.layout ? &at->second : nullptr;
        };
        const int first = look.plain ? 0 : static_cast<int>(std::floor(list.scrollPos));
        const LyricLayout* top = layoutAt(first);
        if (!top) return;
        const float past = Clamp(list.scrollPos - static_cast<float>(first), 0.0f, 1.0f);
        const float start = look.plain ? std::min(20.0f, look.type.anchor) * scale - list.scrollPos : look.type.anchor * scale - past * (top->height + gap);
        core_.target_->PushAxisAlignedClip(rect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        ForEachLine(rect, first, rect.top + start + dy, gap, layoutAt, [&](int i, float y) {
            const LyricLayout& line = *layoutAt(i);
            const float middle = y + line.height * 0.5f;
            const float seen = SmoothStep01((middle - rect.top) / fadeZone) * SmoothStep01((rect.bottom - middle) / fadeZone);
            const float bright = look.plain ? kPlainLine : i == list.highlight ? 1.0f : i < list.highlight ? kSungLines : kNextLines;
            if (bright * seen <= 0.01f) return;
            if (line.note) DrawNoteAt(rect.left + look.type.sidePad * scale, look.type, line, y, bright * seen * alpha);
            else if (ID2D1SolidColorBrush* b = core_.AcquireBrush(IslandUI::White(bright * seen * alpha)))
                TextCache::DrawLayout(core_.target_.Get(), {rect.left + look.type.sidePad * scale, y}, line.layout.Get(), b);
        });
        core_.target_->PopAxisAlignedClip();
    }

    Animated lyricsBtnHover_, lyricsBtnPress_;
    ComPtr<ID2D1PathGeometry> glyphQuote_;   // the lyrics button
    LyricsSwap lyricsPaneSwap_;
    CollapsedLyricLine collapsedLyricCur_, collapsedLyricPrev_;
    int collapsedLyricIdx_ = -2;             // -2 = nothing built yet (forces a snap)
    int fontsSeen_ = 0;
    RenderCore::LinearGradientSlot lyricsBottomMask_;    // the lists' fade at the bottom edge
    Animated lyricsBtnShown_ = 1.0f;   // fades with FromMusicPlayer()
    LyricsLines sungLines_;
    double sungPace_ = 0.0;
    std::unordered_map<int, std::pair<int64_t, std::optional<SungLine>>> sung_;
    std::wstring collapsedLyricTitle_;
    std::wstring collapsedLyricArtist_;
    double collapsedLyricAnimStart_ = -10.0;
    Presence collapsedLyricSeen_;
    Animated collapsedLyricPan_{0.0f, kForever};          // how far a long line has panned left, in px
    Animated collapsedLyricPlayMix_{1.0f};  // 1 playing, kPausedLevel paused
    Presence immSeen_;
    LyricList lyricsPane_;   // the lyrics pane beside the player
    std::unordered_map<int, Animated> lineHover_;
    Animated browsing_;      // 1 while the wheel looks around
    RenderCore::LinearGradientSlot lyricWipe_;   // the soft edge of the sing-along
};

}  // namespace Lyrics
