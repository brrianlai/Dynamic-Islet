// Text layout cache
//
// DrawText shapes its string from scratch on every call, and most labels are the same every frame. Keyed by everything
// that affects the layout, including the format's properties, not its address: a rebuilt format can reuse an address.
namespace TextCache {
constexpr float kNoEnd = 4096.0f;   // a line that is measured has all the room it wants
struct Key {
	std::wstring text, family;
	float size = 0, w = 0, h = 0, spacing = 0;
	int weight = 0, style = 0, align = 0, para = 0, wrap = 0;
	bool tabular = false;   // every digit the same width, so changing numbers don't jitter
	bool operator==(const Key&) const = default;
};
struct KeyHash {
	size_t operator()(const Key& k) const noexcept {
		size_t h = std::hash<std::wstring>{}(k.text) ^ (std::hash<std::wstring>{}(k.family) << 1);
		auto mix = [&h](uint32_t v) { h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2); };
		mix(uint32_t(k.size * 64)); mix(uint32_t(k.w * 4)); mix(uint32_t(k.h * 4)); mix(uint32_t(k.spacing * 64));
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

// `spacing`: more room for each letter, half of it on either side.
inline IDWriteTextLayout* Get(IDWriteFactory* dw, std::wstring_view s, IDWriteTextFormat* f, float w, float h,
							  bool tabular = false, float spacing = 0.0f) {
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
	k.spacing = spacing;
	auto it = g_layouts.find(k);
	if (it == g_layouts.end()) {
		Entry e;
		if (FAILED(dw->CreateTextLayout(k.text.c_str(), UINT32(k.text.size()), f, std::max(w, 0.0f), std::max(h, 0.0f),
										&e.layout)) || !e.layout) {
			return nullptr;
		}
		if (Microsoft::WRL::ComPtr<IDWriteTextLayout1> spaced; spacing != 0.0f && SUCCEEDED(e.layout.As(&spaced))) {
			spaced->SetCharacterSpacing(0.5f * spacing, 0.5f * spacing, 0.0f, {0, UINT32(k.text.size())});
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

// Which line of text it is, from one frame to the next. A label goes by its words and font, so it is still the same one
// with more or less room, or drawn by another page. Others have an owner, or are the only one in their Row.
struct LineId {
	const void* owner = nullptr;
	size_t words = 0;
	LineId() = default;
	LineId(const void* owner) : owner(owner) {}
	LineId(std::wstring_view text, IDWriteTextFormat* font) : owner(font), words(std::hash<std::wstring_view>{}(text)) {}
	auto operator<=>(const LineId&) const = default;
};

class Resting {
   public:
	void BeginFrame(float dt) {
		++frame_;
		dt_ = dt;
		settling_ = false;
		moved_ = std::exchange(moves_, false);
		if ((frame_ & 127) == 0) std::erase_if(lines_, [this](const auto& line) { return frame_ - line.second.frame > 2; });
	}
	// In a list that can show the same words twice: which row is being drawn.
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
	// How much what is being drawn is scaled: `around` the words, which keep their own size, and the `words` themselves.
	struct Zoom { float around = 1.0f, words = 1.0f; } zoom;
	Microsoft::WRL::ComPtr<IDWriteRenderingParams> outlines;   // for words that change size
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
// While one of these is alive, what is drawn belongs to that row, wherever it moves.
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

// While one of these is alive, what is drawn is scaled by that much. Letters are fitted to whole pixels anew at every
// size, so they wobble if they are just scaled along. kKeep: words only move, at their own size, for a small zoom.
// kGrow: they do change size, on their way to or from the one they have at 1.
class Zoomed {
   public:
	enum class Words { kKeep, kGrow };
	Zoomed(float scale, Words words) : was_(g_resting ? g_resting->zoom : Resting::Zoom{}) {
		if (g_resting) (words == Words::kKeep ? g_resting->zoom.around : g_resting->zoom.words) *= scale;
	}
	~Zoomed() {
		if (g_resting) g_resting->zoom = was_;
	}
	Zoomed(const Zoomed&) = delete;

   private:
	Resting::Zoom was_;
};

// For kGrow, with words that rest at two scales: how large they are compared with the nearer one.
inline float FromNearest(float scale, float one, float other) { return scale / (std::fabs(scale - one) < std::fabs(scale - other) ? one : other); }

// Letters filled along their outlines, which aren't fitted to pixels. They are lighter and softer than the usual ones.
inline Microsoft::WRL::ComPtr<IDWriteRenderingParams> Outlines(IDWriteFactory* dw) {
	Microsoft::WRL::ComPtr<IDWriteRenderingParams> usual, outlines;
	if (SUCCEEDED(dw->CreateRenderingParams(&usual))) {
		dw->CreateCustomRenderingParams(usual->GetGamma(), usual->GetEnhancedContrast(), usual->GetClearTypeLevel(), usual->GetPixelGeometry(),
										DWRITE_RENDERING_MODE_OUTLINE, &outlines);
	}
	return outlines;
}

// From the top of the layout.
inline float BaselineOf(IDWriteTextLayout* layout) {
	std::array<DWRITE_LINE_METRICS, 24> lines;
	UINT32 count = 0;
	DWRITE_TEXT_METRICS m{};
	return SUCCEEDED(layout->GetLineMetrics(lines.data(), UINT32(lines.size()), &count)) && count && SUCCEEDED(layout->GetMetrics(&m)) ? m.top + lines[0].baseline : 0.0f;
}
// Draws the letters of a layout as they are, but as far apart as if they were `wide` times as wide. Really stretching
// them would also change the height they are fitted to.
struct SpacedLetters : winrt::implements<SpacedLetters, IDWriteTextRenderer, IDWritePixelSnapping> {
	SpacedLetters(ID2D1RenderTarget* rt, ID2D1Brush* brush, float wide) : rt_(rt), brush_(brush), wide_(wide) {}
	HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*, FLOAT x, FLOAT y, DWRITE_MEASURING_MODE mode, const DWRITE_GLYPH_RUN* run, const DWRITE_GLYPH_RUN_DESCRIPTION*, IUnknown*) noexcept override {
		std::vector<float> advances(run->glyphAdvances, run->glyphAdvances + run->glyphCount);
		for (float& advance : advances) advance *= wide_;
		DWRITE_GLYPH_RUN spaced = *run;
		spaced.glyphAdvances = advances.data();
		rt_->DrawGlyphRun({x * wide_, y}, &spaced, brush_, mode);
		return S_OK;
	}
	// The dots after words that were cut off.
	HRESULT STDMETHODCALLTYPE DrawInlineObject(void* context, FLOAT x, FLOAT y, IDWriteInlineObject* object, BOOL sideways, BOOL rtl, IUnknown* effect) noexcept override {
		return object->Draw(context, this, x, y, sideways, rtl, effect);
	}
	HRESULT STDMETHODCALLTYPE DrawUnderline(void*, FLOAT, FLOAT, const DWRITE_UNDERLINE*, IUnknown*) noexcept override { return S_OK; }
	HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*, FLOAT, FLOAT, const DWRITE_STRIKETHROUGH*, IUnknown*) noexcept override { return S_OK; }
	HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*, BOOL* disabled) noexcept override { return *disabled = TRUE, S_OK; }
	HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*, DWRITE_MATRIX* m) noexcept override { return rt_->GetTransform(reinterpret_cast<D2D1_MATRIX_3X2_F*>(m)), S_OK; }
	HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*, FLOAT* pixels) noexcept override { return *pixels = 1.0f, S_OK; }

