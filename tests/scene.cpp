// What the tests that draw the island share (see build/build.py): a renderer, made-up things for it to show, and what was drawn.
int g_failures = 0;
ComPtr<IWICImagingFactory> g_wic;
Renderer* g_renderer = nullptr;
Settings g_shown;
AppState g_state;
Weather::Snapshot& Reading() { return g_state.weather.Edit(); }
double g_now = 1000.0;
float g_size = 1.5f;   // twice that for the readmes

// The timer, stopwatch and reminders are in the state the clicks change.
Tools::State& ToolsNow() { return StateStore::app.tools.Edit(); }
std::function<void()> g_eachFrame;   // to hold a running time still

struct Picture {
    UINT width = 0, height = 0;
    std::vector<uint8_t> bgra;
    uint8_t* At(UINT x, UINT y) { return bgra.data() + (static_cast<size_t>(y) * width + x) * 4; }
};
// What was drawn last, cut to the part that isn't empty.
// All of the window, also where there is nothing on it.
Picture CaptureWindow() {
    const D2D1_SIZE_U size = g_renderer->backBuffer_->GetPixelSize();
    const auto properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, g_renderer->backBuffer_->GetPixelFormat());
    ComPtr<ID2D1Bitmap1> copy;
    g_renderer->target_->CreateBitmap(size, nullptr, 0, &properties, &copy);
    copy->CopyFromBitmap(nullptr, g_renderer->backBuffer_.Get(), nullptr);
    D2D1_MAPPED_RECT mapped = {};
    copy->Map(D2D1_MAP_OPTIONS_READ, &mapped);
    Picture p{.width = size.width, .height = size.height};
    p.bgra.resize(static_cast<size_t>(p.width) * p.height * 4);
    for (UINT y = 0; y < p.height; ++y) memcpy(p.At(0, y), mapped.bits + y * mapped.pitch, p.width * 4);
    return p;
}
Picture Capture() {
    Picture all = CaptureWindow();
    UINT left = all.width, top = all.height, right = 0, bottom = 0;
    for (UINT y = 0; y < all.height; ++y) {
		const uint8_t* row = all.At(0, y);
		UINT from = 0, to = all.width;
		while (from < to && row[from * 4 + 3] == 0) ++from;
		if (from == to) continue;
		while (row[(to - 1) * 4 + 3] == 0) --to;
		left = std::min(left, from), right = std::max(right, to), top = std::min(top, y), bottom = y + 1;
    }
    Picture p;
    if (right <= left) return p;
    p.width = right - left;
    p.height = bottom - top;
    p.bgra.resize(static_cast<size_t>(p.width) * p.height * 4);
    for (UINT y = 0; y < p.height; ++y) memcpy(p.At(0, y), all.At(left, top + y), p.width * 4);
    return p;
}
bool Save(const std::wstring& path, Picture p) {
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    return SUCCEEDED(g_wic->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
           SUCCEEDED(g_wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
           SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) && SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) &&
           SUCCEEDED(frame->Initialize(nullptr)) && SUCCEEDED(frame->SetSize(p.width, p.height)) && SUCCEEDED(frame->SetPixelFormat(&format)) &&
           SUCCEEDED(frame->WritePixels(p.height, p.width * 4, static_cast<UINT>(p.bgra.size()), p.bgra.data())) &&
           SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}
// The pixels are compared over black, as they look: the color of a clear pixel means nothing. Of another size, all of them differ.
size_t Different(const Picture& a, const Picture& b) {
	if (a.width != b.width || a.height != b.height) return std::max(a.bgra.size(), b.bgra.size()) / 4;
    size_t different = 0;
    for (size_t i = 0; i < a.bgra.size(); i += 4) {
        int most = 0;
        for (size_t c = 0; c < 4; ++c) most = std::max(most, std::abs(a.bgra[i + c] - b.bgra[i + c]));
        if (most > 24) ++different;
    }
    return different;
}

// Lets the island be drawn for so many pictures, each a fiftieth of a second on.
void Draw(const Activity& main, std::optional<Activity> side = std::nullopt, int frames = 60) {
    for (int i = 0; i < frames; ++i) {
        if (g_eachFrame) g_eachFrame();
        g_state.tools = StateStore::app.tools;
        g_now += 0.02;
        g_renderer->Render(g_state, g_shown, main, side, side ? 1.0f : 0.0f, main.width, main.height, false, false, g_now);
    }
}

Activity SizeOf(IslandKind kind, bool beside = false) { return ActivityForKind(kind, PillContext{*g_renderer, g_state, g_shown, g_now}, beside); }

