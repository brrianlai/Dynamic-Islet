// A play arrow that turns into the two bars of pause: it splits down its middle, and each half becomes a bar.
namespace Tools {

class PlayPauseGlyph {
   public:
	explicit PlayPauseGlyph(RenderCore& core) : core_(core) {}

	// `pause`: 0 play .. 1 pause. With animations off, one fades into the other.
	void Draw(D2D1_POINT_2F c, float size, float pause, const D2D1_COLOR_F& ink) {
		if (!play_ || !pause_) Build();
		if (pause <= 0.001f) return Fill(play_.Get(), c, size, ink, 1.0f);
		if (pause >= 0.999f) return Fill(pause_.Get(), c, size, ink, 1.0f);
		if (!ReduceMotion()) return Fill(Between(pause).Get(), c, size, ink, 1.0f);
		Fill(play_.Get(), c, size, ink, 1.0f - pause);
		Fill(pause_.Get(), c, size, ink, pause);
	}

   private:
	// Both glyphs are the same above and below their middle. So a half is from where to where it goes, and how far it reaches
	// up and down at each of its places, closer together toward its ends.
	static constexpr int kPlaces = 24;
	struct Half {
		float left = 0.0f, right = 0.0f;
		std::array<float, kPlaces + 1> reach{};
		float At(int i) const { return std::lerp(left, right, 0.5f - 0.5f * std::cos(std::numbers::pi_v<float> * static_cast<float>(i) / kPlaces)); }
	};

	void Build() {
		play_ = core_.glyphs_.BuildSvgGlyph(SharedGlyphs::kPlay, SharedGlyphs::kPlayPauseScale, 1.3f);
		pause_ = core_.glyphs_.BuildSvgGlyph(SharedGlyphs::kPause, SharedGlyphs::kPlayPauseScale, 0.0f);
		D2D1_RECT_F arrow{}, bars{};
		if (!play_ || !pause_ || FAILED(play_->GetBounds(nullptr, &arrow)) || FAILED(pause_->GetBounds(nullptr, &bars))) return;
		const float middle = 0.5f * (arrow.left + arrow.right);
		const float gap = -Edge(pause_.Get(), {0.5f * bars.left, 0.0f}, {0.0f, 0.0f}).x;   // from the middle to a bar
		from_ = {Measure(play_.Get(), arrow.left, middle), Measure(play_.Get(), middle, arrow.right)};
		to_ = {Measure(pause_.Get(), bars.left, -gap), Measure(pause_.Get(), gap, bars.right)};
	}
	// Between a point inside of the shape and one outside.
	static D2D1_POINT_2F Edge(ID2D1Geometry* shape, D2D1_POINT_2F in, D2D1_POINT_2F out) {
		for (int i = 0; i < 14; ++i) {
			const D2D1_POINT_2F half{0.5f * (in.x + out.x), 0.5f * (in.y + out.y)};
			BOOL inside = FALSE;
			shape->FillContainsPoint(half, D2D1::IdentityMatrix(), &inside);
			(inside ? in : out) = half;
		}
		return in;
	}
	static Half Measure(ID2D1Geometry* shape, float left, float right) {
		constexpr float kInside = 0.01f, kFar = 20.0f;
		Half half{left, right};
		for (int i = 0; i <= kPlaces; ++i) {
			const float x = std::clamp(half.At(i), left + kInside, right - kInside);
			half.reach[static_cast<size_t>(i)] = Edge(shape, {x, 0.0f}, {x, kFar}).y;
		}
		return half;
	}
	ComPtr<ID2D1PathGeometry> Between(float t) const {
		ComPtr<ID2D1PathGeometry> path;
		ComPtr<ID2D1GeometrySink> sink;
		if (!core_.d2dFactory_ || FAILED(core_.d2dFactory_->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return nullptr;
		sink->SetFillMode(D2D1_FILL_MODE_WINDING);
		for (size_t side = 0; side < from_.size(); ++side) {
			Half half{std::lerp(from_[side].left, to_[side].left, t), std::lerp(from_[side].right, to_[side].right, t)};
			for (size_t i = 0; i < half.reach.size(); ++i) half.reach[i] = std::lerp(from_[side].reach[i], to_[side].reach[i], t);
			sink->BeginFigure({half.At(0), -half.reach[0]}, D2D1_FIGURE_BEGIN_FILLED);
			for (int i = 1; i <= kPlaces; ++i) sink->AddLine({half.At(i), -half.reach[static_cast<size_t>(i)]});
			for (int i = kPlaces; i >= 0; --i) sink->AddLine({half.At(i), half.reach[static_cast<size_t>(i)]});
			sink->EndFigure(D2D1_FIGURE_END_CLOSED);
		}
		return SUCCEEDED(sink->Close()) ? path : nullptr;
	}
	void Fill(ID2D1Geometry* shape, D2D1_POINT_2F c, float size, const D2D1_COLOR_F& ink, float alpha) { core_.glyphs_.FillTransportGlyph(shape, c, size, ink.a * alpha, {ink.r, ink.g, ink.b, 1.0f}); }

	RenderCore& core_;
	ComPtr<ID2D1PathGeometry> play_, pause_;
	std::array<Half, 2> from_, to_;   // the arrow's halves, and the bars
};

}
