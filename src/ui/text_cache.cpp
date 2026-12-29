// Text layout cache
//
// DrawText shapes its string from scratch on every call, and most labels are the same every frame. Keyed by everything
// that affects the layout, including the format's properties, not its address: a rebuilt format can reuse an address.
namespace TextCache {
constexpr float kNoEnd = 4096.0f;   // a line that is measured has all the room it wants
struct Key {
    std::wstring text, family;
    float size = 0, w = 0, h = 0;
    int weight = 0, style = 0, align = 0, para = 0, wrap = 0;
    bool tabular = false;   // every digit the same width, so changing numbers don't jitter
    bool operator==(const Key&) const = default;
};
struct KeyHash {
    size_t operator()(const Key& k) const noexcept {
        size_t h = std::hash<std::wstring>{}(k.text) ^ (std::hash<std::wstring>{}(k.family) << 1);
        auto mix = [&h](uint32_t v) { h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2); };
        mix(uint32_t(k.size * 64)); mix(uint32_t(k.w * 4)); mix(uint32_t(k.h * 4));
        mix(uint32_t(k.weight | (k.style << 12) | (k.align << 16) | (k.para << 20) | (k.wrap << 24)) ^ (k.tabular ? 0x80000000u : 0u));
        return h;
    }
};
struct Entry { Microsoft::WRL::ComPtr<IDWriteTextLayout> layout; uint64_t usedAt = 0; };
inline std::unordered_map<Key, Entry, KeyHash> g_layouts;   // window thread only
inline uint64_t g_frame = 0;

// Once per frame: drops layouts no frame has drawn for ~2 s.
inline void EndFrame() {
    ++g_frame;
    if (g_layouts.size() < 256 || (g_frame & 63) != 0) return;
    std::erase_if(g_layouts, [](const auto& kv) { return g_frame - kv.second.usedAt > 330; });
}

// Segoe UI Variable's small and text cuts have a 7 that is narrower even among the tabular figures. Narrow digits get
// the difference as space around them, or a running time shifts at every 7.
inline void EvenDigits(IDWriteTextLayout* layout, const std::wstring& text, float widest) {
    Microsoft::WRL::ComPtr<IDWriteTextLayout1> spacing;
    if (FAILED(layout->QueryInterface(IID_PPV_ARGS(&spacing)))) return;
    std::vector<DWRITE_CLUSTER_METRICS> clusters(text.size());
    UINT32 count = 0;
    if (FAILED(layout->GetClusterMetrics(clusters.data(), UINT32(clusters.size()), &count))) return;
    auto eachDigit = [&](auto&& f) {
        UINT32 at = 0;
        for (UINT32 i = 0; i < count; at += clusters[i++].length) {
            if (clusters[i].length == 1 && text[at] >= L'0' && text[at] <= L'9') f(at, clusters[i].width);
        }
    };
    eachDigit([&](UINT32, float w) { widest = std::max(widest, w); });
    eachDigit([&](UINT32 at, float w) {
        if (widest - w > 0.005f) spacing->SetCharacterSpacing((widest - w) * 0.5f, (widest - w) * 0.5f, 0.0f, {at, 1});
    });
}

