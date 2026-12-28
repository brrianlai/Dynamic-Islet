// Pixels on the GPU, and which ones they are.
struct CachedBitmap {
    ComPtr<ID2D1Bitmap> bitmap;
    uint64_t generation = 0;
};

// Bitmap uploads, cropping, and drawing shared by views.
class BitmapDrawing {
   public:
    explicit BitmapDrawing(Canvas& canvas) : canvas_(canvas) {}

    // A centered crop that fills dst without changing the image's aspect ratio.
    static D2D1_RECT_F CoverSourceRect(ID2D1Bitmap* bitmap, const D2D1_RECT_F& dst) {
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

    void DrawBitmapPixels(const BitmapPixels& pixels, D2D1_RECT_F rect,
                          CachedBitmap& cache,
                          float opacity = 1.0f, bool trimMargins = false) {
        if (pixels.bgra.empty()) {
            return;
        }

        EnsureBitmap(pixels, cache);
        if (!cache.bitmap) return;
        if (!trimMargins) {
            canvas_.target_->DrawBitmap(cache.bitmap.Get(), rect, opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            return;
        }
        // The square around the icon's visible pixels, so the icon, not its transparent margin, fills `rect`.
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
        canvas_.target_->DrawBitmap(cache.bitmap.Get(), rect, opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &trimSrc_);
    }
    // Fills a rounded-rect badge, with a small inset.
    void DrawRoundedBitmapPixels(const BitmapPixels& pixels, D2D1_RECT_F badge,
                                 float cornerRadius,
                                 CachedBitmap& cache,
                                 float opacity = 1.0f) {
        if (pixels.bgra.empty()) return;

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
            DrawBitmapPixels(pixels, iconRect, cache, opacity);
            canvas_.target_->PopLayer();
        } else {
            DrawBitmapPixels(pixels, iconRect, cache, opacity);
        }
    }

    void DrawCircularBitmapPixels(const BitmapPixels& pixels, D2D1_POINT_2F center, float radius,
                                  CachedBitmap& cache,
                                  float opacity = 1.0f) {
        if (pixels.bgra.empty()) {
            return;
        }

        EnsureBitmap(pixels, cache);
        if (!cache.bitmap) return;
        const D2D1_SIZE_F size = cache.bitmap->GetSize();
        const D2D1_MATRIX_3X2_F place =
            D2D1::Matrix3x2F::Scale(2.0f * radius / std::max(1.0f, size.width), 2.0f * radius / std::max(1.0f, size.height)) *
            D2D1::Matrix3x2F::Translation(center.x - radius, center.y - radius);
        ComPtr<ID2D1BitmapBrush> brush;
        canvas_.target_->CreateBitmapBrush(cache.bitmap.Get(),
                                   D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP,
                                                               D2D1_BITMAP_INTERPOLATION_MODE_LINEAR),
                                   D2D1::BrushProperties(opacity, place), &brush);
        if (brush) canvas_.target_->FillEllipse(D2D1::Ellipse(center, radius, radius), brush.Get());
    }

   private:
    // Uploads `pixels` to the GPU unless `cache` holds them already.
    void EnsureBitmap(const BitmapPixels& pixels, CachedBitmap& cache) {
        if (cache.generation != pixels.generation || !cache.bitmap) {
            D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
            canvas_.target_->CreateBitmap(D2D1::SizeU(pixels.width, pixels.height),
                                  pixels.bgra.data(), pixels.width * 4,
                                  &props, &cache.bitmap);
            cache.generation = pixels.generation;
        }
    }

    Canvas& canvas_;
    std::optional<uint64_t> trimGeneration_;
    D2D1_RECT_F trimSrc_{};
};
