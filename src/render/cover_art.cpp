// The cover, the app's icon on it, and the colors the island takes from it.
class CoverArt {
   public:
    CoverArt(Canvas& canvas, BitmapDrawing& images) : canvas_(canvas), images_(images) {}

    void StepAccent(const AppState& state) {
        // From the cover (contrast-corrected when it was decoded), or a neutral cyan with nothing playing.
        const auto [targetAccent, targetAccent2] = state.media->art ? state.media->art->colors : CoverColors{};

        // They ease over to the new cover's. The first ones don't fade in from the default.
        if (!accentKnown_) {
            currentAccent_ = targetAccent;
            currentAccent2_ = targetAccent2;
            accentKnown_ = true;
        } else {
            const float k = 1.0f - static_cast<float>(std::exp(-g_frame.dt / 0.18));
            currentAccent_ = Canvas::WithAlpha(IslandUI::Mix(currentAccent_, targetAccent, k), 1.0f);
            currentAccent2_ = Canvas::WithAlpha(IslandUI::Mix(currentAccent2_, targetAccent2, k), 1.0f);

            // The fade only moves when a frame is drawn, so keep drawing until the colors arrive.
            auto apart = [](const D2D1_COLOR_F& a, const D2D1_COLOR_F& b) {
                return std::fabs(a.r - b.r) + std::fabs(a.g - b.g) + std::fabs(a.b - b.b) > 0.006f;
            };
            if (apart(currentAccent_, targetAccent) || apart(currentAccent2_, targetAccent2)) {
                KeepAnimating();
            } else {
                currentAccent_ = Canvas::WithAlpha(targetAccent, 1.0f);
                currentAccent2_ = Canvas::WithAlpha(targetAccent2, 1.0f);
            }
        }
    }

    // Album art
    //
    // A new cover fades in on top of the old one and grows from 90% size (CoverStack says which are up). The app's icon
    // stands in for a missing cover.
    struct CoverImage {
        struct Copy {
            ComPtr<ID2D1Bitmap> bitmap;
            ComPtr<ID2D1BitmapBrush> brush;
            float side = 0.0f;   // the short one
        };
        std::vector<Copy> copies;   // each half the size of the one before: drawing far below its size makes a picture flicker
        bool seeThrough = false;    // an icon sent as the cover, as private browser windows do

        // The smallest that has a pixel for each one on screen.
        const Copy* For(float side) const {
            const Copy* best = nullptr;
            for (const Copy& copy : copies) if (!best || copy.side >= side) best = &copy;
            return best;
        }
    };