inline IDWriteTextLayout* Get(IDWriteFactory* dw, std::wstring_view s, IDWriteTextFormat* f, float w, float h,
                              bool tabular = false) {
    if (!dw || !f || s.empty()) return nullptr;
    Key k;
    k.text.assign(s);
    wchar_t family[64] = {};
    if (f->GetFontFamilyNameLength() < 63) f->GetFontFamilyName(family, 64);
    k.family = family;
    k.size = f->GetFontSize();
    k.w = std::round(w * 4.0f) / 4.0f;
    k.h = std::round(h * 4.0f) / 4.0f;
    k.weight = int(f->GetFontWeight());
    k.style = int(f->GetFontStyle());
    k.align = int(f->GetTextAlignment());
    k.para = int(f->GetParagraphAlignment());
    k.wrap = int(f->GetWordWrapping());
    k.tabular = tabular;
    auto it = g_layouts.find(k);
    if (it == g_layouts.end()) {
        Entry e;
        if (FAILED(dw->CreateTextLayout(k.text.c_str(), UINT32(k.text.size()), f, std::max(w, 0.0f), std::max(h, 0.0f),
                                        &e.layout)) || !e.layout) {
            return nullptr;
        }
        if (tabular) {
            Microsoft::WRL::ComPtr<IDWriteTypography> typo;
            if (SUCCEEDED(dw->CreateTypography(&typo)) && typo) {
                typo->AddFontFeature({DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES, 1});
                e.layout->SetTypography(typo.Get(), {0, UINT32(k.text.size())});
                // A 0 on its own gives the full width, for a text with nothing but 7s.
                Microsoft::WRL::ComPtr<IDWriteTextLayout> zero;
                DWRITE_TEXT_METRICS m{};
                if (SUCCEEDED(dw->CreateTextLayout(L"0", 1, f, 1000.0f, 100.0f, &zero)) && zero) {
                    zero->SetTypography(typo.Get(), {0, 1});
                    zero->GetMetrics(&m);
                }
                EvenDigits(e.layout.Get(), k.text, m.width);
            }
        }
        it = g_layouts.emplace(std::move(k), std::move(e)).first;
    }
    it->second.usedAt = g_frame;
    return it->second.layout.Get();
}

// Text that moves
//
// Direct2D puts each line of text on whole pixels, so at the end of a movement one line after another would hop to its
// last pixel. So text in motion isn't put on pixels. What moves it says how far it still has to go (Ahead), and so it
// arrives on its pixel. Where nobody can say, it glides the last bit once it rests. Plain logic
// (tests/clicks_test.cpp), with one of these for each picture that is drawn over and over. Window thread only.

// DirectWrite fits the height of letters to whole sizes: at 125% the 14 px ones are 17.5, which is as good as 17 and
// 18. That mustn't hang on the last digits of a scale, or they flip while something moves.
inline float CleanScale(float scale) { return std::round(scale * 16384.0f) / 16384.0f; }

// The mod is stitched into one translation unit. A draw site identifies the visual slot
// even if its words, format or available space change. Lists supply a row key as well.
struct LineId {
	const void* owner;
	uint_least32_t row = 0, column = 0;
	LineId(const void* key) : owner(key) {}
	LineId(std::source_location site) : owner(nullptr), row(site.line()), column(site.column()) {}
	auto operator<=>(const LineId&) const = default;
};

class AlertText {
   public:
	// Rasterize at the unzoomed em size. DirectWrite otherwise changes the hinted
	// glyphs as the spring crosses a pixel boundary, even with NO_SNAP.
	struct Swap { float zoom = 1.0f, centerX = 0.0f; } swap;
	void BeginFrame() { used_ = 0; }
	bool DrawZoomed(ID2D1RenderTarget* rt, const D2D1_MATRIX_3X2_F& m, D2D1_POINT_2F at, float baseline,
					IDWriteTextLayout* layout, ID2D1Brush* brush, D2D1_DRAW_TEXT_OPTIONS options) {
		if (swap.zoom == 1.0f || swap.zoom <= 0 || m._11 != m._22 || !(options & D2D1_DRAW_TEXT_OPTIONS_CLIP)) return false;
		const float scale = CleanScale(m._22 / swap.zoom);
		const float w = std::ceil(layout->GetMaxWidth() * scale) + 4;
		const float h = std::ceil(layout->GetMaxHeight() * scale) + 4;
		if (w > rt->GetMaximumBitmapSize() || h > rt->GetMaximumBitmapSize()) return false;

		// One surface per draw until EndDraw consumes the frame. Reuse them across frames.
		if (used_ == surfaces_.size()) surfaces_.emplace_back();
		auto& surface = surfaces_[used_++];
		if (!surface || surface->GetSize().width < w || surface->GetSize().height < h) {
			surface.Reset();
			if (FAILED(rt->CreateCompatibleRenderTarget(D2D1::SizeF(w, h), &surface))) return false;
		}
		const float x = at.x * m._11 + m._31, y = (at.y + baseline) * m._22 + m._32;
		// Preserve the final subpixel phase horizontally. Only the bitmap moves with the zoom.
		const float restX = x + (at.x - swap.centerX) * (scale - m._11);
		const float left = 2 + (restX - std::floor(restX)), base = 2 + std::ceil(baseline * scale);
		surface->BeginDraw();
		surface->Clear(D2D1::ColorF(0, 0.0f));
		surface->SetTransform(D2D1::Matrix3x2F(scale, 0, 0, scale, left - at.x * scale, base - (at.y + baseline) * scale));
		surface->DrawTextLayout(at, layout, brush, options);
		Microsoft::WRL::ComPtr<ID2D1Bitmap> bitmap;
		if (FAILED(surface->EndDraw()) || FAILED(surface->GetBitmap(&bitmap))) return false;
		const float dx = x - left * swap.zoom, dy = y - base * swap.zoom;
		rt->SetTransform(D2D1::Matrix3x2F::Identity());
		rt->DrawBitmap(bitmap.Get(), D2D1::RectF(dx, dy, dx + w * swap.zoom, dy + h * swap.zoom),
					   1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, D2D1::RectF(0, 0, w, h));
		return true;
	}