   private:
	ID2D1RenderTarget* rt_;
	ID2D1Brush* brush_;
	float wide_;
};

// Words on their way from one size to another: outlines, and the usual letters again just before they get there. Those
// are fitted only once, for the scale they rest at, and only move closer together or further apart.
inline void DrawGrowing(ID2D1RenderTarget* rt, D2D1_POINT_2F at, float baseline, IDWriteTextLayout* layout, ID2D1Brush* brush, D2D1_DRAW_TEXT_OPTIONS options,
						float scale, float rest) {
	constexpr float kUsual = 0.010f, kOutlines = 0.032f;   // how far from their size they are all one or the other
	D2D1_MATRIX_3X2_F moving, resting;
	rt->GetTransform(&moving);
	const float wide = moving._11 / rest, most = std::max(std::fabs(1.0f - scale), std::fabs(1.0f - wide));   // two cuts drawn to one width are also stretched
	const float off = std::clamp((most - kUsual) / (kOutlines - kUsual), 0.0f, 1.0f), outlined = off * off * (3.0f - 2.0f * off);
	const auto back = wil::scope_exit([&] { rt->SetTransform(moving); });
	resting = moving;
	resting._11 = resting._22 = rest;
	resting._32 += (at.y + baseline) * (moving._22 - rest);
	const auto usual = [&] {
		const bool clips = (options & D2D1_DRAW_TEXT_OPTIONS_CLIP) != 0;   // DrawTextLayout does that itself
		if (clips) rt->PushAxisAlignedClip(D2D1::RectF(at.x, at.y, at.x + layout->GetMaxWidth(), at.y + layout->GetMaxHeight()), rt->GetAntialiasMode());
		rt->SetTransform(resting);
		layout->Draw(nullptr, winrt::make_self<SpacedLetters>(rt, brush, wide).get(), at.x, at.y);
		if (clips) rt->PopAxisAlignedClip();
	};
	Microsoft::WRL::ComPtr<ID2D1DeviceContext> on;
	if (outlined <= 0.0f || FAILED(rt->QueryInterface(IID_PPV_ARGS(&on)))) return usual();

	DWRITE_TEXT_METRICS size{};
	layout->GetMetrics(&size);
	const float left = at.x + size.left, top = at.y + size.top, spare = size.height;
	const D2D1_RECT_F bounds = D2D1::RectF(left - spare, top - spare, left + size.widthIncludingTrailingWhitespace + spare, top + size.height + spare);
	const auto layer = [&](float alpha) {
		rt->SetTransform(moving);
		on->PushLayer(D2D1::LayerParameters1(bounds, nullptr, D2D1_ANTIALIAS_MODE_ALIASED, D2D1::IdentityMatrix(), alpha), nullptr);
	};
	const auto outlines = [&] {
		Microsoft::WRL::ComPtr<IDWriteRenderingParams> before;
		rt->GetTextRenderingParams(&before);
		rt->SetTextRenderingParams(g_resting->outlines.Get());
		rt->SetTransform(moving);
		rt->DrawTextLayout(at, layout, brush, options);
		rt->SetTextRenderingParams(before.Get());
	};
	// Direct2D makes outlines bolder in a solid color than in a see-through one, so text would change at the end of a
	// fade. The color is always solid here, and the fade is the layer's.
	// Words that are cut off have a brush that fades out instead, and are never solid at their end.
	Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> solid;
	brush->QueryInterface(IID_PPV_ARGS(&solid));
	const D2D1_COLOR_F color = solid ? solid->GetColor() : D2D1_COLOR_F{0.0f, 0.0f, 0.0f, 1.0f};
	if (solid) solid->SetColor({color.r, color.g, color.b, 1.0f});
	const auto restore = wil::scope_exit([&] {
		if (solid) solid->SetColor(color);
	});
	const bool both = outlined < 1.0f, fades = both || color.a < 1.0f;
	if (fades) layer(color.a);
	if (both) {
		// Added up, or what is behind would show through halfway.
		const auto share = [&](float alpha, const auto& draw) {
			on->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_ADD);
			layer(alpha);
			on->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
			draw();
			on->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_ADD);
			on->PopLayer();
			on->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
		};
		share(outlined, outlines);
		share(1.0f - outlined, usual);
	} else {
		outlines();
	}
	if (fades) on->PopLayer();
}

