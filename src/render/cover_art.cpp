// The cover, the app's icon on it, and the colours the island takes from it.
class CoverArt {
   public:
    explicit CoverArt(Canvas& canvas) : canvas_(canvas) {}

    void StepAccent(const AppState& state) {
        // The accent follows the album art (already contrast-corrected when the
        // art was decoded), and falls back to a neutral cyan with nothing playing.
        const auto [targetAccent, targetAccent2] = state.media->art ? state.media->art->colours : CoverColours{};

        // The accent eases toward the target exponentially (~125 ms half-life).
        // The first frame snaps, so startup doesn't fade
        // in from the default color.
        if (!accentKnown_) {
            currentAccent_ = targetAccent;
            currentAccent2_ = targetAccent2;
            accentKnown_ = true;
        } else {
            // k = 1 - exp(-dt / tau), tau = 0.18 s: 95% of the way in ~0.55 s
            const float k = 1.0f - static_cast<float>(std::exp(-g_frame.dt / 0.18));
            currentAccent_.r += (targetAccent.r - currentAccent_.r) * k;
            currentAccent_.g += (targetAccent.g - currentAccent_.g) * k;
            currentAccent_.b += (targetAccent.b - currentAccent_.b) * k;
            currentAccent_.a = 1.0f;
            currentAccent2_.r += (targetAccent2.r - currentAccent2_.r) * k;
            currentAccent2_.g += (targetAccent2.g - currentAccent2_.g) * k;
            currentAccent2_.b += (targetAccent2.b - currentAccent2_.b) * k;
            currentAccent2_.a = 1.0f;

            // The fade only moves when a frame is drawn, and the island stops
            // drawing once nothing else changes. Without this, a cover that
            // arrived while the island was otherwise still left the colours
            // stuck partway (skipping tracks redraws enough to hide it). Keep
            // drawing until the colours arrive, then land on them exactly.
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

    static D2D1_RECT_F ComputeCoverSourceRect(ID2D1Bitmap* bitmap, const D2D1_RECT_F& dst) {
        const D2D1_SIZE_F srcSize = bitmap->GetSize();
        const float dstW = dst.right - dst.left;
        const float dstH = dst.bottom - dst.top;
        if (srcSize.width <= 0.0f || srcSize.height <= 0.0f || dstW <= 0.0f || dstH <= 0.0f) {
            return D2D1::RectF(0.0f, 0.0f, srcSize.width, srcSize.height);
        }
        const float srcAspect = srcSize.width / srcSize.height;
        const float dstAspect = dstW / dstH;
        if (srcAspect > dstAspect) {
            const float cropW = srcSize.height * dstAspect;
            const float x = (srcSize.width - cropW) * 0.5f;
            return D2D1::RectF(x, 0.0f, x + cropW, srcSize.height);
        }
        const float cropH = srcSize.width / dstAspect;
        const float y = (srcSize.height - cropH) * 0.5f;
        return D2D1::RectF(0.0f, y, srcSize.width, y + cropH);
    }

    // Album art
    //
    // A new cover fades in on top of the old one and settles from 90% size on a soft spring (CoverStack says
    // which are up). The app's icon stands in for a missing cover and arrives the same way.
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
            const float alpha = arriving ? SmoothStep01(el / 0.32f) : 1.0f;
            const float zoom = arriving ? 0.90f + 0.10f * SpringCurve(std::max(el, 0.0f), 0.5f, 0.78f) : 1.0f;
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
                const D2D1_RECT_F src = ComputeCoverSourceRect(copy.bitmap.Get(), rect);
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
            return std::none_of(covers_.Layers().begin(), covers_.Layers().end(),
                                [&](const CoverStack::Layer& layer) { return layer.id == image.first; });
        });
    }

    // A tinted square over black, behind an icon that stands in for a cover: it hides the cover before it.
    template <typename Fill>
    void FillCoverBacking(float alpha, Fill&& fill) {
        if (ID2D1SolidColorBrush* black = canvas_.AcquireBrush(IslandUI::Black(alpha))) fill(black);
        if (ID2D1SolidColorBrush* accent = canvas_.AcquireBrush(Canvas::WithAlpha(currentAccent_, 0.24f * alpha))) fill(accent);
    }

    // A song without a cover gets the app's icon.
    template <typename Fill>
    void DrawCoverPlaceholder(const Media::State& media, D2D1_RECT_F rect, float alpha, Fill&& fill) {
        FillCoverBacking(alpha, fill);
        if (media.sourceIcon) {
            // The icon's visible part (store icons carry wide transparent margins)
            // fills about 56% of the cover, at any size, so it reads in the compact pill too.
            const float half = std::min(rect.right - rect.left, rect.bottom - rect.top) * 0.28f;
            const float x = (rect.left + rect.right) * 0.5f, y = (rect.top + rect.bottom) * 0.5f;
            DrawBitmapPixels(*media.sourceIcon, D2D1::RectF(x - half, y - half, x + half, y + half), mediaSourceIconBitmap_,
                             mediaSourceIconGeneration_, 0.95f * alpha, true);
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

    // The playing app's icon, round, drawn over the cover. An app without one gets its letter on a disc. When the
    // source changes, the old icon shrinks away as the new one springs up in its place.
    struct BadgeImage {
        PixelsRef pixels;
        std::wstring letter;
        ComPtr<ID2D1Bitmap> bitmap;
        uint64_t generation = 0;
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
            const float out = i + 1 < layers.size() ? SmoothStep01(MotionSince(layers[i + 1].at, now) / 0.18f) : 0.0f;
            const float a = alpha * SmoothStep01(in / 0.20f) * (1.0f - out);
            const float r = radius * (0.5f + 0.5f * SpringCurve(in, 0.42f, 0.68f)) * (1.0f - 0.45f * out);
            if (a >= 0.01f) DrawBadge(it->second, c, r, a);
        }
        std::erase_if(badgeImages_, [&](const auto& image) {
            return std::none_of(layers.begin(), layers.end(), [&](const CoverStack::Layer& layer) { return layer.id == image.first; });
        });
    }
    void DrawBadge(BadgeImage& image, D2D1_POINT_2F c, float radius, float alpha) {
        if (image.pixels) {
            DrawCircularBitmapPixels(*image.pixels, c, radius, image.bitmap, image.generation, 0.98f * alpha);
            return;
        }
        canvas_.FillCircle(c, radius, IslandUI::Black(0.72f * alpha));
        IslandUI::Text(canvas_.Kit(), image.letter, 12, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(c.x - 13.0f, c.y - 13.0f, c.x + 13.0f, c.y + 13.0f),
                       IslandUI::White(0.92f * alpha), DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    // Uploads `pixels` to the GPU unless `cache` holds them already.
    void EnsureBitmap(const BitmapPixels& pixels, ComPtr<ID2D1Bitmap>& cache, uint64_t& cachedGeneration) {
        if (cachedGeneration != pixels.generation || !cache) {
            D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
            canvas_.target_->CreateBitmap(D2D1::SizeU(pixels.width, pixels.height),
                                  pixels.bgra.data(), pixels.width * 4,
                                  &props, &cache);
            cachedGeneration = pixels.generation;
        }
    }

    void DrawBitmapPixels(const BitmapPixels& pixels, D2D1_RECT_F rect,
                          ComPtr<ID2D1Bitmap>& cache, uint64_t& cachedGeneration,
                          float opacity = 1.0f, bool trimMargins = false) {
        if (pixels.bgra.empty()) {
            return;
        }

        EnsureBitmap(pixels, cache, cachedGeneration);
        if (!cache) return;
        if (!trimMargins) {
            canvas_.target_->DrawBitmap(cache.Get(), rect, opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            return;
        }
        // The square around the icon's visible pixels (cached per icon), so the
        // icon, not its transparent margin, fills `rect`.
        if (trimGeneration_ != pixels.generation) {
            trimGeneration_ = pixels.generation;
            UINT x0 = pixels.width, y0 = pixels.height, x1 = 0, y1 = 0;
            for (UINT y = 0; y < pixels.height; ++y)
                for (UINT x = 0; x < pixels.width; ++x)
                    if (pixels.bgra[(size_t(y) * pixels.width + x) * 4 + 3] > 12) {
                        x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x + 1); y1 = std::max(y1, y + 1);
                    }
            if (x1 <= x0 || y1 <= y0) {
                trimSrc_ = D2D1::RectF(0, 0, float(pixels.width), float(pixels.height));
            } else {
                const float cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f, h = std::max(x1 - x0, y1 - y0) * 0.5f;
                trimSrc_ = D2D1::RectF(cx - h, cy - h, cx + h, cy + h);
            }
        }
        canvas_.target_->DrawBitmap(cache.Get(), rect, opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &trimSrc_);
    }
    uint64_t trimGeneration_ = ~0ull;
    D2D1_RECT_F trimSrc_{};

    // Draws a bitmap filling a rounded-rect badge, with a small inset.
    void DrawRoundedBitmapPixels(const BitmapPixels& pixels, D2D1_RECT_F badge,
                                 float cornerRadius,
                                 ComPtr<ID2D1Bitmap>& cache, uint64_t& cachedGeneration,
                                 float opacity = 1.0f) {
        if (pixels.bgra.empty()) return;

        // 2px inset so the icon has clean edges inside the badge.
        const float pad = 2.0f;
        D2D1_RECT_F iconRect = D2D1::RectF(badge.left + pad, badge.top + pad,
                                           badge.right - pad, badge.bottom - pad);
        const float innerR = std::max(0.0f, cornerRadius - pad);

        auto mask = canvas_.GetShapeGeometry(iconRect, innerR);
        ID2D1Layer* layer = canvas_.AcquireLayer();

        if (mask && layer) {
            canvas_.target_->PushLayer(
                D2D1::LayerParameters(iconRect, mask.Get(), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE),
                layer);
            DrawBitmapPixels(pixels, iconRect, cache, cachedGeneration, opacity);
            canvas_.target_->PopLayer();
        } else {
            DrawBitmapPixels(pixels, iconRect, cache, cachedGeneration, opacity);
        }
    }

    void DrawCircularBitmapPixels(const BitmapPixels& pixels, D2D1_POINT_2F center, float radius,
                                  ComPtr<ID2D1Bitmap>& cache, uint64_t& cachedGeneration,
                                  float opacity = 1.0f) {
        if (pixels.bgra.empty()) {
            return;
        }

        EnsureBitmap(pixels, cache, cachedGeneration);
        if (!cache) return;
        const D2D1_SIZE_F size = cache->GetSize();
        const D2D1_MATRIX_3X2_F place =
            D2D1::Matrix3x2F::Scale(2.0f * radius / std::max(1.0f, size.width), 2.0f * radius / std::max(1.0f, size.height)) *
            D2D1::Matrix3x2F::Translation(center.x - radius, center.y - radius);
        ComPtr<ID2D1BitmapBrush> brush;
        canvas_.target_->CreateBitmapBrush(cache.Get(),
                                   D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP,
                                                               D2D1_BITMAP_INTERPOLATION_MODE_LINEAR),
                                   D2D1::BrushProperties(opacity, place), &brush);
        if (brush) canvas_.target_->FillEllipse(D2D1::Ellipse(center, radius, radius), brush.Get());
    }

    CoverColours Colours() const { return {currentAccent_, currentAccent2_}; }
    CoverStack badges_;                                       // the app's icon on the cover changes the same way
    std::unordered_map<uint64_t, BadgeImage> badgeImages_;
    Presence badgeSeen_;
    CoverStack covers_;
    std::unordered_map<uint64_t, CoverImage> coverImages_;   // the covers in covers_, by generation
    ComPtr<ID2D1Bitmap> mediaSourceIconBitmap_;
    uint64_t mediaSourceIconGeneration_ = 0;
    // The accent colours, on their way from the last cover's to this one's (StepAccent).
    D2D1_COLOR_F currentAccent_ = D2D1::ColorF(0x4cc9f0);
    D2D1_COLOR_F currentAccent2_ = D2D1::ColorF(0x9b8cff);
    bool         accentKnown_ = false;
    static constexpr float kArtPausedScale = 0.86f;
    // Cover scale, 1 playing and kArtPausedScale paused. Stepped once a frame by the shared art pass, and read by
    // the collapsed pill, the expand morph and the expanded card, so all three agree.
    Animated artPause_{1.0f};
    // How dark the paused cover is drawn: stronger on the small collapsed cover (morph 0) than in the card (morph 1).
    static float PausedArtDim(float scale, float morph) {
        const float paused = Clamp((1.0f - scale) / (1.0f - kArtPausedScale), 0.0f, 1.0f);
        return paused * (0.45f + (0.32f - 0.45f) * morph);
    }
    Animated     artBadgeAlpha_ = 1.0f; // source badge opacity on the expanded art
    Canvas& canvas_;
};