   private:
	std::vector<Microsoft::WRL::ComPtr<ID2D1BitmapRenderTarget>> surfaces_;
	size_t used_ = 0;
};

class Resting {
   public:
    void BeginFrame(float dt) {
        ++frame_;
        alerts.BeginFrame();
        dt_ = dt;
        settling_ = false;
        moved_ = std::exchange(moves_, false);
        if ((frame_ & 127) == 0) std::erase_if(lines_, [this](const auto& line) { return frame_ - line.second.frame > 2; });
    }
	// A visible row can outlive its layout and move past other rows. The ordinal
	// below now distinguishes passes within that row only (e.g. a karaoke wipe).
	struct RowKey {
		const void* list = nullptr;
		int64_t id = 0;
		auto operator<=>(const RowKey&) const = default;
	} row;
    unsigned pill = 0;   // main and side, each with its own outgoing and incoming content
    // How far from `y`, in pixels, to draw a line whose baseline will be there.
    float Aside(LineId line, float y) {
        Line* at = nullptr;
        for (int nth = 0; !at; ++nth) {   // the same words may be there more than once
            Line& one = lines_[{pill, row, line, nth}];
            if (one.frame != frame_) at = &one;
        }
        const bool here = at->frame != 0 && at->frame + 1 == frame_;
        const float step = here ? y - at->y : 0.0f;
        const bool moves = here ? std::fabs(step) > kStill * dt_ : moved_;
        moves_ |= here && moves;
        // Once it has a pixel to go to, it stays with that one while it still creeps along a little.
        if (!here || moves || step == 0.0f || std::fabs(at->pixel - y) > 0.75f) at->pixel = PixelFor(y);
        const float goal = moves ? 0.0f : at->pixel - y;
        if (!here) at->aside = goal;
        else at->aside += (goal - at->aside) * (1.0f - std::exp(-dt_ / kGlide));
        if (std::fabs(goal - at->aside) < 0.02f) at->aside = goal;
        settling_ |= moves || at->aside != goal;
        at->y = y;
        at->frame = frame_;
        return at->aside;
    }
    // The nearest one. Halfway, it is the one below, as in Direct2D, also when it is off by a hair: words of two sizes
    // on one baseline stay on it.
    static float PixelFor(float y) { return std::floor(y + 0.51f); }
    // From where something is drawn now to where that will be at rest, in pixels down: times `scale`, and `by` further.
    struct Way {
        float by = 0.0f, scale = 1.0f;
        float operator()(float y) const { return y * scale + by; }
    } way;
    AlertText alerts;
    bool Settling() const { return settling_; }   // the next frame looks different

