// Pictures

// What a cover gives the waveform and the badge behind an icon: its most vivid colour and another one of it.
struct CoverColours {
    D2D1_COLOR_F accent = D2D1::ColorF(0x4cc9f0);
    D2D1_COLOR_F accent2 = D2D1::ColorF(0x9b8cff);
};

struct BitmapPixels {
    std::vector<uint8_t> bgra;
    UINT width = 0;
    UINT height = 0;
    uint64_t generation = 0;
    CoverColours colours;   // of a cover only
};

// Half as wide and high, each pixel the average of four. (An odd last row or column is left out.)
BitmapPixels Halved(const BitmapPixels& from) {
    BitmapPixels half{.width = from.width / 2, .height = from.height / 2};
    half.bgra.resize(static_cast<size_t>(half.width) * half.height * 4);
    const size_t row = static_cast<size_t>(from.width) * 4;
    uint8_t* to = half.bgra.data();
    for (UINT y = 0; y < half.height; ++y) {
        const uint8_t* p = from.bgra.data() + row * 2 * y;
        for (UINT x = 0; x < half.width; ++x, p += 8)
            for (int c = 0; c < 4; ++c) *to++ = static_cast<uint8_t>((p[c] + p[c + 4] + p[row + c] + p[row + c + 4] + 2) / 4);
    }
    return half;
}

// An icon without the clear margin around it: store apps give a big tile with the icon small in its middle. Stays square,
// and as it is if the icon fills most of it already.
BitmapPixels WithoutMargins(BitmapPixels from) {
    UINT left = from.width, top = from.height, right = 0, bottom = 0;
    for (UINT y = 0; y < from.height; ++y) {
        for (UINT x = 0; x < from.width; ++x) {
            if (from.bgra[(static_cast<size_t>(from.width) * y + x) * 4 + 3] <= 16) continue;   // a faint shadow isn't the icon
            left = std::min(left, x), right = std::max(right, x + 1);
            top = std::min(top, y), bottom = std::max(bottom, y + 1);
        }
    }
    if (right <= left) return from;
    const UINT side = std::max(right - left, bottom - top);
    if (side * 10 >= std::min(from.width, from.height) * 9) return from;
    BitmapPixels icon{.width = side, .height = side, .generation = from.generation};
    icon.bgra.resize(static_cast<size_t>(side) * side * 4);
    const size_t atX = (side - (right - left)) / 2, atY = (side - (bottom - top)) / 2;
    for (UINT y = top; y < bottom; ++y) {
        std::memcpy(icon.bgra.data() + (side * (atY + y - top) + atX) * 4,
                    from.bgra.data() + (static_cast<size_t>(from.width) * y + left) * 4, static_cast<size_t>(right - left) * 4);
    }
    return icon;
}

// Immutable, shared pixel data. Copying one is a refcount bump, so copying
// the state for every change doesn't copy album art / icons.
// Null-safe: operator-> on an empty ref points at a static empty BitmapPixels.
class PixelsRef {
   public:
    PixelsRef() = default;
    explicit PixelsRef(BitmapPixels&& p)
        : p_(std::make_shared<const BitmapPixels>(std::move(p))) {}

    explicit operator bool() const { return p_ && !p_->bgra.empty(); }
    const BitmapPixels* operator->() const { return p_ ? p_.get() : &Empty(); }
    const BitmapPixels& operator*() const { return *operator->(); }
    bool operator==(const PixelsRef&) const = default;   // the same image, not merely an equal one

   private:
    static const BitmapPixels& Empty() {
        static const BitmapPixels e{};
        return e;
    }
    std::shared_ptr<const BitmapPixels> p_;
};
