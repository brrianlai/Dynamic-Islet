// Pictures and icons, read into pixels that Direct2D can draw.

// Covers are kept this wide and high, enough for the player at its largest on a screen at 300 %.
constexpr UINT kCoverSide = 384;
constexpr UINT kIconSide = 64;

ComPtr<IWICImagingFactory> ImagingFactory() {
    ComPtr<IWICImagingFactory> factory;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
    return factory;
}

// Makes it smaller until its short side is `side`. One that is smaller stays as it is.
bool ReadPixels(IWICImagingFactory* factory, IWICBitmapSource* picture, UINT side, BitmapPixels* out) {
    constexpr UINT kMostSide = 4096;   // covers are some 640, 3000 from a file of your own; past this something is wrong
    ComPtr<IWICFormatConverter> converter;   // premultiplied before it gets smaller, so clear pixels don't tint the edges
    UINT width = 0, height = 0;
    if (FAILED(factory->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(picture, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)) ||
        FAILED(converter->GetSize(&width, &height)) || !width || !height || width > kMostSide || height > kMostSide) return false;

    ComPtr<IWICBitmapSource> source = converter;
    ComPtr<IWICBitmapScaler> scaler;
    if (const UINT shorter = std::min(width, height); shorter > side) {
        width = (width * side + shorter / 2) / shorter;
        height = (height * side + shorter / 2) / shorter;
        if (FAILED(factory->CreateBitmapScaler(&scaler)) ||
            FAILED(scaler->Initialize(converter.Get(), width, height, WICBitmapInterpolationModeFant))) return false;
        source = scaler;
    }
    BitmapPixels pixels{.width = width, .height = height};
    pixels.bgra.resize(static_cast<size_t>(width) * height * 4);
    if (FAILED(source->CopyPixels(nullptr, width * 4, static_cast<UINT>(pixels.bgra.size()), pixels.bgra.data()))) return false;
    pixels.generation = ++g_artGenerationCounter;
    *out = std::move(pixels);
    return true;
}

// A picture in any format Windows can read.
bool DecodeImage(const std::vector<uint8_t>& bytes, UINT side, BitmapPixels* out) {
    const auto factory = bytes.empty() ? nullptr : ImagingFactory();
    ComPtr<IWICStream> stream;   // reads `bytes` where they are
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    return factory && SUCCEEDED(factory->CreateStream(&stream)) &&
           SUCCEEDED(stream->InitializeFromMemory(const_cast<BYTE*>(bytes.data()), static_cast<DWORD>(bytes.size()))) &&
           SUCCEEDED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) &&
           SUCCEEDED(decoder->GetFrame(0, &frame)) && ReadPixels(factory.Get(), frame.Get(), side, out);
}

// Icons without transparency of their own have a mask, which this reads too.
PixelsRef IconPixels(HICON icon) {
    const auto factory = icon ? ImagingFactory() : nullptr;
    ComPtr<IWICBitmap> bitmap;
    BitmapPixels pixels;
    if (!factory || FAILED(factory->CreateBitmapFromHICON(icon, &bitmap)) || !ReadPixels(factory.Get(), bitmap.Get(), kIconSide, &pixels)) return {};
    return PixelsRef(std::move(pixels));
}

// A bitmap of the shell's. Some are premultiplied already, and some aren't: those have a colour that is stronger than its
// alpha somewhere. One without any transparency has nothing there at all.
PixelsRef BitmapPixelsOf(HBITMAP bitmap) {
    BITMAP is = {};
    if (!GetObjectW(bitmap, sizeof(is), &is) || is.bmWidth <= 0 || is.bmHeight <= 0 || is.bmWidth > 512 || is.bmHeight > 512) return {};
    BitmapPixels pixels{.width = static_cast<UINT>(is.bmWidth), .height = static_cast<UINT>(is.bmHeight), .generation = ++g_artGenerationCounter};
    pixels.bgra.resize(static_cast<size_t>(pixels.width) * pixels.height * 4);
    BITMAPINFO as = {{.biSize = sizeof(BITMAPINFOHEADER), .biWidth = is.bmWidth, .biHeight = -is.bmHeight, .biPlanes = 1, .biBitCount = 32}};
    if (GetDIBits(wil::GetDC(nullptr).get(), bitmap, 0, pixels.height, pixels.bgra.data(), &as, DIB_RGB_COLORS) != is.bmHeight) return {};
    uint8_t most = 0;
    for (size_t i = 3; i < pixels.bgra.size(); i += 4) most = std::max(most, pixels.bgra[i]);
    if (most == 0) for (size_t i = 3; i < pixels.bgra.size(); i += 4) pixels.bgra[i] = 255;
    bool plain = false;
    for (size_t i = 0; i < pixels.bgra.size(); i += 4) plain |= std::max({pixels.bgra[i], pixels.bgra[i + 1], pixels.bgra[i + 2]}) > pixels.bgra[i + 3];
    if (plain) for (size_t i = 0; i < pixels.bgra.size(); ++i) if (i % 4 != 3) pixels.bgra[i] = static_cast<uint8_t>((pixels.bgra[i] * pixels.bgra[i - i % 4 + 3] + 127) / 255);
    return PixelsRef(std::move(pixels));
}

Task<std::vector<uint8_t>> ReadWinRtStreamBytes(winrt::Windows::Storage::Streams::IRandomAccessStreamReference reference) {
    constexpr uint64_t kMost = 8 * 1024 * 1024;
    std::vector<uint8_t> bytes;
    if (!reference) co_return bytes;
    const auto stream = co_await Answered(reference.OpenReadAsync());
    if (!stream || stream.Size() == 0 || stream.Size() > kMost) co_return bytes;
    const winrt::Windows::Storage::Streams::DataReader reader(stream.GetInputStreamAt(0));
    // Fewer than it said, if the player is still writing: then it isn't a picture yet.
    const uint32_t size = static_cast<uint32_t>(stream.Size());
    if (co_await Answered<uint32_t>(reader.LoadAsync(size)) < size) co_return bytes;
    bytes.resize(size);
    reader.ReadBytes(bytes);
    co_return bytes;
}