   private:
    static constexpr float kStill = 0.8f, kGlide = 0.045f;   // px a second; seconds
    struct Line { uint64_t frame = 0; float y = 0.0f, pixel = 0.0f, aside = 0.0f; };
    std::map<std::tuple<unsigned, RowKey, LineId, int>, Line> lines_;
    uint64_t frame_ = 1;
    float dt_ = 0.0f;
    bool moves_ = false, moved_ = false, settling_ = false;   // moved_: something did in the frame before, so what is new may well be on its way too
};
inline Resting* g_resting = nullptr;   // of the picture that is being drawn, if it is one that moves
// Apply the model identity to every label in the row, including helper draws.
class Row {
   public:
	Row(const void* list, int64_t id) : tracker_(g_resting) {
		if (tracker_) previous_ = std::exchange(tracker_->row, Resting::RowKey{list, id});
	}
	~Row() { if (tracker_) tracker_->row = previous_; }
	Row(const Row&) = delete;

   private:
	Resting* tracker_;
	Resting::RowKey previous_;
};

// While one of these is alive, what is drawn still has that way to go. `within`: it moves in something that does too.
class Ahead {
   public:
    explicit Ahead(const Resting::Way& way, bool within = false) : was_(g_resting ? g_resting->way : Resting::Way{}) {
        if (g_resting) g_resting->way = within ? Resting::Way{was_(way.by), was_.scale * way.scale} : way;
    }
    ~Ahead() {
        if (g_resting) g_resting->way = was_;
    }
    Ahead(const Ahead&) = delete;

   private:
    Resting::Way was_;
};

// From the top of the layout.
inline float BaselineOf(IDWriteTextLayout* layout) {
    std::array<DWRITE_LINE_METRICS, 24> lines;
    UINT32 count = 0;
    DWRITE_TEXT_METRICS m{};
    return SUCCEEDED(layout->GetLineMetrics(lines.data(), UINT32(lines.size()), &count)) && count && SUCCEEDED(layout->GetMetrics(&m)) ? m.top + lines[0].baseline : 0.0f;
}
// Explicit owners distinguish slots drawn through a shared helper, such as the clock digits.
inline void DrawLayout(ID2D1RenderTarget* rt, D2D1_POINT_2F at, IDWriteTextLayout* layout, ID2D1Brush* brush, D2D1_DRAW_TEXT_OPTIONS options = D2D1_DRAW_TEXT_OPTIONS_NONE,
                       LineId line = std::source_location::current()) {
    if (!layout || !brush) return;
    D2D1_MATRIX_3X2_F m;
    rt->GetTransform(&m);
    if (g_resting && m._12 == 0.0f && m._21 == 0.0f && m._22 > 0.0f) {
        const D2D1_MATRIX_3X2_F was = m;
        m._11 = CleanScale(m._11), m._22 = CleanScale(m._22);
        m._31 += at.x * (was._11 - m._11), m._32 += at.y * (was._22 - m._22);   // it begins at the same spot
        rt->SetTransform(m);
        const auto back = wil::scope_exit([&] { rt->SetTransform(was); });
        const float baseline = BaselineOf(layout), y = (at.y + baseline) * m._22 + m._32, aside = g_resting->Aside(line, g_resting->way(y));
        at.y += aside / m._22;
        if (g_resting->alerts.DrawZoomed(rt, was, at, baseline, layout, brush, options)) return;
        if (std::fabs(y + aside - std::round(y + aside)) > 0.002f) options = options | D2D1_DRAW_TEXT_OPTIONS_NO_SNAP;
        return rt->DrawTextLayout(at, layout, brush, options);
    }
    rt->DrawTextLayout(at, layout, brush, options);
}

// `layout`: what Get gave for them, if anything.
inline void Draw(ID2D1RenderTarget* rt, IDWriteTextLayout* layout, std::wstring_view s, IDWriteTextFormat* f, D2D1_RECT_F r,
                 ID2D1Brush* brush, D2D1_DRAW_TEXT_OPTIONS options, LineId line) {
    if (!rt || s.empty() || !f || !brush) return;
    if (layout) {
        DrawLayout(rt, D2D1::Point2F(r.left, r.top), layout, brush, options, line);
    } else {
        rt->DrawTextW(s.data(), UINT32(s.size()), f, r, brush, options);
    }
}
}