inline void DrawLayout(ID2D1RenderTarget* rt, D2D1_POINT_2F at, IDWriteTextLayout* layout, ID2D1Brush* brush, D2D1_DRAW_TEXT_OPTIONS options = D2D1_DRAW_TEXT_OPTIONS_NONE,
					   LineId line = {}) {
	if (!layout || !brush) return;
	D2D1_MATRIX_3X2_F m;
	rt->GetTransform(&m);
	if (g_resting && m._12 == 0.0f && m._21 == 0.0f && m._22 > 0.0f) {
		const D2D1_MATRIX_3X2_F was = m;
		const auto back = wil::scope_exit([&] { rt->SetTransform(was); });
		const float baseline = BaselineOf(layout);
		const auto [around, words] = g_resting->zoom;
		if (around != 1.0f) {   // at their own size about their middle, which moves along
			DWRITE_TEXT_METRICS size{};
			layout->GetMetrics(&size);
			m._11 /= around, m._22 /= around;
			m._31 += (at.x + size.left + size.width * 0.5f) * (was._11 - m._11), m._32 += (at.y + baseline) * (was._22 - m._22);
		}
		const D2D1_MATRIX_3X2_F exact = m;
		m._11 = CleanScale(m._11), m._22 = CleanScale(m._22);
		m._31 += at.x * (exact._11 - m._11), m._32 += at.y * (exact._22 - m._22);   // it begins at the same spot
		rt->SetTransform(m);
		const float y = (at.y + baseline) * m._22 + m._32, aside = g_resting->Aside(line, g_resting->way(y));
		at.y += aside / m._22;
		if (std::fabs(y + aside - std::round(y + aside)) > 0.002f) options = options | D2D1_DRAW_TEXT_OPTIONS_NO_SNAP;
		if (words != 1.0f) return DrawGrowing(rt, at, baseline, layout, brush, options, words, CleanScale(exact._22 / words));
		return rt->DrawTextLayout(at, layout, brush, options);
	}
	rt->DrawTextLayout(at, layout, brush, options);
}

// `layout`: what Get gave for them, if anything.
inline void Draw(ID2D1RenderTarget* rt, IDWriteTextLayout* layout, std::wstring_view s, IDWriteTextFormat* f, D2D1_RECT_F r,
				 ID2D1Brush* brush, D2D1_DRAW_TEXT_OPTIONS options) {
	if (!rt || s.empty() || !f || !brush) return;
	if (layout) {
		DrawLayout(rt, D2D1::Point2F(r.left, r.top), layout, brush, options, LineId(s, f));
	} else {
		rt->DrawTextW(s.data(), UINT32(s.size()), f, r, brush, options);
	}
}
}