    void EnsureCoverImage(const PixelsRef& art) {
        CoverImage& image = coverImages_[art->generation];
        if (!image.copies.empty()) return;
        for (size_t i = 3; i < art->bgra.size() && !image.seeThrough; i += 4) image.seeThrough = art->bgra[i] < 250;
        constexpr UINT kSmallest = 24;
        BitmapPixels half;
        for (const BitmapPixels* p = &*art;; p = &half) {
            CoverImage::Copy copy{.side = static_cast<float>(std::min(p->width, p->height))};
            const D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
            canvas_.target_->CreateBitmap(D2D1::SizeU(p->width, p->height), p->bgra.data(), p->width * 4, &props, &copy.bitmap);
            if (!copy.bitmap) return;
            canvas_.target_->CreateBitmapBrush(copy.bitmap.Get(), D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP,
                                                                                       D2D1_BITMAP_INTERPOLATION_MODE_LINEAR), &copy.brush);
            if (!copy.brush) return;
            image.copies.push_back(std::move(copy));
            if (std::min(p->width, p->height) < kSmallest * 2) return;
            half = Halved(*p);
        }
    }

    void DrawAlbumArt(const Media::State& media, D2D1_RECT_F rect, double now, float radius) {
        if (rect.right - rect.left < 1.0f || rect.bottom - rect.top < 1.0f) return;
        if (media.art) EnsureCoverImage(media.art);
        if (covers_.Show(media.art ? media.art->generation : 0, now)) KeepAnimating();
        ComPtr<ID2D1Geometry> mask = canvas_.GetShapeGeometry(rect, radius);
        const D2D1_POINT_2F mid = D2D1::Point2F((rect.left + rect.right) * 0.5f, (rect.top + rect.bottom) * 0.5f);
        D2D1_MATRIX_3X2_F old;
        canvas_.target_->GetTransform(&old);
        for (const CoverStack::Layer& layer : covers_.Layers()) {
            const float el = MotionSince(layer.at, now);
            const bool arriving = el < static_cast<float>(CoverStack::kArriveSec);
            const float alpha = arriving ? FadeIn(el, Fades::kCover) : 1.0f;
            const float zoom = arriving ? 0.90f + 0.10f * SpringCurve(std::max(el, 0.0f), Springs::kArrive) : 1.0f;
            if (alpha <= 0.0f) continue;
            canvas_.target_->SetTransform(D2D1::Matrix3x2F::Scale(zoom, zoom, mid) * old);
            auto fill = [&](ID2D1Brush* brush) {
                if (mask) canvas_.target_->FillGeometry(mask.Get(), brush);
                else canvas_.target_->FillRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), brush);
            };
            if (layer.id == 0) {
                DrawCoverPlaceholder(media, rect, alpha, fill);
            } else if (const auto it = coverImages_.find(layer.id); it != coverImages_.end() && !it->second.copies.empty()) {
                const float onScreen = std::hypot(old._11, old._12) * std::min(rect.right - rect.left, rect.bottom - rect.top);
                const CoverImage::Copy& copy = *it->second.For(onScreen);
                ID2D1BitmapBrush* brush = copy.brush.Get();
                const D2D1_RECT_F src = BitmapDrawing::CoverSourceRect(copy.bitmap.Get(), rect);
                const float sx = (rect.right - rect.left) / std::max(1.0f, src.right - src.left);
                const float sy = (rect.bottom - rect.top) / std::max(1.0f, src.bottom - src.top);
                brush->SetTransform(D2D1::Matrix3x2F::Scale(sx, sy) *
                                    D2D1::Matrix3x2F::Translation(rect.left - src.left * sx, rect.top - src.top * sy));
                if (it->second.seeThrough) FillCoverBacking(alpha, fill);
                brush->SetOpacity(alpha);
                fill(brush);
            }
        }
        canvas_.target_->SetTransform(old);
        std::erase_if(coverImages_, [&](const auto& image) {
            return !std::ranges::contains(covers_.Layers(), image.first, &CoverStack::Layer::id);
        });
    }

    // A solid, tinted square behind an icon that stands in for a cover: it hides the cover before it.
    template <typename Fill>
    void FillCoverBacking(float alpha, Fill&& fill) {
        if (ID2D1SolidColorBrush* black = canvas_.AcquireBrush(IslandUI::Black(alpha))) fill(black);
        if (ID2D1SolidColorBrush* accent = canvas_.AcquireBrush(Canvas::WithAlpha(currentAccent_, 0.24f * alpha))) fill(accent);
    }

    template <typename Fill>
    void DrawCoverPlaceholder(const Media::State& media, D2D1_RECT_F rect, float alpha, Fill&& fill) {
        FillCoverBacking(alpha, fill);
        if (media.sourceIcon) {
            // The icon's visible part fills about 56% of the cover, at any size, so it reads in the compact pill too.
            const float half = std::min(rect.right - rect.left, rect.bottom - rect.top) * 0.28f;
            const float x = (rect.left + rect.right) * 0.5f, y = (rect.top + rect.bottom) * 0.5f;
            images_.DrawBitmapPixels(*media.sourceIcon, D2D1::RectF(x - half, y - half, x + half, y + half), sourceIcon_, 0.95f * alpha, true);
        } else if (ID2D1SolidColorBrush* white = canvas_.AcquireBrush(IslandUI::White(0.96f * alpha))) {
            const std::wstring badge = media.sourceBadge.empty() ? std::wstring(L"\u25b6") : media.sourceBadge;
            const float width = rect.right - rect.left, height = rect.bottom - rect.top;
            ComPtr<IDWriteTextLayout> layout;
            if (FAILED(canvas_.dwriteFactory_->CreateTextLayout(badge.c_str(), static_cast<UINT32>(badge.size()), canvas_.textFormat_.Get(), width, height, &layout))) return;
            layout->SetFontSize(std::min(width, height) * 0.45f, {0, static_cast<UINT32>(badge.size())});
            layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            TextCache::DrawLayout(canvas_.target_.Get(), D2D1::Point2F(rect.left, rect.top), layout.Get(), white, D2D1_DRAW_TEXT_OPTIONS_NONE, this);
        }
    }

    // The playing app's icon, round, drawn over the cover, or its letter on a disc. When the source changes, the old
    // icon shrinks away as the new one springs up.
    struct BadgeImage {
        PixelsRef pixels;
        std::wstring letter;
        CachedBitmap onGpu;
    };
    void DrawSourceBadge(const Media::State& media, D2D1_POINT_2F c, float radius, float alpha, double now) {
        const bool lettered = !media.sourceIcon && !media.sourceBadge.empty();
        const uint64_t id = media.sourceIcon ? media.sourceIcon->generation : lettered ? (1ull << 63) | media.sourceBadge[0] : 0;
        if (!badgeSeen_.Here(0.5)) badges_.Clear();   // it was off screen: no change to show
        if (id != 0) {
            BadgeImage& image = badgeImages_[id];
            image.pixels = media.sourceIcon;
            image.letter = media.sourceBadge;
        }
        if (badges_.Show(id, now)) KeepAnimating();
        alpha *= artBadgeAlpha_;
        const std::vector<CoverStack::Layer>& layers = badges_.Layers();
        for (size_t i = 0; i < layers.size() && alpha >= 0.01f; ++i) {
            const auto it = badgeImages_.find(layers[i].id);
            if (it == badgeImages_.end()) continue;
            const float in = MotionSince(layers[i].at, now);
            const float out = i + 1 < layers.size() ? FadeIn(MotionSince(layers[i + 1].at, now), Fades::kOut) : 0.0f;
            const float a = alpha * FadeIn(in, Fades::kIn) * (1.0f - out);
            const float r = radius * (0.5f + 0.5f * SpringCurve(in, Springs::kCover)) * (1.0f - 0.45f * out);
            if (a >= 0.01f) DrawBadge(it->second, c, r, a);
        }
        std::erase_if(badgeImages_, [&](const auto& image) {
            return !std::ranges::contains(layers, image.first, &CoverStack::Layer::id);
        });
    }
    void DrawBadge(BadgeImage& image, D2D1_POINT_2F c, float radius, float alpha) {
        if (image.pixels) {
            images_.DrawCircularBitmapPixels(*image.pixels, c, radius, image.onGpu, 0.98f * alpha);
            return;
        }
        canvas_.FillCircle(c, radius, IslandUI::Black(0.72f * alpha));
        IslandUI::Text(canvas_.Kit(), image.letter, 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(c.x - 13.0f, c.y - 13.0f, c.x + 13.0f, c.y + 13.0f),
                       IslandUI::White(0.92f * alpha), DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    CoverColors Colors() const { return {currentAccent_, currentAccent2_}; }
    CoverStack badges_;                                       // the app's icon on the cover changes the same way
    std::unordered_map<uint64_t, BadgeImage> badgeImages_;
    Presence badgeSeen_;
    CoverStack covers_;
    std::unordered_map<uint64_t, CoverImage> coverImages_;   // by generation
    CachedBitmap sourceIcon_;
    // On their way from the last cover's to this one's (StepAccent).
    D2D1_COLOR_F currentAccent_ = CoverColors{}.accent;
    D2D1_COLOR_F currentAccent2_ = CoverColors{}.accent2;
    bool         accentKnown_ = false;
    static constexpr float kArtPausedScale = 0.86f;
    // 1 playing and kArtPausedScale paused. Stepped once a frame, and shared by the pill, the morph, and the player.
    Animated artPause_{1.0f};
    // How dark the paused cover is drawn: stronger on the small cover (morph 0) than in the player (morph 1).
    static float PausedArtDim(float scale, float morph) {
        const float paused = std::clamp((1.0f - scale) / (1.0f - kArtPausedScale), 0.0f, 1.0f);
        return paused * (0.45f + (0.32f - 0.45f) * morph);
    }
    Animated     artBadgeAlpha_ = 1.0f; // on the expanded cover
    Canvas& canvas_;
    BitmapDrawing& images_;
};
