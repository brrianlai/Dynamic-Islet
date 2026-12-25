// Island shadow
//
// The shadow is a small pre-computed sprite rather than a per-frame blur effect:
// the gaussian-blurred silhouette of a rounded square, computed per pixel from
// its signed distance (erfc), so it has no edges or bands at all. It is drawn
// nine-slice: corners 1:1, the straight middle stretched along the island. Opening and closing go through every
// corner radius there is, so one for each is kept, and making one has to be quick.
class IslandShadow {
   public:
    void Draw(ID2D1RenderTarget* target, D2D1_RECT_F rect, float radius, float s) {
        const float sigma = 6.0f * s;
        const float dy = 3.0f * s;
        const int r = std::max(1, static_cast<int>(std::lround(radius)));
        const int pad = static_cast<int>(std::ceil(sigma * 3.0f));
        ID2D1Bitmap* bmp = Sprite(target, r, pad, sigma);
        if (!bmp) return;
        const float corner = static_cast<float>(r + pad);
        const float size = 2.0f * corner + kShadowMid;
        // Whole pixels, so the corners land 1:1 and the slices meet without seams.
        const float L = std::floor(rect.left - pad + 0.5f);
        const float T = std::floor(rect.top - pad + dy + 0.5f);
        const float R = std::floor(rect.right + pad + 0.5f);
        const float B = std::floor(rect.bottom + pad + dy + 0.5f);
        const float cx = std::min(corner, std::floor((R - L) * 0.5f));
        const float cy = std::min(corner, std::floor((B - T) * 0.5f));
        const float dxs[4] = {L, L + cx, R - cx, R};
        const float dys[4] = {T, T + cy, B - cy, B};
        // The middle source slice comes from inside the straight run, so
        // stretching it never picks up any of the corner falloff.
        const float edge[4] = {0.0f, corner, corner + kShadowMid, size};
        const float mid[2] = {corner + 1.0f, corner + kShadowMid - 1.0f};
        for (int j = 0; j < 3; ++j) {
            for (int i = 0; i < 3; ++i) {
                const D2D1_RECT_F dst = D2D1::RectF(dxs[i], dys[j], dxs[i + 1], dys[j + 1]);
                if (dst.right - dst.left < 0.5f || dst.bottom - dst.top < 0.5f) continue;
                const D2D1_RECT_F src = D2D1::RectF(i == 1 ? mid[0] : edge[i], j == 1 ? mid[0] : edge[j],
                                                    i == 1 ? mid[1] : edge[i + 1], j == 1 ? mid[1] : edge[j + 1]);
                target->DrawBitmap(bmp, dst, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, src);
            }
        }
    }

   private:
    struct Slice {
        int radius = -1;
        int pad = 0;
        ComPtr<ID2D1Bitmap> bitmap;
    };
    static constexpr int kShadowMid = 4;      // straight run in the middle of the sprite
    static constexpr float kShadowAlpha = 0.34f;
    ID2D1Bitmap* Sprite(ID2D1RenderTarget* target, int r, int pad, float sigma) {
        for (Slice& sp : sprites_) {
            if (sp.bitmap && sp.radius == r && sp.pad == pad) return sp.bitmap.Get();
        }
        const int size = 2 * (r + pad) + kShadowMid;
        std::vector<uint32_t> px(static_cast<size_t>(size) * size);
        const float c = size * 0.5f;
        const float half = r + kShadowMid * 0.5f;   // half side of the rounded square
        const float k = 1.0f / (sigma * 1.41421356f);
        // All eight ways round are the same, so an eighth is worked out and the rest copied.
        for (int y = 0; y < size / 2; ++y) {
            for (int x = 0; x <= y; ++x) {
                const float qx = std::fabs(x + 0.5f - c) - (half - r);
                const float qy = std::fabs(y + 0.5f - c) - (half - r);
                const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
                const float d = std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
                const float e = d * k;   // past 4 either way, erfc is 0 or 2 as far as a byte can tell
                const float a = kShadowAlpha * 0.5f * (e > 4.0f ? 0.0f : e < -4.0f ? 2.0f : static_cast<float>(std::erfc(e)));
                const uint32_t a8 = static_cast<uint32_t>(std::lround(std::clamp(a, 0.0f, 1.0f) * 255.0f));
                const int fx = size - 1 - x, fy = size - 1 - y;
                for (const auto [i, j] : {std::pair{x, y}, {fx, y}, {x, fy}, {fx, fy}, {y, x}, {fy, x}, {y, fx}, {fy, fx}}) {
                    px[static_cast<size_t>(j) * size + i] = a8 << 24;  // premultiplied black
                }
            }
        }
        ComPtr<ID2D1Bitmap> bmp;
        const D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        if (FAILED(target->CreateBitmap(D2D1::SizeU(size, size), px.data(), size * 4, props, &bmp)) || !bmp) {
            return nullptr;
        }
        if (sprites_.size() >= 96) sprites_.erase(sprites_.begin());
        sprites_.push_back(Slice{r, pad, bmp});
        return sprites_.back().bitmap.Get();
    }
    std::vector<Slice> sprites_;
};
