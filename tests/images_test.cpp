// Tests for src/platform/images.cpp and src/core/pixels.cpp: covers of every size, and the colours taken from them
// (see build/build.py --test).
int g_failures = 0;
#define CHECK(cond) \
    do { if (!(cond)) { ++g_failures; std::printf("  FAILED %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)

// A PNG of that size, each pixel (blue, green, red, alpha) from `colour`.
template <typename Colour>
std::vector<uint8_t> Png(UINT width, UINT height, Colour&& colour) {
    std::vector<uint8_t> bgra;
    bgra.reserve(static_cast<size_t>(width) * height * 4);
    for (UINT y = 0; y < height; ++y)
        for (UINT x = 0; x < width; ++x)
            for (uint8_t c : std::array<uint8_t, 4>(colour(x, y))) bgra.push_back(c);
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IStream> stream;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
    CreateStreamOnHGlobal(nullptr, TRUE, &stream);
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
    encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
    encoder->CreateNewFrame(&frame, nullptr);
    frame->Initialize(nullptr);
    frame->SetSize(width, height);
    frame->SetPixelFormat(&format);
    frame->WritePixels(height, width * 4, static_cast<UINT>(bgra.size()), bgra.data());
    frame->Commit();
    encoder->Commit();
    STATSTG stat{};
    stream->Stat(&stat, STATFLAG_NONAME);
    std::vector<uint8_t> bytes(static_cast<size_t>(stat.cbSize.QuadPart));
    stream->Seek({}, STREAM_SEEK_SET, nullptr);
    stream->Read(bytes.data(), static_cast<ULONG>(bytes.size()), nullptr);
    return bytes;
}
using Pixel = std::array<uint8_t, 4>;
constexpr Pixel kRed{30, 30, 220, 255}, kBlue{220, 80, 30, 255}, kGrey{120, 120, 120, 255};

void BigCoversAreShown() {
    BitmapPixels p;
    CHECK(DecodeImage(Png(3000, 3000, [](UINT, UINT) { return kRed; }), kCoverSide, &p));   // used to be turned down
    CHECK(p.width == kCoverSide && p.height == kCoverSide && p.bgra.size() == size_t(kCoverSide) * kCoverSide * 4);
    CHECK(p.bgra[0] == 30 && p.bgra[2] == 220 && p.bgra[3] == 255);
}
void TheShortSideCounts() {   // a wide picture is cut to a square: what is left has to be sharp
    BitmapPixels p;
    CHECK(DecodeImage(Png(1280, 720, [](UINT, UINT) { return kRed; }), kCoverSide, &p));
    CHECK(p.height == kCoverSide && p.width == (1280 * kCoverSide + 360) / 720);
}
void SmallPicturesStayAsTheyAre() {
    BitmapPixels p;
    CHECK(DecodeImage(Png(50, 20, [](UINT x, UINT) { return x < 25 ? kRed : kBlue; }), kCoverSide, &p));
    CHECK(p.width == 50 && p.height == 20 && p.bgra[24 * 4 + 2] == 220 && p.bgra[25 * 4 + 2] == 30);
}
void ClearEdgesDontBleed() {   // a clear pixel may have any colour: it must not show when the picture gets smaller
    BitmapPixels p;
    CHECK(DecodeImage(Png(1024, 1024, [](UINT x, UINT) { return x < 512 ? kRed : Pixel{255, 255, 255, 0}; }), 100, &p));
    bool bled = false;
    for (size_t i = 0; i < p.bgra.size(); i += 4) bled |= p.bgra[i] > 32;
    CHECK(!bled);
}
void BrokenPicturesAreNone() {
    BitmapPixels p;
    CHECK(!DecodeImage({}, kCoverSide, &p) && !DecodeImage({1, 2, 3, 4}, kCoverSide, &p));
    std::vector<uint8_t> cut = Png(64, 64, [](UINT, UINT) { return kRed; });
    cut.resize(20);
    CHECK(!DecodeImage(cut, kCoverSide, &p));
}

bool Near(D2D1_COLOR_F c, float r, float g, float b) {
    return std::fabs(c.r - r) < 0.12f && std::fabs(c.g - g) < 0.12f && std::fabs(c.b - b) < 0.12f;
}
CoverColours ColoursOf(const std::vector<uint8_t>& png) {
    BitmapPixels p;
    CHECK(DecodeImage(png, kCoverSide, &p));
    return SampleCoverColours(p);
}
void TheVividColourWins() {   // over more of a dull one
    const CoverColours c = ColoursOf(Png(200, 200, [](UINT x, UINT) { return x < 60 ? kRed : Pixel{120, 140, 160, 255}; }));
    CHECK(Near(c.accent, 220 / 255.0f, 30 / 255.0f, 30 / 255.0f));
    CHECK(Near(c.accent2, 160 / 255.0f, 140 / 255.0f, 120 / 255.0f));
}
void GreyCoversKeepTheUsualColours() {
    const CoverColours c = ColoursOf(Png(64, 64, [](UINT, UINT) { return kGrey; })), usual;
    CHECK(Near(c.accent, usual.accent.r, usual.accent.g, usual.accent.b) && Near(c.accent2, usual.accent2.r, usual.accent2.g, usual.accent2.b));
}
void ColoursDontDependOnTheSize() {
    const auto halves = [](UINT side) { return Png(side, side, [side](UINT x, UINT) { return x < side / 2 ? kRed : kBlue; }); };
    const CoverColours small = ColoursOf(halves(100)), big = ColoursOf(halves(2400));
    CHECK(Near(big.accent, small.accent.r, small.accent.g, small.accent.b));
}

void HalvingAverages() {
    BitmapPixels p{.bgra = {0, 0, 0, 0, 100, 0, 0, 200, 200, 0, 0, 200, 100, 0, 0, 0, 40, 0, 0, 40, 40, 0, 0, 40}, .width = 3, .height = 2};
    // 3 by 2: the last column has no partner and is dropped.
    const BitmapPixels half = Halved(p);
    CHECK(half.width == 1 && half.height == 1 && half.bgra.size() == 4);
    CHECK(half.bgra[0] == 60 && half.bgra[3] == 60);
}

// A store app's picture: the icon in the middle of a big clear tile.
void ClearMarginsAreCutOff() {
    BitmapPixels p;
    const auto tile = [&](UINT side, UINT x0, UINT y0, UINT w, UINT h) {
        CHECK(DecodeImage(Png(side, side, [=](UINT x, UINT y) { return x - x0 < w && y - y0 < h ? kRed : Pixel{0, 0, 0, 0}; }), 600, &p));
        return Trimmed(std::move(p));
    };
    const auto alpha = [](const BitmapPixels& b, UINT x, UINT y) { return b.bgra[(size_t(b.width) * y + x) * 4 + 3]; };
    const BitmapPixels xbox = tile(188, 64, 60, 60, 60);
    CHECK(xbox.width == 60 && xbox.height == 60 && alpha(xbox, 0, 0) == 255 && alpha(xbox, 59, 59) == 255);
    CHECK(xbox.generation != 0);
    const BitmapPixels wide = tile(188, 60, 80, 60, 30);   // stays square, the icon in the middle
    CHECK(wide.width == 60 && wide.height == 60 && alpha(wide, 30, 14) == 0 && alpha(wide, 30, 15) == 255 && alpha(wide, 30, 44) == 255 && alpha(wide, 30, 45) == 0);
    const BitmapPixels edge = tile(100, 0, 0, 40, 10);     // the square reaches past the picture
    CHECK(edge.width == 40 && edge.height == 40 && alpha(edge, 0, 14) == 0 && alpha(edge, 0, 15) == 255);
    CHECK(tile(100, 4, 4, 92, 92).width == 100);           // a margin it is meant to have
    CHECK(tile(100, 0, 0, 0, 0).width == 100);             // nothing on it at all
}

// The shell gives some of its bitmaps premultiplied and others not. Either way what comes out is.
void TheShellsBitmapsAreMultipliedOnce() {
    constexpr int kSide = 4;
    BITMAPINFO bi = {{.biSize = sizeof(BITMAPINFOHEADER), .biWidth = kSide, .biHeight = -kSide, .biPlanes = 1, .biBitCount = 32}};
    for (const auto& [in, out] : {std::pair{0x80FFFFFFu, 128}, {0x80404040u, 64}}) {
        void* bits = nullptr;
        const wil::unique_hbitmap bitmap(CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0));
        std::fill_n(static_cast<uint32_t*>(bits), kSide * kSide, in);
        const PixelsRef pixels = BitmapPixelsOf(bitmap.get());
        CHECK(pixels && pixels->bgra[0] == out && pixels->bgra[3] == 128);
    }
}
// An icon's soft edges are see-through, not darker.
void IconsKeepTheirSoftEdges() {
    constexpr int kSide = 32;
    BITMAPINFO bi = {{.biSize = sizeof(BITMAPINFOHEADER), .biWidth = kSide, .biHeight = -kSide, .biPlanes = 1, .biBitCount = 32}};
    void* bits = nullptr;
    const wil::unique_hbitmap colour(CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0));
    std::fill_n(static_cast<uint32_t*>(bits), kSide * kSide, 0x80FFFFFFu);   // half see-through white
    const std::vector<uint8_t> none(kSide * kSide / 8);
    const wil::unique_hbitmap mask(CreateBitmap(kSide, kSide, 1, 1, none.data()));
    ICONINFO info = {.fIcon = TRUE, .hbmMask = mask.get(), .hbmColor = colour.get()};
    const wil::unique_hicon icon(CreateIconIndirect(&info));
    const PixelsRef p = IconPixels(icon.get());
    CHECK(p && std::abs(p->bgra[3] - 128) <= 1 && std::abs(p->bgra[0] - 128) <= 1 && std::abs(p->bgra[2] - 128) <= 1);
}

// An old icon says what is see-through with a mask. Black on it is black, not a hole.
void OldIconsKeepTheirBlack() {
    constexpr int kSide = 32;
    std::vector<uint8_t> mask(kSide * kSide / 8), black(kSide * kSide * 4);
    for (size_t i = mask.size() / 2; i < mask.size(); ++i) mask[i] = 0xFF;   // the lower half is see-through
    const wil::unique_hbitmap holes(CreateBitmap(kSide, kSide, 1, 1, mask.data())), colour(CreateCompatibleBitmap(wil::GetDC(nullptr).get(), kSide, kSide));
    SetBitmapBits(colour.get(), static_cast<DWORD>(black.size()), black.data());
    ICONINFO info = {.fIcon = TRUE, .hbmMask = holes.get(), .hbmColor = colour.get()};
    const wil::unique_hicon icon(CreateIconIndirect(&info));
    const PixelsRef p = IconPixels(icon.get());
    CHECK(p && p->bgra[0] == 0 && p->bgra[3] == 255 && p->bgra[p->bgra.size() - 1] == 0);
}

int main() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    BigCoversAreShown();
    TheShortSideCounts();
    SmallPicturesStayAsTheyAre();
    ClearEdgesDontBleed();
    BrokenPicturesAreNone();
    TheVividColourWins();
    GreyCoversKeepTheUsualColours();
    ColoursDontDependOnTheSize();
    HalvingAverages();
    ClearMarginsAreCutOff();
    IconsKeepTheirSoftEdges();
    TheShellsBitmapsAreMultipliedOnce();
    OldIconsKeepTheirBlack();
    std::printf(g_failures ? "%d check(s) failed\n" : "all image tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