Activity Open(IslandKind kind = IslandKind::Idle) {
    Activity open = SizeOf(IslandKind::Idle);
    open.kind = kind;
    open.width = 380 * g_size;
    open.height = 184 * g_size;
    return open;
}

// What every group starts from.
void SomethingToShow() {
    g_state.devices.Edit().read = true;
    const double ago = NowSeconds() - 20, later = 1e9;
    Reading() = {.hasData = true, .temperature = {12.0f}, .weatherCode = 116, .city = L"Vancouver", .lastUpdated = 1e6};
    g_state.alerts.Edit().lockKey = {true, true, ago, later};
    g_state.alerts.Edit().output = {.active = true, .name = L"Speakers (USB Audio)", .changedAt = ago, .expiresAt = later};
    g_state.alerts.Edit().status = {true, Alerts::StatusKind::Bluetooth, L"Connected", L"Headphones", ago, later};
    g_state.alerts.Edit().notification.active = true;
    g_state.alerts.Edit().notification.app = L"Mail";
    g_state.alerts.Edit().notification.title = L"Hello";
    g_state.alerts.Edit().notification.body = L"A message";
    g_state.alerts.Edit().notification.expiresAt = later;
}
void AddForecast() {
    Weather::Snapshot& w = g_state.weather.Edit();
    w.days = {{{{15.0f}, {7.0f}, 116, 70}, {{12.0f}, {6.0f}, 296, 90}, {{18.0f}, {5.0f}, 113, 0}}}, w.dayCount = 3, w.sun.fill({7 * 60 + 34, 19 * 60 + 8});   // Vancouver on March 10
    w.windKmph = 15, w.windFromDeg = 220, w.gustKmph = 28, w.precipMm = 0.0;
    w.feelsLike = {9.0f}, w.uvIndex = 4, w.humidityPct = 81, w.visibilityKm = 9, w.pressureHpa = 1024;
    const double uv[6] = {5, 7, 2, 0, 0, 0}, sight[6] = {10, 6, 4, 8, 11, 10};
    const int codes[6] = {116, 296, 308, 296, 113, 113};
    for (int i = 0; i < 6; ++i) {
        w.hours[i] = {.minutes = 720 + 180 * i, .code = codes[i], .temp = {13.0f - i}, .chanceRain = i < 4 ? 80 - 10 * i : 0, .chanceSnow = 0,
                      .precipMm = i < 4 ? 1.2 : 0.0, .windKmph = 15.0 + i, .gustKmph = 25.0 + i,
                      .uvIndex = uv[i], .humidityPct = 80.0 + 4 * (i % 4), .visibilityKm = sight[i], .pressureHpa = 1023.0 - 4 * i};
    }
    w.hourCount = 6;
}
void ALaptop() {
    g_state.system.Edit() = {.named = true, .valid = true, .cpu = 23, .cpuGhz = 4.2f, .gpu = 61, .mem = 48, .disk = 7, .net = 12, .memUsedGB = 15.3, .memTotalGB = 32,
                      .gpuTempC = 58, .vramUsedGB = 5.1, .vramTotalGB = 8, .diskTempC = 41, .diskReadBps = 124e6, .diskWriteBps = 0.4e6,
                      .netDownBps = 3.2e6, .netUpBps = 0.4e6, .battery = 76, .charging = false, .batterySecondsLeft = 3 * 3600 + 1200,
                      .cpuName = L"Ultra 7 356H", .gpuName = L"RTX 5070"};
}
// As if the system tab had been open for so long.
void FillTheGraphs(double sec) {
    System::Readings& now = g_state.system.Edit();
    now.past.clear();
    // None of them reaches 0, where it would be cut off flat.
    for (double ago = sec; ago >= 0.0; ago -= 1.0) {
        const auto wave = [&](float level, float by, float every) { return std::clamp(level + by * static_cast<float>(std::sin(ago / every) + 0.5 * std::sin(ago / every * 2.7)), 0.0f, 100.0f); };
        now.past.push_back({g_now - ago, {wave(now.cpu, 12, 4), wave(now.gpu, 20, 6), wave(now.mem, 2, 9), wave(now.disk, 4, 3),
                                          wave(50, 32, 5) / 70.0f * static_cast<float>(now.netDownBps), static_cast<float>(now.battery)}, wave(50, 32, 5) * 5.6e6f, wave(40, 24, 3) * 1.6e4f});
    }
}
void SomeDevices() {
    AudioState& audio = g_state.audio.Edit();
    Devices::State& devices = g_state.devices.Edit();
    devices.read = devices.brightnessRead = true;
    devices.wifi.reported = devices.bluetooth.reported = 1, audio.micMuted.reported = 0, devices.wifiSignal = 60;
    devices.wifiName = L"Home network";
    devices.bluetoothName = L"Noise Canceling Headphones";
    audio.outputs.list = {{L"a", L"Speakers"}, {L"b", L"Headphones (Wireless Headset)"}, {L"c", L"Monitor (Display Audio)"}, {L"d", L"Digital Output"}, {L"e", L"Living Room TV"}};
    audio.inputs.list = {{L"m", L"Microphone (USB Audio Interface)"}, {L"n", L"Microphone (Webcam)"}};
    audio.outputs.inUse.reported = audio.levelOf = L"a", audio.inputs.inUse.reported = L"m", audio.level.reported = 0.4f, devices.brightness.reported = 62;
}
// A picture from the color at each point, whose x and y go from 0 to 1.
PixelsRef Painted(D2D1_COLOR_F (*color)(float x, float y)) {
    constexpr int kSide = static_cast<int>(kCoverSide), kFine = 3;   // each pixel is the mean of kFine x kFine points
    BitmapPixels p{.width = kCoverSide, .height = kCoverSide};
    for (int y = 0; y < kSide; ++y) {
        for (int x = 0; x < kSide; ++x) {
            float b = 0, g = 0, r = 0;
            for (int i = 0; i < kFine * kFine; ++i) {
                const D2D1_COLOR_F c = color((x + (i % kFine + 0.5f) / kFine) / kSide, (y + (i / kFine + 0.5f) / kFine) / kSide);
                b += c.b, g += c.g, r += c.r;
            }
            for (float v : {b, g, r}) p.bgra.push_back(static_cast<uint8_t>(v / (kFine * kFine) * 255.0f + 0.5f));
            p.bgra.push_back(255);
        }
    }
    p.generation = ++g_artGenerationCounter;
    p.colors = SampleCoverColors(p);
    return PixelsRef(std::move(p));
}
// The cover of the made-up song in the readmes: a paper boat under a low sun.
PixelsRef BoatCover() {
    return Painted([](float x, float y) -> D2D1_COLOR_F {
        struct Point { float x, y; };
        const auto in = [&](Point a, Point b, Point c) {
            const auto side = [&](Point p, Point q) { return (q.x - p.x) * (y - p.y) - (q.y - p.y) * (x - p.x); };
            const float i = side(a, b), j = side(b, c), k = side(c, a);
            return (i >= 0 && j >= 0 && k >= 0) || (i <= 0 && j <= 0 && k <= 0);
        };
        const auto wave = [&](float level, float shift) { return y > level + 0.018f * std::sin(x * 18.0f + shift); };
        if (wave(0.86f, 2.0f)) return D2D1::ColorF(0x0E4F63);
        if (wave(0.76f, 0.0f)) return D2D1::ColorF(0x17788A);
        if (in({0.18f, 0.60f}, {0.82f, 0.60f}, {0.68f, 0.80f}) || in({0.18f, 0.60f}, {0.68f, 0.80f}, {0.32f, 0.80f})) return D2D1::ColorF(0xF3E3CC);
        if (in({0.50f, 0.32f}, {0.50f, 0.60f}, {0.34f, 0.60f})) return D2D1::ColorF(0xFFFAF0);
        if (in({0.50f, 0.32f}, {0.66f, 0.60f}, {0.50f, 0.60f})) return D2D1::ColorF(0xE2CDB0);
        if (wave(0.68f, 4.0f)) return D2D1::ColorF(0x2FA3A8);
        if (std::hypot(x - 0.70f, y - 0.30f) < 0.15f) return D2D1::ColorF(0xFFE08A);
        return D2D1::ColorF(0.98f, 0.45f + 0.30f * y, 0.36f + 0.10f * y);
    });
}
// A chat app's icon, for the notification in the readmes. It isn't any real app's logo.
PixelsRef ChatIcon() {
    return Painted([](float x, float y) -> D2D1_COLOR_F {
        const float dx = std::max(std::fabs(x - 0.5f) - 0.14f, 0.0f), dy = std::max(std::fabs(y - 0.46f) - 0.06f, 0.0f);
        const bool bubble = std::hypot(dx, dy) < 0.14f || (x > 0.32f && x < 0.46f && y > 0.55f && y < 0.76f - (x - 0.32f) * 1.2f);
        for (const float dot : {0.38f, 0.50f, 0.62f}) {
            if (std::hypot(x - dot, y - 0.46f) < 0.035f) return D2D1::ColorF(0x5865F2);
        }
        return D2D1::ColorF(bubble ? 0xFFFFFF : 0x5865F2);
    });
}
void PlayTheMadeUpSong(int64_t from = 42000, int64_t perLine = 6000, size_t most = 6) {
    constexpr float kHeard[] = {0.55f, 0.90f, 0.70f, 0.40f, 0.62f, 0.85f, 0.50f, 0.30f, 0.58f, 0.74f, 0.42f, 0.25f};
    for (int i = 0; i < kSpectrumBands; ++i) g_bands[i] = kHeard[i % std::size(kHeard)];
    g_state.media.Edit() = {.available = true, .playing = {true}, .title = L"Paperboat Weather", .artist = L"Moss & Marigold", .endTicks = 2000000000, .positionTicks = 500000000};
    g_state.media.Edit().art = BoatCover();
    g_state.media.Edit().shuffleSupported = g_state.media.Edit().repeatSupported = g_state.media.Edit().shuffle.reported = true;
    g_state.audio.Edit().level.reported = 0.6f;
    std::vector<Lyrics::LyricsLine> lines;
    for (const wchar_t* text : {L"We folded up the morning", L"And sailed it down the street", L"The rain kept perfect time", L"With the puddles at our feet",
                                L"We waved at all the windows", L"And drifted out to sea"}) {
        Lyrics::LyricsLine line{.timeMs = from + perLine * static_cast<int64_t>(lines.size()), .text = text};
        const int64_t sung = perLine * 9 / 10;
        line.endMs = line.timeMs + sung;
        for (size_t at = 0; at < line.text.size(); at = std::min(line.text.find(L' ', at), line.text.size() - 1) + 1) {   // it fills in as it is sung
            line.words.push_back({static_cast<uint32_t>(at), line.timeMs + sung * static_cast<int64_t>(at) / static_cast<int64_t>(line.text.size())});
        }
        if (lines.size() < most) lines.push_back(std::move(line));
    }
    if (most < 6) lines.push_back({.timeMs = from + perLine * static_cast<int64_t>(most), .text = L""});   // and then nobody sings
    g_state.lyrics.Edit() = {.hasData = true, .synced = true, .matchedTitle = L"Paperboat Weather", .matchedArtist = L"Moss & Marigold", .lines = Lyrics::LyricsLines(std::move(lines))};
    g_store.tabs.mediaViewActive = true;
}
// Only the test build has these in its menu, and what opens a menu comes after what is built here.
MenuItems TestAlertItems(const Settings&) { return {}; }
MenuItems PretendBatteryItems() { return {}; }
MenuItems AnimationSpeedItems() { return {}; }
MenuItem EnterIdleItem() { return {}; }
void OpenMenu(POINT, const Settings&, MenuBuild, std::function<void()>) {}   // nor is there a window for one
// A renderer on a desktop of its own, with something to show. False if this PC can't draw, which it says.
bool SetTheScene(Renderer& renderer) {
    HDESK desk = CreateDesktopW(L"IslandScene", nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desk || !SetThreadDesktop(desk)) {
        std::printf("drawing tests skipped: no desktop to run them on\n");
        return false;
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&g_wic));
    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.lpszClassName = L"IslandScene";
    wc.hInstance = GetModuleHandleW(nullptr);
    RegisterClassW(&wc);
    HWND window = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOREDIRECTIONBITMAP | WS_EX_NOACTIVATE, wc.lpszClassName, L"", WS_POPUP,
                                  0, 0, 520, 140, nullptr, nullptr, wc.hInstance, nullptr);
    g_screenScale = g_size;   // as on a monitor scaled that far, at the default Size
    g_shown.clockFollowSystem = false;   // 12-hour, whatever this PC uses
    g_shown.dateFormat = L"dddd, MMMM d";
    g_shown.firstDayOfWeek = 0;
    g_shown.toolSound = false;
    g_publishedSettings = std::make_shared<Settings>(g_shown);
    Tools::g_ui.loaded = true;
    Devices::g_toggles.refreshing = true;   // not this PC's radios
    RenderCore::driver = D3D_DRIVER_TYPE_WARP;
    GpuSurface::refreshes = 0;
    g_renderer = &renderer;
    if (!g_wic || !renderer.Initialize(window)) {
        std::printf("drawing tests skipped: can't draw here\n");
        return false;
    }
    SomethingToShow();
    return true;
}

// One that has just run out.
Tools::ToolAlertItem TimerAlert() {
    return {.timer = true, .title = L"Timer", .message = L"5:00 is up", .length = std::chrono::minutes(5), .endedAt = Tools::ToolClock::now()};
}
