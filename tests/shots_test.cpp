// Draws the island in its various states with Windows' software renderer (WARP) and compares each picture with the
// one in tests/shots (see build/build.py --test). After a change that is meant to show: build/build.py --shots, and once more with the names of those to keep.
// The pictures hold for one version of Windows and its fonts, so small differences are let through.
int g_failures = 0;
bool g_write = false, g_readmes = false;
ComPtr<IWICImagingFactory> g_wic;
Renderer* g_renderer = nullptr;
Settings g_shown;
AppState g_state;
Weather::Snapshot& Reading() { return g_state.weather.Edit(); }
double g_now = 1000.0;
float g_size = 1.5f;   // twice that for the readmes

// The timer, stopwatch and reminders are in the state the clicks change.
Tools::State& ToolsNow() { return StateStore::app.tools.Edit(); }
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
        for (UINT x = 0; x < all.width; ++x) {
            if (all.At(x, y)[3] == 0) continue;
            left = std::min(left, x), right = std::max(right, x + 1), top = std::min(top, y), bottom = std::max(bottom, y + 1);
        }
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
Picture Load(const std::wstring& path) {
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapSource> pixels;
    Picture p;
    if (FAILED(g_wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(WICConvertBitmapSource(GUID_WICPixelFormat32bppBGRA, frame.Get(), &pixels)) ||
        FAILED(pixels->GetSize(&p.width, &p.height))) {
        return {};
    }
    p.bgra.resize(static_cast<size_t>(p.width) * p.height * 4);
    if (FAILED(pixels->CopyPixels(nullptr, p.width * 4, static_cast<UINT>(p.bgra.size()), p.bgra.data()))) return {};
    return p;
}

// The pixels are compared over black, as they look: the color of a clear pixel means nothing.
size_t Different(const Picture& a, const Picture& b) {
    size_t different = 0;
    for (size_t i = 0; i < a.bgra.size(); i += 4) {
        int most = 0;
        for (size_t c = 0; c < 4; ++c) most = std::max(most, std::abs(a.bgra[i + c] - b.bgra[i + c]));
        if (most > 24) ++different;
    }
    return different;
}

std::function<void()> g_eachFrame;   // to hold a running time still
// The pictures in the readmes: what each is called here, and in docs/images.
constexpr std::pair<const char*, const wchar_t*> kReadmePictures[] = {
    {"readme_closed_clock", L"closed-clock"},
    {"readme_clock", L"clock"},
    {"readme_control", L"control-center"},
    {"readme_reminders", L"reminders"},
    {"pill_clock_rain_soon", L"closed-rain"},
    {"readme_calendar", L"calendar"},
};
const auto* ReadmePicture(const char* name) {
    const auto found = std::ranges::find(kReadmePictures, std::string_view(name), [](const auto& picture) { return std::string_view(picture.first); });
    return found == std::end(kReadmePictures) ? nullptr : found;
}
// Whether the readmes' picture or film of this name is to be drawn: any is, unless --only=these,and,those says which.
bool Wanted(const wchar_t* name) {
    const wchar_t* only = wcsstr(GetCommandLineW(), L"--only=");
    if (!only) return true;
    const std::wstring_view rest(only + 7), names = rest.substr(0, rest.find(L' '));
    return (L"," + std::wstring(names) + L",").find(L"," + std::wstring(name) + L",") != std::wstring::npos;
}
// The one there is and the one there would be, one over the other on gray.
Picture Beside(const Picture& before, const Picture& now) {
    constexpr UINT kGap = 12;
    Picture both{.width = std::max(before.width, now.width) + 2 * kGap, .height = before.height + now.height + 3 * kGap};
    for (UINT i = 0; i < both.width * both.height; ++i) both.bgra.insert(both.bgra.end(), {120, 110, 100, 255});
    UINT top = kGap;
    for (const Picture* one : {&before, &now}) {
        for (UINT y = 0; y < one->height; ++y) {
            for (UINT x = 0; x < one->width; ++x) {
                const uint8_t* from = const_cast<Picture*>(one)->At(x, y);
                uint8_t* to = both.At(kGap + x, top + y);
                for (int c = 0; c < 3; ++c) to[c] = static_cast<uint8_t>(std::min(255, from[c] + to[c] * (255 - from[3]) / 255));
            }
        }
        top += one->height + kGap;
    }
    return both;
}
// Writes what is on screen, or holds it against the picture there is.
void Compare(const char* name) {
    if (g_readmes) {
        const auto* wanted = ReadmePicture(name);
        if (!wanted || !Wanted(wanted->second) || Save(std::format(L"docs\\images\\{}.png", wanted->second), Capture())) return;
        ++g_failures;
        std::printf("  couldn't write %s\n", name);
        return;
    }
    const Picture now = Capture();
    const std::wstring file(name, name + strlen(name)), path = L"tests\\shots\\" + file + L".png";
    if (g_write) {
        if (!Save(path, now)) { ++g_failures; std::printf("  couldn't write %s\n", name); }
        return;
    }
    const Picture before = Load(path);
    const bool sameSize = before.width == now.width && before.height == now.height;
    const size_t different = sameSize ? Different(before, now) : 0;
    if (sameSize && different <= now.bgra.size() / 4 / 2000) return;
    ++g_failures;
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    const std::wstring folder = std::wstring(temp) + L"island-shots\\";
    CreateDirectoryW(folder.c_str(), nullptr), CreateDirectoryW((folder + L"before-and-after").c_str(), nullptr);
    Save(folder + file + L".png", now);
    if (!before.bgra.empty()) Save(folder + L"before-and-after\\" + file + L".png", Beside(before, now));
    if (before.bgra.empty()) return void(std::printf("  FAILED %s: there is no picture of it yet, or it can't be read. Now: %ls%ls.png\n", name, folder.c_str(), file.c_str()));
    std::printf("  FAILED %s: %ux%u, was %ux%u, %zu pixels differ. Now: %ls%ls.png\n", name, now.width, now.height, before.width, before.height,
                different, folder.c_str(), file.c_str());
}
void Shot(const char* name, const Activity& main, std::optional<Activity> side = std::nullopt, int frames = 60) {
    if (g_readmes && name && ReadmePicture(name)) frames += 200;   // until the dots of the tabs have gone
    for (int i = 0; i < frames; ++i) {
        if (g_eachFrame) g_eachFrame();
        g_state.tools = StateStore::app.tools;
        g_now += 0.02;
        g_renderer->Render(g_state, g_shown, main, side, side ? 1.0f : 0.0f, main.width, main.height, false, false, g_now);
    }
    if (name) Compare(name);   // without one it is only to let time pass
}

Activity SizeOf(IslandKind kind, bool beside = false) { return ActivityForKind(kind, PillContext{*g_renderer, g_state, g_shown, g_now}, beside); }
void Shot(const char* name, IslandKind kind) {
    if (kind == IslandKind::Idle) Shot(nullptr, SizeOf(kind), std::nullopt, 30);   // it makes room for the weather and the battery first
    Shot(name, SizeOf(kind));
}

Activity Open(IslandKind kind = IslandKind::Idle) {
    Activity open = SizeOf(IslandKind::Idle);
    open.kind = kind;
    open.width = 380 * g_size;
    open.height = 184 * g_size;
    return open;
}

// The clock on the music's pill comes or goes: its setting has just changed.
void ClockTurns(const char* name, std::initializer_list<int> frames) {
    IslandSprings springs;
    const auto step = [&] {
        g_now += 0.0167;
        const Activity at = SizeOf(IslandKind::Media);
        springs.Aim({at.width, at.height}, std::nullopt, g_size);
        springs.Step(0.0167f);
        g_renderer->Render(g_state, g_shown, at, std::nullopt, 0.0f, springs.Size().width, springs.Size().height, false, false, g_now);
    };
    g_shown.mediaPillClock = !g_shown.mediaPillClock;
    for (int i = 0; i < 60; ++i) step();
    g_shown.mediaPillClock = !g_shown.mediaPillClock;
    int done = 0, picture = 0;
    for (const int until : frames) {
        for (; done < until; ++done) step();
        Compare(std::format("{}_{}", name, ++picture).c_str());
    }
}

// The island on its way from one size to another, on its real springs: a picture after each of `frames`, numbered.
void Moves(const char* name, const Activity& from, const Activity& to, std::optional<Activity> side, std::initializer_list<int> frames) {
    IslandSprings springs;
    const auto step = [&](const Activity& at) {
        if (g_eachFrame) g_eachFrame();
        g_state.tools = StateStore::app.tools;
        g_now += 0.0167;
        springs.Aim({at.width, at.height}, side, g_size);
        springs.Step(0.0167f);
        g_renderer->livePill_ = springs.LivePill();
        g_renderer->Render(g_state, g_shown, at, springs.Beside(), springs.Side(), springs.Size().width, springs.Size().height, false, false, g_now);
    };
    for (int i = 0; i < 150; ++i) step(from);
    int done = 0, picture = 0;
    for (const int until : frames) {
        for (; done < until; ++done) step(to);
        Compare(std::format("{}_{}", name, ++picture).c_str());
    }
    for (int i = 0; i < 90; ++i) step(to);
}

// What every group starts from.
void SomethingToShow() {
    g_state.devices.Edit().read = true;
    const double ago = NowSeconds() - 20, later = 1e9;
    Reading() = {.hasData = true, .temperature = {12.0f}, .weatherCode = 116, .city = L"Vancouver", .lastUpdated = 1e6};
    g_state.alerts.Edit().capsLock = {true, true, ago, ago, later};
    g_state.alerts.Edit().output = {true, L"Speakers (USB Audio)", ago, later};
    g_state.alerts.Edit().status = {true, Alerts::StatusKind::Bluetooth, L"Connected", L"Headphones", 0, ago, later};
    g_state.alerts.Edit().notification.active = true;
    g_state.alerts.Edit().notification.app = L"Mail";
    g_state.alerts.Edit().notification.title = L"Hello";
    g_state.alerts.Edit().notification.body = L"A message";
    g_state.alerts.Edit().notification.expiresAt = later;
}
void ThePills() {
    Shot("pill_clock", IslandKind::Idle);
    GoToTab(Tab::Clock);
    Shot("pill_caps_lock", IslandKind::CapsLock);
    Shot("pill_output", IslandKind::Output);
    Shot("pill_status", IslandKind::Status);
    Shot("pill_notification", IslandKind::Notification);
}
// The battery, long names and the other alerts that come up now and then.
void TheAlerts() {
    const double ago = NowSeconds() - 20, later = 1e9;
    auto status = [&](const char* name, Alerts::StatusKind kind, const wchar_t* title, const wchar_t* detail, int percent = 0) {
        g_state.alerts.Edit().status = {true, kind, title, detail, percent ? percent : _wtoi(detail), ago, later};
        Shot(name, IslandKind::Status);
    };
    status("alert_battery_low", Alerts::StatusKind::BatteryLow, L"20% Battery", L"Click for battery settings", 20);
    status("alert_battery_very_low", Alerts::StatusKind::BatteryLow, L"10% Battery", L"Click for battery settings", 10);
    status("alert_charging", Alerts::StatusKind::Charging, L"Charging", L"64%");
    status("alert_charging_early", Alerts::StatusKind::Charging, L"Charging", L"12%");
    status("alert_charging_late", Alerts::StatusKind::Charging, L"Charging", L"93%");
    status("alert_charged_at_limit", Alerts::StatusKind::Charged, L"Charged", L"80%");
    status("alert_charged", Alerts::StatusKind::Charged, L"Charged", L"100%");
    status("alert_low_power", Alerts::StatusKind::LowPower, L"20% Battery", L"Low power mode on", 20);
    status("alert_low_power_desktop", Alerts::StatusKind::LowPower, L"Low power mode", L"On", -1);
    status("alert_usb", Alerts::StatusKind::Usb, L"Connected", L"Samsung T7");
    for (const auto& [name, kind, title] : {std::tuple{"alert_dnd", Alerts::StatusKind::DoNotDisturb, L"Do Not Disturb"}, {"alert_airplane", Alerts::StatusKind::Airplane, L"Airplane mode"}}) {
        for (const bool on : {true, false}) {
            g_state.alerts.Edit().status = {true, kind, title, L"", 0, ago + on, later, on};
            Shot(std::format("{}_{}", name, on ? "on" : "off").c_str(), IslandKind::Status);
        }
    }
    status("alert_bluetooth_short", Alerts::StatusKind::Bluetooth, L"Connected", L"AirPods Pro");
    status("alert_bluetooth_long", Alerts::StatusKind::Bluetooth, L"Connected", L"Somebody's Wireless Noise Canceling Headphones");
    g_state.alerts.Edit().output.name = L"Wireless Gaming Headset (Surround Sound Receiver)";
    Shot("alert_output_long", IslandKind::Output);
    g_state.alerts.Edit().capsLock.capsOn = false;
    Shot("alert_caps_lock_off", IslandKind::CapsLock);
    const Alerts::NotificationSnapshot before = g_state.alerts.Edit().notification;
    g_state.alerts.Edit().notification.count = 3;
    g_state.alerts.Edit().notification.title = L"A subject that goes on for longer than there is room";
    g_state.alerts.Edit().notification.body = L"The message is long too, so both of its lines have to end early";
    Shot("alert_notification_stack", IslandKind::Notification);
    g_state.alerts.Edit().notification = before;
    ToolsNow().alerts.push_back({false, 1, L"Reminder", L"Call the bank"});
    ToolsNow().alertShownAt = g_now;
    Shot("alert_reminder", IslandKind::ToolAlert);
    ToolsNow().alerts.clear();
}
void AddForecast() {
    Weather::Snapshot& w = g_state.weather.Edit();
    w.maxTempC = 15, w.minTempC = 7, w.sunriseMin = 7 * 60 + 34, w.sunsetMin = 19 * 60 + 8;   // Vancouver on March 10
    w.windKmph = 15, w.windFromDeg = 220, w.gustKmph = 28, w.precipMm = 0.0;
    w.feelsLike = {9.0f}, w.uvIndex = 4, w.humidityPct = 81, w.visibilityKm = 9, w.pressureHpa = 1024;
    const double uv[6] = {5, 7, 2, 0, 0, 0}, sight[6] = {10, 6, 4, 8, 11, 10};
    const int codes[6] = {116, 296, 308, 296, 113, 113};
    for (int i = 0; i < 6; ++i) {
        w.hours[i] = {.minutes = 720 + 180 * i, .code = codes[i], .tempC = 13.0 - i, .chanceRain = i < 4 ? 80 - 10 * i : 0, .chanceSnow = 0,
                      .precipMm = i < 4 ? 1.2 : 0.0, .windKmph = 15.0 + i, .gustKmph = 25.0 + i,
                      .uvIndex = uv[i], .humidityPct = 80.0 + 4 * (i % 4), .visibilityKm = sight[i], .pressureHpa = 1023.0 - 4 * i};
    }
    w.hourCount = 6;
}
void ALaptop() {
    g_state.system.Edit() = {.valid = true, .cpu = 23, .cpuGhz = 4.2f, .gpu = 61, .mem = 48, .disk = 7, .net = 12, .memUsedGB = 15.3, .memTotalGB = 32,
                      .gpuTempC = 58, .vramUsedGB = 5.1, .vramTotalGB = 8, .diskTempC = 41, .diskReadBps = 124e6, .diskWriteBps = 0.4e6,
                      .netDownBps = 3.2e6, .battery = 76, .charging = false, .batterySecondsLeft = 3 * 3600 + 1200,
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
                                          wave(50, 32, 5) / 70.0f * static_cast<float>(now.netDownBps), static_cast<float>(now.battery)}, wave(50, 32, 5) * 5.6e6f});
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
    audio.outputs.inUse.reported = L"a", audio.inputs.inUse.reported = L"m", audio.level.reported = 0.4f, devices.brightness.reported = 62;
}
// One that was open goes back among the others without a jump at the end, when its text is no longer drawn at another size.
void TheFiguresLandSoftly() {
    GoToTab(Tab::System);
    for (int stat = 1; stat <= 6; ++stat) {
        System::shown = stat;
        Shot(nullptr, Open());
        System::shown = 0;
        Shot(nullptr, Open(), std::nullopt, 32);              // nearly there: from here it only creeps
        Picture before = Capture();
        size_t most = 0;
        for (int i = 0; i < 30; ++i) {
            Shot(nullptr, Open(), std::nullopt, 1);
            Picture now = Capture();
            most = std::max(most, Different(before, now));
            before = std::move(now);
        }
        if (most > 800) ++g_failures, std::printf("  FAILED: figure %d jumps by %zu pixels as it lands\n", stat, most);
    }
}
// The pill widens for the rain that is coming a little after the text has changed, which must not run into its end.
void TheRainIsNeverCutOff() {
    IslandSprings springs;
    int cut = 0;
    for (int i = 0; i < 1100; ++i) {                          // both ways, more than once
        const Activity pill = SizeOf(IslandKind::Idle);
        g_now += 0.02;
        springs.Aim({pill.width, pill.height}, std::nullopt, g_size);
        springs.Step(0.02f);
        g_renderer->Render(g_state, g_shown, pill, springs.Beside(), springs.Side(), springs.Size().width, springs.Size().height, false, false, g_now);
        if (i < 260 || i % 2) continue;
        Picture now = Capture();
        uint8_t most = 0;
        for (UINT y = now.height / 2 - 14; y < now.height / 2 + 4; ++y) {
            for (UINT x = now.width - 28; x < now.width - 24; ++x) most = std::max(most, now.At(x, y)[1]);   // just inside its end, past the shadow
        }
        cut += most > 60;
    }
    if (cut) ++g_failures, std::printf("  FAILED: the rain runs into the end of the pill in %d frames\n", cut);
}
// Decimals that only one of two numbers has fade in and out where they belong, and count up from .00 to the end.
void DecimalsComeSmoothly() {
    const AppState before = g_state;
    GoToTab(Tab::Weather);
    g_shown.weatherFahrenheit = true;
    Weather::Snapshot& w = g_state.weather.Edit();
    for (auto& h : w.hours) h.precipMm = 0.0f;
    w.hours[0].precipMm = 0.57f * 25.4f, w.windKmph = 9 * 1.609f, w.lastUpdated += 1.0;
    Weather::mode = 1;
    Shot(nullptr, Open());
    const std::wstring& figure = g_renderer->weather_.wxFigure_;
    const std::wstring rain = figure;
    bool good = rain.find(L'.') != rain.npos;
    for (const int to : {2, 1, 2, 1}) {
        Weather::mode = to;
        float seen = to == 2 ? 1.0f : 0.0f, part = 0.0f;
        for (int i = 0; i < 45; ++i) {
            Shot(nullptr, Open(), std::nullopt, 1);
            const FigureUI::Decimals& d = g_renderer->weather_.wxDecimals_;
            const float now = to == 2 ? (d.Apart() ? d.Place().Goes() : 0.0f) : d.Place().Comes();
            good = good && std::fabs(now - seen) < 0.35f;                     // no digit pops up or away
            seen = now;
            const size_t point = figure.find(L'.');
            if (to == 2) good = good && point == figure.npos;
            if (to == 1 && point != figure.npos) {
                const float at = std::wcstof(figure.c_str() + point, nullptr);
                good = good && at >= part - 0.001f && at < part + 0.15f;       // from .00, up, and without a jump
                part = at;
            }
        }
        good = good && (to == 2 ? figure == L"9" : figure == rain);
    }
    if (!good) ++g_failures, std::printf("  FAILED: the decimals jump, at %ls\n", figure.c_str());
    g_shown.weatherFahrenheit = false;
    Weather::mode = 0;
    g_state = before;
}
// A number that gets wider waits for the unit that was after it: "9 km" on its way to "1,024 hPa".
void NoNumberRunsIntoTheUnitBefore() {
    const auto follow = [](const char* tab, int from, int to, const FigureUI::UnitPlace& unit, const std::wstring& figure) {
        const auto digits = [&] { return std::ranges::count_if(figure, [](wchar_t c) { return c >= L'0' && c <= L'9'; }); };
        const auto had = digits();
        const float was = unit.At();
        int bad = 0;
        for (int i = 0; i < 40; ++i) {
            Shot(nullptr, Open(), std::nullopt, 1);
            if (unit.Goes() > 0.05f && unit.Comes() < 1.0f) bad += digits() > had || unit.Before() > was + 0.5f;
        }
        if (bad) ++g_failures, std::printf("  FAILED: on the %s tab the unit is in the way for %d frames, from %d to %d\n", tab, bad, from, to);
    };
    GoToTab(Tab::Weather);
    Weather::mode = 0;
    Shot(nullptr, Open());
    for (int to = 1; to <= 6; ++to) {
        Weather::mode = to;
        follow("weather", to - 1, to, g_renderer->weather_.wxUnit_, g_renderer->weather_.wxFigure_);
        Shot(nullptr, Open());
    }
    Weather::mode = 0;
    GoToTab(Tab::System);
    System::shown = 1;
    Shot(nullptr, Open());
    for (int to = 2; to <= 6; ++to) {
        System::shown = to;
        follow("system", to - 1, to, g_renderer->system_.unitAt_, g_renderer->system_.figure_);
        Shot(nullptr, Open());
    }
    System::shown = 0;
}
// The date beside the clock, and how it gives way to the rain.
void TheDateOnTheClosedIsland() {
    const Settings shown = g_shown;
    g_shown.weather = g_shown.weatherInPill = true, g_shown.batteryInPill = PillBattery::On;
    g_state.alerts.Edit().battery = {76};
    g_state.weather.Edit().lastUpdated = g_now;
    g_shown.weatherRainNote = false;
    for (const auto& [name, where, white] : {std::tuple{"pill_clock_date", PillDate::Before, false}, {"pill_clock_date_after", PillDate::After, false}, {"pill_clock_date_white", PillDate::Before, true}}) {
        g_shown.dateInPill = where, g_shown.pillDateWhite = white;
        Shot(nullptr, IslandKind::Idle);
        Shot(name, IslandKind::Idle);
    }
    g_shown.pillDateWhite = false, g_shown.weatherRainNote = true;
    Shot(nullptr, IslandKind::Idle);
    Shot("pill_clock_date_rain", IslandKind::Idle);   // everything at once
    g_shown.dateInPill = PillDate::Off;
    Shot(nullptr, IslandKind::Idle);
    g_shown = shown;
    g_state.alerts.Edit().battery = {};
}
void TheFullTabs() {
    const Weather::Snapshot plain = g_state.weather.Edit();
    AddForecast();
    g_state.weather.Edit().lastUpdated = g_now;
    Shot("pill_clock_rain_soon", IslandKind::Idle);
    g_state.weather.Edit().lastUpdated = g_now - 3700.0;
    Shot("pill_clock_weather_old", IslandKind::Idle);      // the clock on its own
    g_state.weather.Edit().lastUpdated = g_now;
    g_now = 1997.0;
    Shot(nullptr, IslandKind::Idle);
    g_now = 1997.0;
    g_shown.batteryInPill = PillBattery::On;
    g_state.alerts.Edit().battery = {76};
    Shot("pill_clock_battery", IslandKind::Idle);
    g_now = 2002.0;
    g_state.alerts.Edit().battery = {64, true};
    Shot("pill_clock_battery_charging", IslandKind::Idle);
    g_state.alerts.Edit().battery = {38, false, true};
    g_now = 2002.0;
    Shot("pill_clock_battery_low_power", IslandKind::Idle);
    g_state.alerts.Edit().battery = {12};
    g_now = 2002.0;
    Shot("pill_clock_battery_low", IslandKind::Idle);
    g_state.alerts.Edit().battery = {};
    g_shown.batteryInPill = PillBattery::Off;
    g_now = 2005.6;   // the graphs further on go by it
    GoToTab(Tab::Weather);
    Shot("tab_weather_forecast", Open());
    g_shown.use24HourClock = true;
    Shot("tab_weather_24h", Open());
    g_shown.use24HourClock = false;
    Reading().city = L"San Francisco International";
    Shot("tab_weather_long_name", Open());
    Reading().city = L"Vancouver";
    // Picked in the settings: three tabs, in another order, and only one.
    g_shown.weatherTabs = {2, 0, 3};
    Shot("tab_weather_three_tabs", Open());
    g_shown.weatherTabs = {0};
    Shot("tab_weather_one_tab", Open());
    g_shown.weatherTabs = Settings{}.weatherTabs;
    static constexpr const char* kGraphs[] = {"tab_weather_precipitation", "tab_weather_wind", "tab_weather_uv", "tab_weather_humidity", "tab_weather_visibility", "tab_weather_pressure"};
    for (int i = 0; i < 6; ++i) {
        Weather::mode = 1 + i;
        Shot(kGraphs[i], Open());
    }
    Weather::mode = 2;                                    // the numbers count to the next page's as the graph bends
    Shot(nullptr, Open());
    Weather::mode = 4;
    for (const char* name : {"weather_counts_1", "weather_counts_2", "weather_counts_3"}) Shot(name, Open(), std::nullopt, 4);
    Shot(nullptr, Open());
    Weather::mode = 0;                                    // and to the temperature
    Shot("weather_counts_4", Open(), std::nullopt, 5);
    Weather::mode = 1;
    Shot(nullptr, Open());
    Weather::mode = 0;
    for (const char* name : {"weather_counts_11", "weather_counts_12", "weather_counts_13"}) Shot(name, Open(), std::nullopt, name[16] == '1' ? 3 : 7);
    Weather::mode = 5;
    Shot(nullptr, Open());
    Weather::mode = 6;                                    // through the thousands, and back down to a %
    for (const char* name : {"weather_counts_5", "weather_counts_6", "weather_counts_7"}) Shot(name, Open(), std::nullopt, 5);
    Shot(nullptr, Open());
    Weather::mode = 4;
    for (const char* name : {"weather_counts_8", "weather_counts_9", "weather_counts_10"}) Shot(name, Open(), std::nullopt, 5);
    for (const char* name : {"weather_counts_14", "weather_counts_15", "weather_counts_16"}) Shot(name, Open(), std::nullopt, 3);
    Weather::mode = 6;
    Shot(nullptr, Open());
    g_shown.weatherFeelsLike = g_shown.weatherFahrenheit = true;
    Shot("tab_weather_pressure_imperial", Open());
    Weather::mode = 1;
    Shot("tab_weather_precipitation_imperial", Open());
    g_shown.weatherFeelsLike = g_shown.weatherFahrenheit = false;
    for (auto& h : g_state.weather.Edit().hours) h.precipMm = 0, h.chanceRain = 0;
    Shot("tab_weather_precipitation_dry", Open());
    Weather::mode = 0;
    Reading() = {.requestFailed = true};
    Shot("tab_weather_failed", Open());
    // No answer for hours: the last reading stays with its age, without the hours that have passed.
    Reading() = plain;
    AddForecast();
    Reading().requestFailed = true, Reading().lastUpdated = g_now - 5.5 * 3600.0;
    for (auto& h : Reading().hours) h.minutes -= 300;
    Shot("tab_weather_old", Open());
    Weather::mode = 1;
    Shot("tab_weather_old_precipitation", Open());
    Weather::mode = 0;
    Reading().lastUpdated = g_now - 13 * 3600.0;   // too old
    Shot("tab_weather_too_old", Open());
    Reading() = plain;

    ALaptop();
    GoToTab(Tab::System);
    const char* names[] = {"all", "processor", "graphics", "memory", "disk", "network", "battery"};
    for (int i = 0; i <= 6; ++i) {
        System::shown = i;
        FillTheGraphs(63);
        if (i > 1) for (int k = 1; k <= 3; ++k) Shot(std::format("tab_system_to_{}_{}", names[i], k).c_str(), Open(), std::nullopt, 6);
        Shot(std::format("tab_system_{}", names[i]).c_str(), Open());
    }
    for (int k = 1; k <= 5; ++k) System::shown = 5, Shot(std::format("tab_system_battery_to_network_{}", k).c_str(), Open(), std::nullopt, 5);
    System::shown = 6;
    const System::Readings was = *g_state.system;
    g_state.system.Edit().charging = g_state.system.Edit().plugged = true;
    Shot("tab_system_battery_charging", Open());
    g_state.system.Edit() = was;
    g_state.system.Edit().saver = true, g_state.system.Edit().battery = 38, g_state.system.Edit().batterySecondsLeft = 5400;
    Shot("tab_system_battery_low_power", Open());
    g_state.system.Edit() = was;
    g_state.system.Edit().battery = 9, g_state.system.Edit().batterySecondsLeft = 1500;
    Shot("tab_system_battery_low", Open());
    g_state.system.Edit() = was;
    Shot(nullptr, Open());
    System::shown = 0;                                     // it goes back to its place among the others
    for (int k = 1; k <= 5; ++k) Shot(std::format("tab_system_closing_{}", k).c_str(), Open(), std::nullopt, 5);
    Shot(nullptr, Open());
    System::shown = 2;
    for (int k = 1; k <= 5; ++k) Shot(std::format("tab_system_opening_{}", k).c_str(), Open(), std::nullopt, 5);
    FillTheGraphs(6);
    Shot("tab_system_first_seconds", Open());
    System::shown = 0;
    {   // the first numbers come
        const double before = g_now;
        const System::Readings numbers = g_state.system.Edit();
        for (const int stat : {0, 2}) {
            System::shown = stat;
            g_state.system.Edit() = {.battery = numbers.battery};
            Shot(nullptr, Open());
            g_state.system.Edit() = numbers;
            for (int k = 1; k <= 4; ++k) Shot(std::format("tab_system_loads{}_{}", stat ? "_graphics" : "", k).c_str(), Open(), std::nullopt, 6);
        }
        System::shown = 0;
        g_now = before;   // the graphs go by it
    }
    Shot(nullptr, Open());
    System::shown = 1;                                     // the same words at both ends: they only move and grow
    for (int k = 1; k <= 5; ++k) Shot(std::format("tab_system_processor_opening_{}", k).c_str(), Open(), std::nullopt, 5);
    System::shown = 0;
    Shot(nullptr, Open());
    System::shown = 4;                                     // others: the one turns into the other on the way
    for (int k = 1; k <= 5; ++k) Shot(std::format("tab_system_disk_opening_{}", k).c_str(), Open(), std::nullopt, 5);
    System::shown = 0;
    g_state.system.Edit().disk = 0;                        // there is nothing in the bar at 0%, and nothing jumps out of it
    Shot(nullptr, Open());
    System::shown = 4;
    for (int k = 1; k <= 3; ++k) Shot(std::format("tab_system_empty_opening_{}", k).c_str(), Open(), std::nullopt, 2);
    g_state.system.Edit().disk = 80;                       // another reading on the way
    for (int k = 1; k <= 2; ++k) Shot(std::format("tab_system_changes_opening_{}", k).c_str(), Open(), std::nullopt, 3);
    System::shown = 0;                                     // and back again before it is open
    for (int k = 1; k <= 4; ++k) Shot(std::format("tab_system_turns_back_{}", k).c_str(), Open(), std::nullopt, 3);
    g_state.system.Edit().disk = 7;
    Shot(nullptr, Open());
    g_state.system.Edit().battery = -1;
    g_state.system.Edit().cpuName = L"Ultra 7 270K Plus", g_state.system.Edit().gpuName = L"RTX 5070 Ti", g_state.system.Edit().vramTotalGB = 16;
    Shot(nullptr, Open());
    Shot("tab_system_desktop", Open());
    System::shown = 5;                                     // 12% becomes 26 Mbps
    FillTheGraphs(63);
    for (int k = 1; k <= 5; ++k) Shot(std::format("tab_system_network_opening_{}", k).c_str(), Open(), std::nullopt, 5);
    System::shown = 0;
    Shot(nullptr, Open());
    g_state.system.Edit().cpu = g_state.system.Edit().gpu = g_state.system.Edit().mem = g_state.system.Edit().disk = g_state.system.Edit().net = 100;
    g_state.system.Edit().netDownBps = 1.17e8;
    g_state.system.Edit().memUsedGB = 127.9, g_state.system.Edit().memTotalGB = 128;
    Shot("tab_system_busy", Open());
    g_state.system.Edit().battery = 80;
    Shot("tab_system_busy_battery", Open());
    g_state.system.Edit() = {};

    AudioState& audio = g_state.audio.Edit();
    Devices::State& devices = g_state.devices.Edit();
    SomeDevices();
    GoToTab(Tab::Toggles);
    Shot("tab_toggles_on", Open());
    for (const int level : {0, 25, 78, 85, 100}) {   // the sun's rays grow with it, and the fill passes under the figures
        devices.brightness.reported = level;
        Shot(std::format("tab_toggles_brightness_{}", level).c_str(), Open());
    }
    devices.brightness.reported = 11, audio.level.reported = 0.0f;
    Shot("tab_toggles_low", Open());
    audio.level.reported = 1.0f, audio.muted.reported = true;
    Shot("tab_toggles_muted", Open());
    for (const auto& [id, name] : {std::pair{Devices::ToggleHit::kVolume, "tab_toggles_volume_hovered"}, {Devices::ToggleHit::kMute, "tab_toggles_speaker_hovered"},
                                   {Devices::ToggleHit::kSound, "tab_toggles_output_hovered"}, {Devices::ToggleHit::kMic, "tab_toggles_microphone_hovered"}}) {
        g_state.audio.Edit().muted.reported = false;
        g_store.pointer.hovered = Spot{HitKind::Toggle, id};
        Shot(name, Open());
    }
    g_store.pointer.hovered = Spot{};
    audio.level.reported = 0.4f, audio.muted.reported = false;
    Shot(nullptr, Open());
    devices.wifi.reported = devices.bluetooth.reported = 0, audio.micMuted.reported = 1, devices.wifiSignal = -1;
    for (int i = 1; i <= 2; ++i) Shot(std::format("tab_toggles_changing_{}", i).c_str(), Open(), std::nullopt, 4);
    Shot("tab_toggles_off", Open());
    audio = {};
    devices = {};

    GoToTab(Tab::Clock);
    for (int i = 0; i < 5; ++i) Shot(i < 4 ? nullptr : "tab_clock_at_rest", Open());   // the dots have gone
    ALaptop();
    if (!g_write && !g_readmes) TheFiguresLandSoftly();
    AddForecast();
    if (!g_write && !g_readmes) TheRainIsNeverCutOff(), NoNumberRunsIntoTheUnitBefore(), DecimalsComeSmoothly();
    TheDateOnTheClosedIsland();
}
void TheTabs() {
    for (const auto& [tab, name] : {std::pair{Tab::Clock, "tab_clock"}, {Tab::Calendar, "tab_calendar"}, {Tab::Weather, "tab_weather"},
                                    {Tab::Toggles, "tab_toggles"}, {Tab::Control, "tab_control"}, {Tab::System, "tab_system"}}) {
        GoToTab(tab);
        Shot(name, Open());
    }
}
// The 24-hour clock, wherever there is a time.
void TheTimesIn24Hours() {
    const Settings shown = g_shown;
    g_shown.use24HourClock = true;
    g_publishedSettings = std::make_shared<Settings>(g_shown);
    Shot("pill_clock_24h", IslandKind::Idle);
    GoToTab(Tab::Clock);
    Shot("tab_clock_24h", Open());
    g_shown = shown;
    g_publishedSettings = std::make_shared<Settings>(g_shown);
}
// The spinner while lyrics are looked up: it comes, goes round and makes way for them, also when it is only half there.
void LyricsLoading() {
    const Media::State media = *g_state.media;
    const Lyrics::State lyrics = *g_state.lyrics;
    g_state.media.Edit() = {.available = true, .title = L"A Song", .artist = L"Someone", .positionTicks = 500000000, .endTicks = 2000000000, .shuffleSupported = true};
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Media);
    g_state.lyrics.Edit() = {};
    Shot(nullptr, Open(IslandKind::Media));
    Media::g_ui.lyricsOpen = true;
    const auto steps = [](const char* name, int count) {
        for (int k = 1; k <= count; ++k) Shot(std::format("{}_{}", name, k).c_str(), Open(IslandKind::Media), std::nullopt, 4);
    };
    const Lyrics::State none;   // nothing was looked up yet: one that has none closes them
    Lyrics::State found = {.hasData = true, .synced = true, .matchedTitle = L"A Song", .matchedArtist = L"Someone"};
    found.lines = Lyrics::LyricsLines(std::vector<Lyrics::LyricsLine>{{0, L"The first line of the song"}, {40000, L"And then the second one"}, {90000, L"The last line"}});
    Shot(nullptr, Open(IslandKind::Media));
    g_state.lyrics.Edit().fetching = true;
    steps("lyrics_loading_comes", 5);
    Shot(nullptr, Open(IslandKind::Media));
    for (int k = 1; k <= 5; ++k) Shot(std::format("lyrics_loading_turns_{}", k).c_str(), Open(IslandKind::Media), std::nullopt, 20);
    g_state.lyrics.Edit() = found;
    steps("lyrics_loading_goes", 5);
    g_state.lyrics.Edit() = none;
    Shot(nullptr, Open(IslandKind::Media));
    g_state.lyrics.Edit().fetching = true;
    Shot("lyrics_loading_cut_short_1", Open(IslandKind::Media), std::nullopt, 9);
    g_state.lyrics.Edit() = found;
    Shot("lyrics_loading_cut_short_2", Open(IslandKind::Media), std::nullopt, 2);
    Shot("lyrics_loading_cut_short_3", Open(IslandKind::Media), std::nullopt, 5);
    g_reduceMotion = true;                                 // it is said in words where nothing may move
    g_state.lyrics.Edit() = none;
    g_state.lyrics.Edit().fetching = true;
    Shot("lyrics_loading_still", Open(IslandKind::Media));
    g_reduceMotion = false;
    Media::g_ui.lyricsOpen = false;
    g_state.media.Edit() = media;
    g_state.lyrics.Edit() = lyrics;
    g_store.tabs.mediaViewActive = false;
}

void Music() {
    const Settings shown = g_shown;
    g_state.media.Edit().available = true;
    g_state.media.Edit().title = L"A Song";
    g_state.media.Edit().artist = L"Someone";
    g_state.media.Edit().albumTitle = L"Album";
    g_state.media.Edit().endTicks = 2000000000;
    g_state.media.Edit().positionTicks = 500000000;
    g_store.tabs.mediaViewActive = true;
    Shot("pill_media", IslandKind::Media);
    GoToTab(Tab::Media);
    Shot("tab_media", Open(IslandKind::Media));
    Tools::StartTimer(Tools::ToolMs(300000), L"");
    Tools::ToggleTimer();
    ToolsNow().timer.left = Tools::ToolMs(299000);
    // The volume slider comes in as the buttons leave, and the other way round.
    const auto loud = g_state.audio.Edit();
    g_state.audio.Edit().level.reported = 0.6f;
    Shot(nullptr, Open(IslandKind::Media));
    g_store.pointer.hovered = Spot{HitKind::Transport, 5};
    for (const char* name : {"volume_opens_1", "volume_opens_2", "volume_opens_3", "volume_opens_4", "volume_opens_5"}) Shot(name, Open(IslandKind::Media), std::nullopt, 4);
    Shot("tab_media_volume", Open(IslandKind::Media));
    g_store.pointer.hovered = Spot{};
    Shot("volume_closes_1", Open(IslandKind::Media), std::nullopt, 27);
    Shot("volume_closes_2", Open(IslandKind::Media), std::nullopt, 4);
    g_state.audio.Edit() = loud;
    Shot(nullptr, Open(IslandKind::Media));
    // Lyrics: beside the player, under way, missing, and on the pill.
    const Media::State plain = g_state.media.Edit();
    g_state.media.Edit().shuffleSupported = g_state.media.Edit().repeatSupported = g_state.media.Edit().shuffle.reported = true;
    g_state.media.Edit().shuffleSupported = g_state.media.Edit().repeatSupported = false;
    g_state.media.Edit().sourceAppUserModelId = L"AppleInc.AppleMusicWin_nzyj5cx40ttqa!App";
    for (int i = 0; i < 2; ++i) Shot(nullptr, Open(IslandKind::Media));
    Shot("tab_media_apple_music", Open(IslandKind::Media));   // no shuffle or repeat, but lyrics
    g_state.media.Edit() = plain;
    g_state.media.Edit().shuffleSupported = g_state.media.Edit().repeatSupported = g_state.media.Edit().shuffle.reported = true;
    Shot(nullptr, Open(IslandKind::Media));
    Media::g_ui.lyricsOpen = true;
    g_state.lyrics.Edit().fetching = false;
    Shot("tab_media_no_lyrics", Open(IslandKind::Media));
    std::vector<Lyrics::LyricsLine> lines;
    for (const wchar_t* text : {L"The first line of the song", L"And then the second one", L"A third to sing along", L"The last line"}) {
        lines.push_back({.timeMs = 40000 + 6000 * static_cast<int64_t>(lines.size()), .text = text});
    }
    g_state.lyrics.Edit() = {.hasData = true, .synced = true, .matchedTitle = L"A Song", .matchedArtist = L"Someone", .lines = Lyrics::LyricsLines(std::move(lines))};
    Shot("tab_media_lyrics", Open(IslandKind::Media));
    g_store.pointer.hovered = Spot{HitKind::Transport, 5};               // the slider pushes the time bar aside too
    for (const char* name : {"lyrics_volume_opens_1", "lyrics_volume_opens_2", "lyrics_volume_opens_3"}) Shot(name, Open(IslandKind::Media), std::nullopt, 3);
    Shot("tab_media_lyrics_volume", Open(IslandKind::Media));
    g_store.pointer.hovered = Spot{};
    Shot(nullptr, Open(IslandKind::Media));
    Media::g_ui.lyricsOpen = false;
    Shot("tab_media_shuffle_on", Open(IslandKind::Media));
    Media::g_ui.lyricsOpen = true;                 // on the way there: the title and artist travel with the cover
    Shot("tab_media_to_lyrics_1", Open(IslandKind::Media), std::nullopt, 5);
    Shot("tab_media_to_lyrics_2", Open(IslandKind::Media), std::nullopt, 4);
    Shot(nullptr, Open(IslandKind::Media));
    Media::g_ui.lyricsOpen = false;                // and back
    Shot("tab_media_from_lyrics", Open(IslandKind::Media), std::nullopt, 7);
    Shot(nullptr, Open(IslandKind::Media));
    {
        const Media::State song = *g_state.media;
        g_state.media.Edit().title = L"A song whose title is a good deal longer than the player is wide";
        for (int i = 0; i < 4; ++i) Shot(nullptr, Open(IslandKind::Media));   // it scrolls by now
        Media::g_ui.lyricsOpen = true;
        Shot("tab_media_to_lyrics_long", Open(IslandKind::Media), std::nullopt, 7);
        g_state.media.Edit().title = L"The Next Song";                        // and another one starts on the way
        Shot("tab_media_to_lyrics_next", Open(IslandKind::Media), std::nullopt, 6);
        g_state.media.Edit().title = L"Nobody's Song";
        g_state.media.Edit().artist = L"";
        Shot("tab_media_lyrics_no_artist", Open(IslandKind::Media));
        g_state.media.Edit() = song;
        Media::g_ui.lyricsOpen = false;
        Shot(nullptr, Open(IslandKind::Media));
        g_state.media.Edit().title = L"A site is playing media";
        g_state.media.Edit().artist = L"";
        Shot("tab_media_no_artist", Open(IslandKind::Media));
        // Another source: its times come in as the old ones go, with the title and the cover.
        g_state.media.Edit().sourceAppUserModelId = L"Another.App";
        g_state.media.Edit().title = L"Another Song";
        g_state.media.Edit().endTicks = 4000000000LL;
        Shot("tab_media_other_source", Open(IslandKind::Media), std::nullopt, 6);
        g_state.media.Edit() = song;
        Shot(nullptr, Open(IslandKind::Media));
    }
    {
        const Media::State song = *g_state.media;        // only the artist is too long: its soft ends stay off the title
        g_state.media.Edit().title = L"Blackhole";
        g_state.media.Edit().artist = L"Architects \u2014 The Sky, The Earth & All Between";
        for (int i = 0; i < 4; ++i) Shot(nullptr, Open(IslandKind::Media));
        Shot("tab_media_long_artist", Open(IslandKind::Media));
        g_state.media.Edit() = song;
        Shot(nullptr, Open(IslandKind::Media));
    }
    Shot("tab_media_shuffle_on", Open(IslandKind::Media));
    Shot("pill_media_lyrics", IslandKind::Media);
    Media::g_ui.lyricsOpen = true;                        // the lyrics fade in where they belong
    Moves("open_media_lyrics", SizeOf(IslandKind::Media), Open(IslandKind::Media), std::nullopt, {3, 6, 9, 14, 24});
    Moves("close_media_lyrics", Open(IslandKind::Media), SizeOf(IslandKind::Media), std::nullopt, {4, 8, 12});
    Media::g_ui.lyricsOpen = false;
    const Lyrics::State sung = *g_state.lyrics;          // a stretch without singing
    g_state.media.Edit().title = g_state.lyrics.Edit().matchedTitle = L"Another Song";
    g_state.lyrics.Edit().lines = Lyrics::LyricsLines(std::vector<Lyrics::LyricsLine>{{0, L"One line before"}, {40000, L""}, {90000, L"And one line after"}});
    Shot("pill_media_lyrics_note", IslandKind::Media);
    Media::g_ui.lyricsOpen = true;
    g_state.media.Edit().title = g_state.lyrics.Edit().matchedTitle = L"A Wordy Song";
    g_state.lyrics.Edit().lines = Lyrics::LyricsLines(std::vector<Lyrics::LyricsLine>{{40000, L"A line that is long enough to need a second row once there is room for the lyrics"}, {60000, L"And the next"}});
    Moves("open_media_lyrics_long", SizeOf(IslandKind::Media), Open(IslandKind::Media), std::nullopt, {3, 6, 9, 14, 24});
    Shot("tab_media_lyrics_long", Open(IslandKind::Media));
    g_state.media.Edit().title = g_state.lyrics.Edit().matchedTitle = L"Another Song";
    g_state.lyrics.Edit().lines = Lyrics::LyricsLines(std::vector<Lyrics::LyricsLine>{{0, L"One line before"}, {40000, L""}, {90000, L"And one line after"}});
    Shot("tab_media_lyrics_note", Open(IslandKind::Media));
    {   // without times they scroll
        std::vector<Lyrics::LyricsLine> plain;
        for (int i = 1; i <= 14; ++i) plain.push_back({-1, std::format(L"Line {} of the words", i)});
        g_state.media.Edit().title = g_state.lyrics.Edit().matchedTitle = L"A Song Without Times";
        g_state.lyrics.Edit().lines = Lyrics::LyricsLines(std::move(plain));
        g_state.lyrics.Edit().synced = false;
        Shot("tab_media_lyrics_plain", Open(IslandKind::Media));
        Lyrics::g_plainScroll.By(90.0f);
        Shot("tab_media_lyrics_plain_scrolled", Open(IslandKind::Media));
        Lyrics::g_plainScroll.By(9000.0f);
        Shot("tab_media_lyrics_plain_end", Open(IslandKind::Media));
        g_state.lyrics.Edit().synced = true;
    }
    Media::g_ui.lyricsOpen = false;
    Shot(nullptr, Open(IslandKind::Media));
    g_state.lyrics.Edit() = sung;
    g_state.media.Edit().title = L"A Song";
    Shot(nullptr, IslandKind::Media);
    g_state.media.Edit().songStartedAt = g_now;
    Shot("pill_media_lyrics_title", IslandKind::Media);
    for (int i = 0; i < 3; ++i) Shot(nullptr, IslandKind::Media);
    Shot("pill_media_lyrics", IslandKind::Media);         // and on to the lyrics
    g_shown.collapsedLyrics = false;
    g_state.media.Edit().songStartedAt = g_now;
    Shot("pill_media_title", IslandKind::Media);
    g_state.media.Edit().songStartedAt = 1e9;             // the title stays up
    Moves("open_media_title", SizeOf(IslandKind::Media), Open(IslandKind::Media), std::nullopt, {3, 6, 9, 14});
    Moves("close_media_title", Open(IslandKind::Media), SizeOf(IslandKind::Media), std::nullopt, {4, 8, 12});
    GoToTab(Tab::Calendar);                               // from another page, all of the pill rides along with its middle
    Moves("close_calendar_music", Open(IslandKind::Media), SizeOf(IslandKind::Media), std::nullopt, {10, 12, 14, 16, 20});
    GoToTab(Tab::Media);
    g_state.media.Edit().songStartedAt = g_now;
    g_shown.mediaPillClock = !g_shown.mediaPillClock;
    ClockTurns("media_clock_comes", {5, 9, 13, 18});
    Shot(nullptr, IslandKind::Media);
    Shot("pill_media_title_clock", IslandKind::Media);
    g_shown.mediaPillClock = !g_shown.mediaPillClock;
    ClockTurns("media_clock_goes", {5, 9, 13, 18});
    Shot(nullptr, IslandKind::Media);
    g_state.media.Edit().title = L"A video whose title is a good deal longer than the pill is wide";
    g_state.media.Edit().songStartedAt = g_now;
    Shot("pill_media_title_long", IslandKind::Media);
    for (int i = 0; i < 6; ++i) Shot(nullptr, IslandKind::Media);
    Shot("pill_media_title_gone", IslandKind::Media);
    g_shown.mediaPillClock = !g_shown.mediaPillClock;
    Shot(nullptr, IslandKind::Media);
    Shot("pill_media_clock", IslandKind::Media);          // the clock, the cover and the waveform, close together
    g_shown.mediaPillClock = !g_shown.mediaPillClock;
    Shot(nullptr, IslandKind::Media);
    g_shown.collapsedLyrics = true;                       // nor does it stay when there are no lyrics
    const Lyrics::State found = *g_state.lyrics;
    g_state.lyrics.Edit() = {};
    Shot("pill_media_title_gone", IslandKind::Media);
    g_shown.keepPillTitle = true;
    Shot("pill_media_title_long", IslandKind::Media);     // unless it is asked to
    g_shown.keepPillTitle = false;
    g_state.lyrics.Edit() = found;
    g_state.media.Edit().title = L"A Song";
    g_state.media.Edit().songStartedAt = -1.0;
    g_shown = shown;
    g_state.lyrics.Edit() = {};
    g_state.media.Edit() = plain;
    // Beside an alert, with every setting that makes the pill wider.
    g_shown.mediaPillClock = g_shown.collapsedLyrics = true;
    ToolsNow().alerts.push_back({true, 0, L"Timer", L"5:00 is up"});
    Shot("pills_alert_and_media", SizeOf(IslandKind::ToolAlert), SizeOf(IslandKind::Media, true));
    const Tab tab = CurrentTab(g_shown);
    Media::g_ui.idle = true;   // paused for long: the clock, on the tab the island goes to by then
    GoToTab(Tab::Clock);
    Shot("pills_alert_and_idle_media", SizeOf(IslandKind::ToolAlert), SizeOf(IslandKind::Media, true));
    Media::g_ui.idle = false;
    GoToTab(tab);
    ToolsNow().alerts.clear();
    g_shown = shown;
    Shot(nullptr, IslandKind::Media);   // until the clock has gone from it
    Activity media = SizeOf(IslandKind::Media), timer = SizeOf(IslandKind::ToolLive, true);
    timer.height = media.height;
    Shot("pills_media_and_paused_timer", media, timer);
    Tools::ToggleTimer();
    g_eachFrame = [] { ToolsNow().timer.endsAt = Tools::ToolClock::now() + Tools::ToolMs(83900); };
    Shot("pills_media_and_timer", media, timer);
    Tools::ResetTimer();
    g_eachFrame = nullptr;
    Tools::ToggleStopwatch();
    g_eachFrame = [] { ToolsNow().stopwatch.startedAt = Tools::ToolClock::now() - Tools::ToolMs(83100); };
    Shot("pills_media_and_stopwatch", media, timer);
    const Tab playing = CurrentTab(g_shown);
    GoToTab(Tab::Control);
    Tools::g_ui.page = Tools::ToolPage::kStopwatch;
    Moves("open_stopwatch", SizeOf(IslandKind::Idle), Open(), timer, {3, 6, 9, 14});
    Moves("close_stopwatch", Open(), SizeOf(IslandKind::Idle), timer, {6, 10, 14, 20});
    Tools::g_ui.page = 0;
    GoToTab(playing);
    g_eachFrame = nullptr;
    Moves("alert_comes", SizeOf(IslandKind::Idle), SizeOf(IslandKind::Notification), std::nullopt, {4, 9, 14, 20});
    g_shown.batteryInPill = PillBattery::On;
    const auto battery = [&](const char* name, Alerts::StatusKind kind, const wchar_t* title, const wchar_t* detail, int percent) {
        const Alerts::StatusSnapshot was = g_state.alerts->status;
        g_state.alerts.Edit().battery = {.percent = percent, .plugged = kind == Alerts::StatusKind::Charging, .saver = kind == Alerts::StatusKind::LowPower};
        g_state.alerts.Edit().status = {true, kind, title, detail, percent, NowSeconds() - 20, 1e9};
        Moves(std::format("{}_comes", name).c_str(), SizeOf(IslandKind::Idle), SizeOf(IslandKind::Status), std::nullopt, {4, 9, 14, 20});
        Moves(std::format("{}_goes", name).c_str(), SizeOf(IslandKind::Status), SizeOf(IslandKind::Idle), std::nullopt, {4, 9, 14, 20});
        g_state.alerts.Edit().status = was;
        g_state.alerts.Edit().battery = {};
    };
    battery("battery_charging", Alerts::StatusKind::Charging, L"Charging", L"64%", 64);
    battery("battery_low", Alerts::StatusKind::BatteryLow, L"20% Battery", L"Click for battery settings", 20);
    battery("battery_low_power", Alerts::StatusKind::LowPower, L"20% Battery", L"Low power mode on", 20);
    g_shown.batteryInPill = PillBattery::Off;
    g_renderer->idle_.batterySlot_.Gone();   // it has been off for a while
    battery("battery_from_clock", Alerts::StatusKind::Charging, L"Charging", L"64%", 64);
    Moves("alert_goes", SizeOf(IslandKind::Notification), SizeOf(IslandKind::Idle), std::nullopt, {4, 9, 14, 20});
    Tools::ToggleStopwatch();
    ToolsNow().stopwatch.banked = Tools::ToolMs(83100);
    Shot("pills_media_and_paused_stopwatch", media, timer);
    ToolsNow().stopwatch.banked = Tools::ToolMs(3599990);
    Shot("pills_media_and_stopwatch_long", media, timer);
    ToolsNow().stopwatch.banked = Tools::ToolMs(36083450);
    Shot("pills_media_and_stopwatch_hours", media, timer);
    ToolsNow().stopwatch = {};
    g_state.media.Edit() = {};
    g_store.tabs.mediaViewActive = false;
    LyricsLoading();
}
void TheTools() {
    GoToTab(Tab::Control);
    auto page = [&](const char* name, int which, int hovered = -1) {
        Tools::g_ui.page = which;
        g_store.pointer.hovered = Spot{HitKind::Tool, hovered};
        Shot(name, Open());
        g_store.pointer.hovered = Spot{};
    };
    const auto turns = [&](const char* name, int which) {   // three pictures on the way there
        Tools::g_ui.page = which;
        for (int i = 1; i <= 3; ++i) Shot(std::format("{}_{}", name, i).c_str(), Open(), std::nullopt, 3);
        Shot(nullptr, Open());
    };
    turns("tool_stopwatch_opens", Tools::ToolPage::kStopwatch);
    turns("tool_stopwatch_closes", Tools::ToolPage::kGrid);
    page("tool_timer", Tools::ToolPage::kTimer, Tools::ToolHit::kPresetFirst + 1);
    Tools::SetTimerMinutes(30.0f);                        // the ruler has slid along
    page("tool_timer_30", Tools::ToolPage::kTimer, Tools::ToolHit::kDial);
    Tools::SetTimerMinutes(42.0f);
    g_store.keys.browsing = true;
    g_store.keys.on = Spot{HitKind::Tool, Tools::ToolHit::kCustom};
    page("keys_timer_custom", Tools::ToolPage::kTimer);
    g_store.keys.browsing = false;
    Tools::StartTimer(Tools::ToolMs(300000), L"Tea");
    g_eachFrame = [] { ToolsNow().timer.endsAt = Tools::ToolClock::now() + Tools::ToolMs(200900); };
    page("tool_timer_running", Tools::ToolPage::kTimer);
    g_eachFrame = nullptr;
    ToolsNow().timer.message = L"Take the sourdough out of the oven";
    Tools::ToggleTimer();
    ToolsNow().timer.left = Tools::ToolMs(200000);
    page("tool_timer_paused", Tools::ToolPage::kTimer);
    Tools::ToggleStopwatch();
    ToolsNow().stopwatch.banked = Tools::ToolMs(83400);
    ToolsNow().stopwatch.running = false;
    ToolsNow().stopwatch.stoppedAt = Tools::ToolClock::now();
    page("tab_control_busy", Tools::ToolPage::kGrid);
    ToolsNow().stopwatch = {};
    Tools::ResetTimer();
    ToolsNow().stopwatch.laps = {Tools::ToolMs(19470), Tools::ToolMs(41780), Tools::ToolMs(60640)};
    ToolsNow().stopwatch.banked = Tools::ToolMs(83270);
    ToolsNow().stopwatch.stoppedAt = Tools::ToolClock::now();
    page("tool_stopwatch", Tools::ToolPage::kStopwatch);
    g_eachFrame = [] { ToolsNow().stopwatch.startedAt = Tools::ToolClock::now(); };
    ToolsNow().stopwatch.running = true;
    page("tool_stopwatch_running", Tools::ToolPage::kStopwatch);
    g_eachFrame = nullptr;
    ToolsNow().stopwatch.running = false;
    ToolsNow().stopwatch.banked = Tools::ToolMs(36083450);
    page("tool_stopwatch_hours", Tools::ToolPage::kStopwatch);
    ToolsNow().stopwatch.laps = {Tools::ToolMs(20000), Tools::ToolMs(95000), Tools::ToolMs(4000000), Tools::ToolMs(4100000), Tools::ToolMs(4123000), Tools::ToolMs(4200000)};
    ToolsNow().stopwatch.banked = Tools::ToolMs(4208100);
    Tools::g_ui.lapScroll = {.target = 26.5f};
    page("tool_stopwatch_many", Tools::ToolPage::kStopwatch);
    Tools::g_ui.lapScroll = {};
    ToolsNow().stopwatch = {};
    page("tool_stopwatch_ready", Tools::ToolPage::kStopwatch);
    ToolsNow().stopwatch = {};
    Tools::OpenTimerForm();
    Tools::g_form.message.Set(L"Tea");
    page("tool_timer_form", Tools::ToolPage::kTimerForm);
    page("tool_timer_form_hovered", Tools::ToolPage::kTimerForm, Tools::ToolHit::kFieldSeconds);
    Shot(nullptr, Open());
    IslandKeys::active = true;
    Tools::g_form.focus = Tools::ToolHit::kFieldMinutes;
    page("tool_timer_form_focus", Tools::ToolPage::kTimerForm);
    IslandKeys::active = false;
    page("tool_reminders_none", Tools::ToolPage::kReminders);
    g_store.keys.browsing = true;   // the light on a pill is as round as the pill
    g_store.keys.on = Spot{HitKind::Tool, Tools::ToolHit::kReminderNew};
    page("keys_new_reminder", Tools::ToolPage::kReminders);
    g_store.keys.browsing = false;
    g_store.keys.on = Spot{};
    Shot(nullptr, Open());
    for (int i = 0; i < 3; ++i) ToolsNow().reminders.push_back({i + 1, UnixNowSeconds() + 86400 * (i + 1), i == 2 ? L"" : i ? L"Pick up the parcel from the post office" : L"Call the bank"});
    page("tab_control_next_up", Tools::ToolPage::kGrid, Tools::ToolHit::kReminders);
    page("tool_reminders", Tools::ToolPage::kReminders, Tools::ToolHit::kReminderFirst + 1);
    Shot(nullptr, Open());
    ToolsNow().reminders[1].tickedAt = g_now;   // cleared: it can come back for a moment
    ToolsNow().reminders[1].removed = true;
    Shot("tool_reminders_cleared", Open());
    ToolsNow().reminders[1].tickedAt = 0.0;
    ToolsNow().reminders[1].removed = false;
    page("tool_reminders_tick_hovered", Tools::ToolPage::kReminders, Tools::ToolHit::kReminderTick + 1);
    Shot(nullptr, Open());
    ToolsNow().reminders[1].tickedAt = g_now;
    Shot("tool_reminders_ticking", Open(), std::nullopt, 4);
    Shot("tool_reminders_ticked", Open());
    ToolsNow().reminders[1].tickedAt = 0.0;
    Shot("tool_reminders_unticking", Open(), std::nullopt, 4);
    GoToTab(Tab::Calendar);
    Shot(nullptr, Open());
    ToolsNow().reminders[1].tickedAt = g_now - 1.0;
    Shot("tab_calendar_reminders", Open());
    g_store.keys.browsing = true;
    g_store.keys.on = Spot{HitKind::Tool, Tools::ToolHit::kUpcoming};
    Shot("keys_calendar", Open());
    g_store.keys.browsing = false;
    ToolsNow().reminders.resize(2);
    ToolsNow().reminders[1].tickedAt = 0.0;
    Shot("tab_calendar_two_reminders", Open());
    ToolsNow().reminders.resize(1);
    Shot("tab_calendar_one_reminder", Open());
    g_store.pointer.hovered = Spot{HitKind::Tool, Tools::ToolHit::kUpcoming};
    Shot("tab_calendar_reminder_hovered", Open());
    g_store.pointer.hovered = Spot{};
    GoToTab(Tab::Control);
    ToolsNow().reminders = {{1, UnixNowSeconds() + 86400, L"Call the bank"},
                            {.id = 2, .dueUnix = UnixNowSeconds() + 86400 * 2, .message = L"Take out the bins"},
                            {3, UnixNowSeconds() + 86400 * 3, L""}};
    g_store.keys.browsing = true;
    g_store.keys.on = Spot{HitKind::Tool, Tools::ToolHit::kReminderFirst + 1};
    page("keys_reminder", Tools::ToolPage::kReminders);
    g_store.keys.browsing = false;
    Shot(nullptr, Open());
    page("tool_reminders_back", Tools::ToolPage::kReminders, Tools::ToolHit::kBack);
    {
        const std::vector<Tools::Reminder> kept = ToolsNow().reminders;
        ToolsNow().reminders[0].message = L"Take the sourdough out of the oven before it burns";
        ToolsNow().reminders[0].dueUnix = UnixNowSeconds() + 1500;
        page("tool_reminders_soon", Tools::ToolPage::kReminders, Tools::ToolHit::kReminderFirst);
        GoToTab(Tab::Calendar);
        Shot(nullptr, Open());
        Shot("tab_calendar_reminder_soon", Open());
        g_store.pointer.hovered = Spot{HitKind::Tool, Tools::ToolHit::kUpcoming + 1};
        Shot("tab_calendar_three_reminders_hovered", Open());
        g_store.pointer.hovered = Spot{};
        GoToTab(Tab::Control);
        Shot(nullptr, Open());
        ToolsNow().reminders[0].tickedAt = g_now;
        Shot("tool_reminders_next_ticked", Open());
        ToolsNow().reminders[0].tickedAt = 0.0;
        for (int i = 0; i < 5; ++i) ToolsNow().reminders.push_back({10 + i, UnixNowSeconds() + 86400 * (4 + i), std::format(L"Errand {}", i + 1)});
        for (int i = 0; i < 30; ++i) Shot(nullptr, Open(), std::nullopt, 1);
        Tools::g_ui.reminderScroll.By(76.0f);
        for (int i = 0; i < 60; ++i) Shot(i < 59 ? nullptr : "tool_reminders_many", Open(), std::nullopt, 1);
        Tools::g_ui.reminderScroll = {};
        ToolsNow().reminders.resize(1);
        for (int i = 0; i < 3; ++i) Shot(i < 2 ? nullptr : "tool_reminders_one", Open());
        ToolsNow().reminders = kept;
        Shot(nullptr, Open());
    }
    g_shown.use24HourClock = true;
    Tools::g_form.hours.Set(L"09");
    Tools::g_form.minutes.Set(L"30");
    Tools::g_form.day = AddDays(Tools::Today(), 1), Tools::g_form.dayPicked = true;
    Tools::g_form.reminderId = 2;
    Tools::g_form.message.Set(L"Call the bank");
    page("tool_reminder_form", Tools::ToolPage::kReminderForm, Tools::ToolHit::kDelete);
    // Focus goes from field to field, and another day comes in from the side it lies on.
    IslandKeys::active = true;
    Tools::g_form.focus = Tools::ToolHit::kFieldHours;
    page("tool_reminder_focus", Tools::ToolPage::kReminderForm);
    Tools::g_form.focus = Tools::ToolHit::kDelete;
    Shot("keys_delete", Open());
    {   // a long name, from its start and with the caret in the middle of it
        const auto kept = Tools::g_form.message;
        Tools::g_form.message.Set(L"Take the sourdough out of the oven before it burns");
        Shot("tool_reminder_long_name", Open());
        Tools::g_form.focus = Tools::ToolHit::kFieldMessage;
        Tools::g_form.message.MoveTo(24, false);
        Tools::g_form.message.scroll = 60.0f;
        g_eachFrame = [] { Tools::g_form.caretAt = g_now; };
        Shot("tool_reminder_long_name_typing", Open());
        g_eachFrame = nullptr;
        Tools::g_form.message = kept;
    }
    Tools::g_form.focus = Tools::ToolHit::kFieldHours;
    Shot(nullptr, Open());
    Tools::g_form.focus = Tools::ToolHit::kDayLabel;
    Shot("tool_reminder_focus_changes", Open(), std::nullopt, 5);
    Shot("tool_reminder_focus_day", Open());
    Tools::g_form.day = AddDays(Tools::Today(), 2);
    Shot("tool_reminder_next_day", Open(), std::nullopt, 5);
    Shot(nullptr, Open());
    Tools::g_form.day = AddDays(Tools::Today(), 1);
    Shot("tool_reminder_day_before", Open(), std::nullopt, 5);
    Shot(nullptr, Open());
    Tools::g_form.focus = 0;
    IslandKeys::active = false;
    g_shown.use24HourClock = false;   // picked in the calendar, on a 12-hour clock, and a new one
    Tools::g_form.reminderId = 0;
    Tools::g_form.day = AddDays(Tools::Today(), 30);
    Tools::g_form.message.Set(L"");
    page("tool_reminder_other_day", Tools::ToolPage::kReminderForm, Tools::ToolHit::kDayRow + 1);
    Tools::g_form.day = Tools::Today();
    Tools::g_form.hours.Set(L"1");
    page("tool_reminder_late", Tools::ToolPage::kReminderForm);
    Tools::g_form.day = AddDays(Tools::Today(), 1);
    Tools::g_form.picking = Tools::g_form.day;
    page("tool_date", Tools::ToolPage::kDatePicker, Tools::ToolHit::kMonthNext);
    IslandKeys::active = true;
    Tools::g_form.pickerFocus = Tools::ToolHit::kMonthToday;
    page("keys_date", Tools::ToolPage::kDatePicker);
    IslandKeys::active = false;
    Shot(nullptr, Open());
    Tools::MovePickerMonth(1);
    Shot("tool_date_next_month", Open(), std::nullopt, 4);
    Shot(nullptr, Open());
    Tools::MovePickerMonth(-1);
    Shot("tool_date_month_before", Open(), std::nullopt, 4);
    Tools::g_form.picking = {2027, 1, 0, 20, 0, 0, 0, 0};   // six weeks, in another year
    Tools::g_form.pickingByKeys = true;
    Shot(nullptr, Open());
    Shot("tool_date_another_year", Open());
    Tools::g_form.pickingByKeys = false;
    Tools::g_ui.page = 0;
    ToolsNow().alerts.push_back({true, 0, L"Timer", L"5:00 is up"});
    ToolsNow().alertShownAt = g_now;
    Shot("pill_timer_is_up", IslandKind::ToolAlert);
    ToolsNow().alerts = {{false, 1, L"Reminder", L"Call the bank"}};
    Shot("pill_reminder_is_due", IslandKind::ToolAlert);
    ToolsNow().alerts.clear();
    g_store.keys.browsing = true;
    g_store.keys.on = Spot{HitKind::Tool, Tools::ToolHit::kTimer};
    page("keys_card", Tools::ToolPage::kGrid);
    g_store.keys.on = Spot{HitKind::Tool, Tools::ToolHit::kTimerStart};
    page("keys_card_button", Tools::ToolPage::kGrid);
    g_store.keys.browsing = false;
}

// A cover with thin rings and lines, which flicker and break up when it is made small carelessly.
PixelsRef FineCover(D2D1_COLOR_F paper, D2D1_COLOR_F ink) {
    constexpr int kSide = static_cast<int>(kCoverSide);
    BitmapPixels p{.width = kCoverSide, .height = kCoverSide};
    for (int y = 0; y < kSide; ++y) {
        for (int x = 0; x < kSide; ++x) {
            const float d = std::hypot(x - kSide * 0.5f, y - kSide * 0.4f);
            const bool on = y < 300 ? std::fmod(d, 24.0f) < 5.0f && d < 130.0f : x > 40 && x < 344 && y % 24 < 6;
            const D2D1_COLOR_F& c = on ? ink : paper;
            for (float v : {c.b, c.g, c.r, 1.0f}) p.bgra.push_back(static_cast<uint8_t>(v * 255.0f + 0.5f));
        }
    }
    p.generation = ++g_artGenerationCounter;
    p.colors = SampleCoverColors(p);
    return PixelsRef(std::move(p));
}
void Covers() {
    g_state.media.Edit() = {.available = true, .playing = {true}, .title = L"A Song", .artist = L"Someone", .endTicks = 2000000000, .positionTicks = 500000000};
    g_state.media.Edit().art = FineCover(D2D1::ColorF(0.12f, 0.25f, 0.62f), D2D1::ColorF(1.0f, 0.82f, 0.35f));
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Media);
    Shot("pill_cover", IslandKind::Media);
    Moves("cover_opening", SizeOf(IslandKind::Media), Open(IslandKind::Media), std::nullopt, {6, 12});
    Shot("tab_media_cover", Open(IslandKind::Media));
    g_state.media.Edit().art = FineCover(D2D1::ColorF(0.86f, 0.30f, 0.22f), D2D1::ColorF(0.98f, 0.95f, 0.88f));
    Shot("tab_media_cover_changes", Open(IslandKind::Media), std::nullopt, 6);
    // The light on what Tab has reached.
    g_state.media.Edit().seekSupported = g_state.media.Edit().shuffleSupported = g_state.media.Edit().repeatSupported = true;
    g_store.keys.browsing = true;
    const auto keys = [](const char* name, HitKind kind, int index) {
        g_store.keys.on = Spot{kind, index};
        Shot(name, Open(IslandKind::Media));
    };
    keys("keys_timeline", HitKind::Scrubber, 0);
    keys("keys_play", HitKind::Transport, 1);
    keys("keys_next", HitKind::Transport, 2);
    keys("keys_shuffle", HitKind::Transport, static_cast<int>(Media::Button::Shuffle));
    keys("keys_speaker", HitKind::Transport, kSpeaker);
    g_store.keys.browsing = false;
    g_store.keys.on = Spot{};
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
// What only the readmes show (see kReadmePictures). The song, the band, the words, and the message are made up.
void TheReadmes() {
    if (!g_readmes) return;
    g_shown.batteryInPill = PillBattery::On;
    g_state.alerts.Edit().battery = {.percent = 76};
    for (int i = 0; i < 3; ++i) Shot(i < 2 ? nullptr : "readme_closed_clock", IslandKind::Idle);
    const int64_t now = UnixNowSeconds(), day = 86400, hour = 3600;
    ToolsNow().reminders = {{1, now + day, L"Call the bank"},
                            {.id = 2, .dueUnix = now + 2 * day - 2 * hour, .message = L"Take out the bins"},
                            {3, now + 3 * day + 7 * hour, L"Water the plants"}};
    GoToTab(Tab::Calendar);
    Shot("readme_calendar", Open());
    g_shown.zones = FindZones(L"Tokyo, London");
    GoToTab(Tab::Clock);
    Shot("readme_clock", Open());
    GoToTab(Tab::Control);
    Tools::StartTimer(Tools::ToolMs(300000), L"Tea");
    g_eachFrame = [] { ToolsNow().timer.endsAt = Tools::ToolClock::now() + Tools::ToolMs(200900); };
    Shot("readme_control", Open());
    Tools::g_ui.page = Tools::ToolPage::kReminders;
    Shot("readme_reminders", Open());
    g_eachFrame = nullptr;
}
// The moving pictures in the readmes, on the island's own springs. Each frame, 50 a second, goes in the film's folder in
// %TEMP%\island-films, and build/build.py joins them.
class Film {
   public:
    // As large as an island of `width` x `height` with its shadow.
    Film(const wchar_t* name, float width, float height) : width_(Even(width)), height_(Even(height)) {
        wchar_t temp[MAX_PATH];
        GetTempPathW(MAX_PATH, temp);
        folder_ = std::wstring(temp) + L"island-films\\";
        CreateDirectoryW(folder_.c_str(), nullptr);
        folder_ += std::wstring(name) + L"\\";
        CreateDirectoryW(folder_.c_str(), nullptr);
    }
    // What is on screen before the film starts.
    void StartOn(const Activity& at) { for (int i = 0; i < kBefore; ++i) Step(at); }
    static constexpr int kBefore = 250;   // long enough for the dots of the tabs to have gone
    std::optional<Activity> side;         // the small pill beside it
    int loop = 0;                         // its frames, for a waveform that starts over smoothly
    bool noDots = false;                  // the dots of the tabs stay away
    std::function<Picture(const Picture&)> dress;   // what is around the island
    void Settle(const Activity& at) { for (int i = 0; i < 60; ++i) Step(at); }
    void Roll(const Activity& to, int frames) {
        for (int i = 0; i < frames; ++i) {
            Step(to);
            if (!Save(std::format(L"{}{:04}.png", folder_, frame_++), dress ? dress(InPlace(CaptureWindow())) : InPlace(CaptureWindow()))) ++g_failures;
        }
    }

   private:
    static UINT Even(float side) { return (static_cast<UINT>(side * g_size) + 48) & ~1u; }
    void Step(const Activity& at) {
        if (g_eachFrame) g_eachFrame();
        g_state.tools = StateStore::app.tools;
        g_now += 0.02;
        for (int i = 0; i < kSpectrumBands; ++i) {         // as if music were playing
            const float t = 0.02f * static_cast<float>(steps_), at = static_cast<float>(i);
            const auto pace = [&](float speed) {           // whole waves in a film that starts over, so that they meet
                const float whole = loop > 0 ? 6.2831853f / (0.02f * static_cast<float>(loop)) : 0.0f;
                return whole > 0.0f ? std::round(speed / whole) * whole : speed;
            };
            const float beat = std::pow(0.5f + 0.5f * std::cos(t * pace(12.6f)), 3.0f);
            g_bands[i] = std::clamp(0.30f + 0.24f * std::sin(t * pace(5.0f + 0.7f * at) + at * 1.9f) + 0.16f * std::sin(t * pace(9.3f) - at * 0.8f) + 0.34f * beat * (1.0f - at / 30.0f), 0.05f, 1.0f);
        }
        ++steps_;
        if (Media::State& song = g_state.media.Edit(); song.available && song.playing.reported) song.positionTicks += 200000, ++song.seeks;   // it goes on
        springs_.Aim({at.width, at.height}, side, g_size);
        springs_.Step(0.02f);
        g_renderer->livePill_ = springs_.LivePill();
        g_renderer->Render(g_state, g_shown, at, springs_.Beside(), springs_.Side(), springs_.Size().width, springs_.Size().height, false, false, g_now);
        if (noDots) g_renderer->tabs_.dotsShown_ = 0.0f, g_renderer->tabs_.dotsWokenAt_ = -10.0;
    }
    // The island hangs from the top, in the middle. By its place in the window: what there is to see of its shadow ends a pixel sooner or
    // later from one frame to the next, and going by that it would tremble.
    Picture InPlace(const Picture& window) const {
        constexpr float kShadowAbove = 6.0f;
        Picture whole{.width = width_, .height = height_};
        whole.bgra.resize(static_cast<size_t>(width_) * height_ * 4);
        const UINT across = std::min(window.width, width_), into = (width_ - across) / 2, from = (window.width - across) / 2;
        const UINT top = static_cast<UINT>(std::max(0.0f, std::floor(g_pillClientRect.top) - kShadowAbove * g_size));
        for (UINT y = 0; y < std::min(window.height - top, height_); ++y) memcpy(whole.At(into, y), const_cast<Picture&>(window).At(from, top + y), across * 4);
        return whole;
    }
    UINT width_, height_;
    std::wstring folder_;
    int frame_ = 0, steps_ = 0;
    IslandSprings springs_;
};
int g_filmed = 0;   // frames drawn, for what counts on
void RunTheTimer() {
    Tools::StartTimer(Tools::ToolMs(300000), L"Tea");
    g_filmed = 0;
    g_eachFrame = [] { ToolsNow().timer.endsAt = Tools::ToolClock::now() + Tools::ToolMs(204900 - 20 * g_filmed++); };
}
// Lays `over` on `under`, whose colors are already multiplied by their alpha, at (left, top).
void LayOver(Picture& under, const Picture& over, UINT left, UINT top) {
    for (UINT y = 0; y < over.height && top + y < under.height; ++y) {
        for (UINT x = 0; x < over.width && left + x < under.width; ++x) {
            const uint8_t* from = const_cast<Picture&>(over).At(x, y);
            uint8_t* to = under.At(left + x, top + y);
            for (int c = 0; c < 4; ++c) to[c] = static_cast<uint8_t>(std::min(255, from[c] + to[c] * (255 - from[3]) / 255));
        }
    }
}
void FilmTheTabs() {
    if (!g_readmes) return;
    g_shown.zones = FindZones(L"Tokyo, London");
    AddForecast();
    ALaptop();
    SomeDevices();
    PlayTheMadeUpSong();
    RunTheTimer();
    constexpr Tab kInTurn[] = {Tab::Media, Tab::Calendar, Tab::Weather, Tab::Toggles, Tab::Control, Tab::System};
    const Activity open = Open(IslandKind::Media);
    Film film(L"tabs", 380, 184);
    for (const Tab tab : kInTurn) GoToTab(tab), film.StartOn(open);
    GoToTab(Tab::Clock);
    Shot(nullptr, open);                                   // the dots are still there
    film.Settle(open);
    film.Roll(open, 50);
    for (const Tab tab : kInTurn) GoToTab(tab), film.Roll(open, 65);
    GoToTab(Tab::Clock), film.Roll(open, 65);   // one turn up, straight back to where it starts over
    g_eachFrame = nullptr;
}
// The first thing in the readmes: a message, a song with its words, the weather, and back to the clock.
void FilmTheIsland() {
    if (!g_readmes) return;
    AddForecast();
    g_shown.weatherRainNote = false;
    Alerts::NotificationSnapshot& message = g_state.alerts.Edit().notification;
    message.app = L"Discord", message.title = L"Alex", message.body = L"just sent you the photos from Saturday", message.icon = ChatIcon();
    static int frame, singsFrom;
    frame = 0, singsFrom = 1 << 30;
    g_eachFrame = [] {
        if (frame++ >= singsFrom) {
            g_state.media.Edit().positionTicks = 405000000 + 200000LL * (frame - singsFrom);
            ++g_state.media.Edit().seeks;
        }
    };
    Film film(L"island", 380, 184);
    Shot(nullptr, IslandKind::Idle);   // with room for the weather, as it ends
    film.StartOn(SizeOf(IslandKind::Idle));
    film.Roll(SizeOf(IslandKind::Idle), 45);
    film.Roll(SizeOf(IslandKind::Notification), 85);
    film.Roll(SizeOf(IslandKind::Idle), 30);
    PlayTheMadeUpSong(42000, 2500);
    GoToTab(Tab::Media);
    singsFrom = frame;
    for (int i = 0; i < 110; ++i) film.Roll(SizeOf(IslandKind::Media), 1);
    const Activity open = Open(IslandKind::Media);
    film.Roll(open, 75);
    Media::g_ui.lyricsOpen = true;
    film.Roll(open, 185);
    GoToTab(Tab::Weather);
    film.Roll(open, 85);
    film.Roll(SizeOf(IslandKind::Idle), 45);
    g_eachFrame = nullptr;
}
// Paints into a picture of its own, with the island's text and brushes.
template <typename Draw>
Picture PaintedWith(UINT width, UINT height, const Draw& draw) {
    static ComPtr<ID2D1Factory> factory;
    static ComPtr<IDWriteFactory> dw;
    if (!factory) D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf());
    if (!dw) DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(dw.GetAddressOf()));
    Picture picture{.width = width, .height = height};
    picture.bgra.resize(static_cast<size_t>(width) * height * 4);
    ComPtr<IWICBitmap> bitmap;
    ComPtr<ID2D1RenderTarget> target;
    if (!factory || !dw || FAILED(g_wic->CreateBitmap(width, height, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap)) ||
        FAILED(factory->CreateWicBitmapRenderTarget(bitmap.Get(), D2D1::RenderTargetProperties(), &target))) {
        return picture;
    }
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    IslandUI::Ui ui;
    ui.rt = target.Get(), ui.factory = factory.Get(), ui.dw = dw.Get(), ui.scale = g_size;
    target->BeginDraw();
    target->Clear(D2D1::ColorF(0, 0.0f));
    draw(ui);
    target->EndDraw();
    bitmap->CopyPixels(nullptr, width * 4, static_cast<UINT>(picture.bgra.size()), picture.bgra.data());
    return picture;
}
void Fade(Picture& picture, float alpha) {
    for (uint8_t& part : picture.bgra) part = static_cast<uint8_t>(part * alpha);
}
// A key of the keyboard with its name on it, brighter while it is down.
Picture KeyCap(const wchar_t* name, float down) {
    const float width = 130.0f * g_size, height = 34.0f * g_size;
    return PaintedWith(static_cast<UINT>(width), static_cast<UINT>(height), [&](IslandUI::Ui& ui) {
        const float half = std::max(18.0f * g_size, IslandUI::WidthOf(ui, name, 13, DWRITE_FONT_WEIGHT_SEMI_BOLD) * 0.5f + 12.0f * g_size), inset = g_size;
        const auto box = D2D1::RoundedRect(D2D1::RectF(width * 0.5f - half, inset, width * 0.5f + half, height - inset), 8.0f * g_size, 8.0f * g_size);
        ui.rt->FillRoundedRectangle(box, ui.Color(IslandUI::Mix(IslandUI::Rgb(0x2C2C2E), IslandUI::Rgb(0x0A84FF), down)));
        ui.rt->DrawRoundedRectangle(box, ui.Color(IslandUI::Rgb(0x8E8E93, 0.7f)), 0.6f * g_size);
        IslandUI::Text(ui, name, 13, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(0.0f, 0.0f, width, height), IslandUI::White(1.0f), DWRITE_TEXT_ALIGNMENT_CENTER);
    });
}
// Only the test build has these in its menu, and what opens a menu comes after what is built here.
MenuItems TestAlertItems() { return {}; }
MenuItems PretendBatteryItems() { return {}; }
MenuItems AnimationSpeedItems() { return {}; }
MenuItem EnterIdleItem() { return {}; }
void OpenMenu(POINT, std::function<MenuItems()>, std::function<void()>) {}   // nor is there a window for one
// Somebody at the control center: its buttons light up under a pointer that isn't shown, and clicks do what they do in the app. The timer and the
// stopwatch keep the film's time.
class AtTheControls {
   public:
    AtTheControls(const wchar_t* name, int page) : film_(name, 380, 184) {
        GoToTab(Tab::Control);
        Tools::g_ui.page = page;
        g_eachFrame = [this] { KeepTime(); };
        film_.noDots = true;
        film_.StartOn(Open());
    }
    ~AtTheControls() { g_eachFrame = nullptr, g_store.pointer.hovered = g_store.pointer.pressed = Spot{}; }
    void Wait(int frames) { film_.Roll(Open(), frames); }
    void GoTo(int button) {
        if (!RegionOf(g_store.hits.regions, {HitKind::Tool, button})) return ++g_failures, void(std::printf("  FAILED: there is no button %d to film\n", button));
        g_store.pointer.hovered = Spot{HitKind::Tool, button};
        Wait(14);
    }
    void Click(int button) {
        GoTo(button);
        g_store.pointer.pressed = Spot{HitKind::Tool, button};
        Wait(6);
        g_store.pointer.pressed = Spot{};
        Tools::RunToolHit(button, g_shown);
    }
    void DragTimer(float from, float to, int frames) {
        g_store.pointer.pressed = Spot{HitKind::Tool, Tools::ToolHit::kDial};
        for (int i = 1; i <= frames; ++i) {
            Tools::SetTimerMinutes(from + (to - from) * SmoothStep01(static_cast<float>(i) / frames));
            Wait(1);
        }
        Tools::SetTimerMinutes(to);
        g_store.pointer.pressed = Spot{};
    }
    void Leave() { g_store.pointer.hovered = Spot{}; }

   private:
    void KeepTime() {
        const auto now = Tools::ToolClock::now();
        Tools::TimerState& timer = ToolsNow().timer;
        const bool counts = timer.phase == Tools::TimerState::Phase::Running;
        if (counts) {
            left_ = counted_ ? left_ - Tools::ToolMs(20) : std::chrono::duration_cast<Tools::ToolMs>(timer.endsAt - now);
            timer.endsAt = now + left_;
        }
        counted_ = counts;
        Tools::StopwatchState& watch = ToolsNow().stopwatch;
        if (watch.running) {
            gone_ = ran_ ? gone_ + Tools::ToolMs(20) : Tools::ToolMs(0);
            watch.startedAt = now - gone_;
        }
        ran_ = watch.running;
    }
    Film film_;
    Tools::ToolMs left_{0}, gone_{0};
    bool counted_ = false, ran_ = false;
};
void FilmControlCenter() {
    if (!g_readmes) return;
    using namespace Tools::ToolHit;
    ToolsNow().reminders = {{1, UnixNowSeconds() + 86400, L"Call the bank"}};
    Tools::SetTimerMinutes(5.0f);
    AtTheControls hand(L"control-center", Tools::ToolPage::kGrid);
    hand.Wait(25);
    hand.Click(kTimerStart);
    hand.Wait(70);
    hand.Click(kSwStart);
    hand.Wait(110);
    hand.Click(kTimerStart);                               // it pauses
    hand.Wait(45);
    hand.Click(kSwStart);
    hand.Wait(20);
    hand.Leave();
    hand.Wait(50);
}
void FilmTimer() {
    if (!g_readmes) return;
    using namespace Tools::ToolHit;
    Tools::SetTimerMinutes(5.0f);
    AtTheControls hand(L"timer", Tools::ToolPage::kTimer);
    hand.Wait(25);
    hand.GoTo(kDial);
    hand.DragTimer(5.0f, 12.0f, 55);
    hand.Wait(12);
    hand.DragTimer(12.0f, 8.0f, 40);
    hand.Wait(12);
    hand.Click(kTimerStart);
    hand.Wait(110);
    hand.Click(kTimerStart);                               // it pauses, and goes on
    hand.Wait(55);
    hand.Click(kTimerStart);
    hand.Wait(75);
    hand.Click(kTimerReset);
    hand.Wait(30);
    hand.GoTo(kDial);
    hand.DragTimer(8.0f, 5.0f, 40);
    hand.Leave();
    hand.Wait(25);
}
void FilmStopwatch() {
    if (!g_readmes) return;
    using namespace Tools::ToolHit;
    AtTheControls hand(L"stopwatch", Tools::ToolPage::kStopwatch);
    hand.Wait(25);
    hand.Click(kSwStart);
    hand.Wait(60);
    hand.Click(kSwLap);
    hand.Wait(73);
    hand.Click(kSwLap);
    hand.Wait(41);
    hand.Click(kSwLap);
    hand.Wait(35);
    hand.Click(kSwStart);                                  // it stops
    hand.Wait(60);
    hand.Click(kSwLap);                                    // and starts over
    hand.Leave();
    hand.Wait(35);
}
// Through the player with the keyboard, in the order of KeyStops, with each key shown below as it is pressed.
void FilmTheKeys() {
    if (!g_readmes) return;
    AddForecast();
    PlayTheMadeUpSong();
    g_state.media.Edit().seekSupported = true;
    GoToTab(Tab::Media);
    Film film(L"keyboard", 380, 184);
    film.loop = 550, film.noDots = true;
    const Activity open = Open(IslandKind::Media);
    const wchar_t* name = nullptr;
    int since = 0;
    bool leaving = false;
    film.dress = [&](const Picture& island) {
        Picture whole{.width = island.width, .height = (island.height + static_cast<UINT>(40 * g_size)) & ~1u};
        whole.bgra.resize(static_cast<size_t>(whole.width) * whole.height * 4);
        LayOver(whole, island, 0, 0);
        if (name) {
            const float seen = leaving ? 1.0f - SmoothStep01(since / 15.0f) : 1.0f;
            Picture key = KeyCap(name, leaving ? 0.0f : 1.0f - SmoothStep01((since - 8) / 8.0f));
            for (uint8_t& part : key.bgra) part = static_cast<uint8_t>(part * seen);
            LayOver(whole, key, (whole.width - key.width) / 2, island.height + static_cast<UINT>(2 * g_size));
        }
        ++since;
        return whole;
    };
    const auto press = [&](const wchar_t* key, int frames, const auto& act) {
        name = key, since = 0;
        act();
        film.Roll(open, frames);
    };
    const auto tabTo = [&](HitKind kind, int index) {
        press(L"Tab", 32, [&] { g_store.keys.browsing = true, g_store.keys.on = Spot{kind, index}; });
    };
    constexpr int64_t kBegins = 500000000, kEachFrame = 200000;
    g_state.media.Edit().positionTicks = kBegins - kEachFrame * Film::kBefore;
    film.StartOn(open);
    film.Roll(open, 30);
    tabTo(HitKind::MediaArt, 0);
    tabTo(HitKind::Scrubber, 0);
    // Three steps on and five back: 10 seconds back in all, which the song makes up for in the 500 frames that it plays.
    const auto skip = [&](const wchar_t* key, int64_t by) { press(key, 18, [&] { g_state.media.Edit().positionTicks += by, ++g_state.media.Edit().seeks; }); };
    for (int i = 0; i < 3; ++i) skip(L"\u2192", 50000000);
    film.Roll(open, 12);
    for (int i = 0; i < 5; ++i) skip(L"\u2190", -50000000);
    film.Roll(open, 12);
    tabTo(HitKind::Transport, kSpeaker);
    tabTo(HitKind::Transport, static_cast<int>(Media::Button::Shuffle));
    tabTo(HitKind::Transport, static_cast<int>(Media::Button::Previous));
    tabTo(HitKind::Transport, static_cast<int>(Media::Button::PlayPause));
    press(L"Space", 50, [] { g_state.media.Edit().playing.reported = false; });
    press(L"Space", 50, [] { g_state.media.Edit().playing.reported = true; });
    press(L"Esc", 40, [] { g_store.keys.browsing = false; });
    leaving = true, since = 0;
    film.Roll(open, 20);
    if (std::abs(g_state.media->positionTicks - kBegins) > kEachFrame) ++g_failures, std::printf("  FAILED: the keyboard's film ends at %lld\n", static_cast<long long>(g_state.media->positionTicks));
}
void FilmTheToggles() {
    if (!g_readmes) return;
    SomeDevices();
    AudioState& audio = g_state.audio.Edit();
    Devices::State& devices = g_state.devices.Edit();
    GoToTab(Tab::Toggles);
    Film film(L"quick-toggles", 380, 184);
    film.StartOn(Open());
    film.Roll(Open(), 45);
    const int signal = devices.wifiSignal;
    devices.wifi.reported = 0, devices.wifiSignal = -1;
    film.Roll(Open(), 60);
    audio.muted.reported = true;
    film.Roll(Open(), 60);
    const auto slide = [&](int from, int to) {
        for (int i = 1; i <= 45; ++i) devices.brightness.reported = from + static_cast<int>(std::lround((to - from) * SmoothStep01(i / 45.0f))), film.Roll(Open(), 1);
    };
    slide(62, 25);
    film.Roll(Open(), 45);
    audio.muted.reported = false;                          // and all of it back, to start over
    film.Roll(Open(), 30);
    devices.wifi.reported = 1, devices.wifiSignal = signal;
    slide(25, 62);
    film.Roll(Open(), 30);
}
// The song goes on by itself, at the pace of the film.
void Sing() {
    PlayTheMadeUpSong(42000, 2500, 3);
    g_filmed = 0;
    g_eachFrame = [] {
        g_state.media.Edit().positionTicks = (415000000 - 10000000) + 200000LL * std::max(0, g_filmed++ - Film::kBefore);
        ++g_state.media.Edit().seeks;
    };
    GoToTab(Tab::Media);
}
// The player, with the lyrics opening and closing. The song goes back while they close, when all of it moves anyway.
void FilmMedia() {
    if (!g_readmes) return;
    constexpr int kBefore = 70, kOpen = 230, kClosing = 24, kAfter = 90;
    constexpr int64_t kBegins = 500000000, kEachFrame = 200000;
    PlayTheMadeUpSong(51200, 2500);
    GoToTab(Tab::Media);
    const Activity open = Open(IslandKind::Media);
    Film film(L"media", 380, 184);
    film.loop = kBefore + kOpen + kClosing + kAfter, film.noDots = true;
    g_state.media.Edit().positionTicks = kBegins - kEachFrame * Film::kBefore;
    film.StartOn(open);
    film.Roll(open, kBefore);
    Media::g_ui.lyricsOpen = true;
    film.Roll(open, kOpen);
    Media::g_ui.lyricsOpen = false;
    const int64_t from = g_state.media->positionTicks, to = kBegins - kEachFrame * kAfter;
    for (int i = 1; i <= kClosing; ++i) {
        g_state.media.Edit().positionTicks = from + static_cast<int64_t>(static_cast<double>(to - from) * SmoothStep01(static_cast<float>(i) / kClosing)) - kEachFrame;
        film.Roll(open, 1);
    }
    film.Roll(open, kAfter);
}
// The words of a song on the closed island. A timer comes out beside them, and goes again when it is canceled.
void FilmTheClosedMusic() {
    if (!g_readmes) return;
    constexpr int kAll = 500, kComes = 130, kGoes = 380;
    Sing();
    Film film(L"closed-music", 440, 44);
    film.loop = kAll;
    film.StartOn(SizeOf(IslandKind::Media));
    for (int i = 0; i < kAll; ++i) {
        if (i == kComes) Tools::StartTimer(Tools::ToolMs(300000), L"");
        if (i == kGoes) Tools::ResetTimer(), film.side.reset();
        if (i >= kComes && i < kGoes) {
            ToolsNow().timer.endsAt = Tools::ToolClock::now() + Tools::ToolMs(299900 - 20 * (i - kComes));
            g_state.tools = StateStore::app.tools;
            film.side = SizeOf(IslandKind::ToolLive, true);
        }
        film.Roll(SizeOf(IslandKind::Media), 1);
    }
    g_eachFrame = nullptr;
}
// Nobody is there: it dims, hides, and is back at once with the first move of the mouse. The song starts over while it is away.
void FilmTheIdleIsland() {
    if (!g_readmes) return;
    constexpr int kDims = 80, kHides = 200, kStartsOver = 240, kBack = 275, kAll = 375;
    PlayTheMadeUpSong(42000, 2500, 3);
    GoToTab(Tab::Media);
    static int frame;
    frame = kAll - Film::kBefore;
    g_eachFrame = [] {
        const int at = frame++ % kAll, sung = (at - kStartsOver + kAll) % kAll;
        g_state.media.Edit().positionTicks = 415000000 + 200000LL * sung;
        ++g_state.media.Edit().seeks;
    };
    Film film(L"idle", 440, 44);
    film.loop = kAll;
    int filmed = 0;
    film.dress = [&](Picture island) {
        const auto seconds = [&](int from) { return 0.02f * static_cast<float>(filmed - from); };
        const float opacity = filmed < kBack ? 1.0f - (1.0f - Settings{}.idleOpacity) * FadeIn(seconds(kDims), Fades::kIdle) : 1.0f;
        for (uint8_t& c : island.bgra) c = static_cast<uint8_t>(std::lround(opacity * static_cast<float>(c)));
        return island;
    };
    film.StartOn(SizeOf(IslandKind::Media));
    for (; filmed < kAll; ++filmed) {
        Activity island = SizeOf(IslandKind::Media);
        if (filmed >= kHides && filmed < kBack) island.width = island.height = 0.0f;
        film.Roll(island, 1);
    }
    g_eachFrame = nullptr;
}
// All that there can be beside the clock, one after the other, and back to the clock on its own.
void FilmTheClosedClock() {
    if (!g_readmes) return;
    AddForecast();
    g_state.alerts.Edit().battery = {.percent = 76};
    g_eachFrame = [] { g_state.weather.Edit().lastUpdated = g_now; };
    const auto plain = [] { g_shown.dateInPill = PillDate::Off, g_shown.weatherInPill = g_shown.weatherRainNote = false, g_shown.batteryInPill = PillBattery::Off; };
    plain();
    Film film(L"closed-everything", 420, 36);
    const auto roll = [&](int frames) { for (int i = 0; i < frames; ++i) film.Roll(SizeOf(IslandKind::Idle), 1); };   // its size as it is by then
    film.StartOn(SizeOf(IslandKind::Idle));
    roll(45);
    g_shown.dateInPill = PillDate::Before, roll(60);
    g_shown.weatherInPill = true, roll(60);
    g_shown.weatherRainNote = true, roll(60);
    g_shown.batteryInPill = PillBattery::On, roll(130);
    plain(), roll(45);
    g_eachFrame = nullptr;
}
void FilmAlerts() {
    if (!g_readmes) return;
    GoToTab(Tab::Clock);
    const double ago = NowSeconds() - 20, later = 1e9;
    Alerts::NotificationSnapshot& message = g_state.alerts.Edit().notification;
    message.app = L"Discord", message.title = L"Alex", message.body = L"just sent you the photos from Saturday", message.icon = ChatIcon();
    Shot(nullptr, IslandKind::Idle);   // with room for the weather, as it ends
    Film film(L"alerts", 380, 80);
    film.StartOn(SizeOf(IslandKind::Idle));
    const auto comes = [&](IslandKind kind) {
        film.Roll(SizeOf(IslandKind::Idle), 26);
        film.Roll(SizeOf(kind), 74);
    };
    const auto status = [&](Alerts::StatusKind kind, const wchar_t* title, const wchar_t* detail, int percent) {
        g_state.alerts.Edit().status = {true, kind, title, detail, percent, ago, later};
    };
    const auto tool = [&](const decltype(Tools::State::alerts)::value_type& alert) {
        ToolsNow().alerts = {alert};
        ToolsNow().alertShownAt = g_now;
        comes(IslandKind::ToolAlert);
    };
    comes(IslandKind::Notification);
    tool({false, 1, L"Reminder", L"Call the bank"});
    tool({true, 0, L"Timer", L"5:00 is up"});
    film.Roll(SizeOf(IslandKind::Idle), 26);
    ToolsNow().alerts.clear();
    status(Alerts::StatusKind::BatteryLow, L"20% Battery", L"Click for battery settings", 20);
    film.Roll(SizeOf(IslandKind::Status), 74);
    status(Alerts::StatusKind::LowPower, L"20% Battery", L"Low power mode on", 20);
    film.Roll(SizeOf(IslandKind::Status), 74);
    film.Roll(SizeOf(IslandKind::Idle), 26);
    status(Alerts::StatusKind::Charging, L"Charging", L"64%", 64);
    film.Roll(SizeOf(IslandKind::Status), 74);
    comes(IslandKind::Output);
    status(Alerts::StatusKind::Bluetooth, L"Connected", L"AirPods Pro", 0);
    comes(IslandKind::Status);
    film.Roll(SizeOf(IslandKind::Idle), 26);
    status(Alerts::StatusKind::Usb, L"Connected", L"Samsung T7", 0);
    film.Roll(SizeOf(IslandKind::Status), 74);
    comes(IslandKind::CapsLock);
    film.Roll(SizeOf(IslandKind::Idle), 24);
}
void FilmTheWeather() {
    if (!g_readmes) return;
    AddForecast();
    GoToTab(Tab::Weather);
    Film film(L"weather-pages", 380, 184);
    Weather::mode = 0;
    film.StartOn(Open());
    for (int i = 0; i < 7; ++i) Weather::mode = i, film.Roll(Open(), 70);
    Weather::mode = 0;
    film.Roll(Open(), 75);
}
void FilmTheSystem() {
    if (!g_readmes) return;
    ALaptop();
    GoToTab(Tab::System);
    Film film(L"system-pages", 380, 184);
    System::shown = 0;
    g_eachFrame = [] { FillTheGraphs(63); };
    film.StartOn(Open());
    for (int i = 0; i < 7; ++i) System::shown = i, film.Roll(Open(), 70);
    System::shown = 0;
    film.Roll(Open(), 35);
    g_eachFrame = nullptr;
}

// What moves does so evenly: no picture on the way may differ from the last one far more than those around it do. Also when
// something else is picked half way there. And it all ends where it does when nothing moves.
struct Transition {
    const char* name;
    std::vector<std::pair<int, std::function<void()>>> acts;   // the picture before which each happens
    IslandKind kind = IslandKind::Idle;
    bool closed = false;
    int frames = 70;
    bool counts = false;  // its numbers go step by step, and only where it ends is looked at
    bool lands = false;   // its letters may hop by a quarter of a pixel once the closed pill has its size: that can lie right between two places for them
    bool tool = false;    // with the timer or stopwatch beside it
};
std::vector<float> Play(const Transition& t, Picture& last) {
    IslandSprings springs;
    const auto step = [&] {
        g_state.tools = StateStore::app.tools;
        g_now += 1.0 / 60.0;
        const Activity at = t.closed ? SizeOf(t.kind) : Open(t.kind);
        springs.Aim({at.width, at.height}, std::nullopt, g_size);
        springs.Step(1.0f / 60.0f);
        g_renderer->Render(g_state, g_shown, at, t.tool ? std::optional(SizeOf(IslandKind::ToolLive, true)) : std::nullopt, t.tool ? 1.0f : 0.0f, springs.Size().width, springs.Size().height, false, false, g_now);
        if (g_eachFrame) g_eachFrame();
    };
    for (int i = 0; i < 90; ++i) step();
    wchar_t folder[MAX_PATH] = {};   // to look at them: where each picture goes
    const bool keep = GetEnvironmentVariableW(L"ISLAND_FRAMES", folder, MAX_PATH) > 0;
    const auto whole = [] {   // the closed island changes its size, so this one keeps the place that things have
        Picture island = Capture(), p{.width = 640, .height = 330};
        p.bgra.resize(static_cast<size_t>(p.width) * p.height * 4);
        for (UINT y = 0; y < std::min(island.height, p.height); ++y) {
            const UINT width = std::min(island.width, p.width);
            memcpy(p.At((p.width - width) / 2, y), island.At(0, y), width * 4);
        }
        return p;
    };
    std::vector<float> changes;
    Picture before = whole();
    for (int i = 0; i < t.frames; ++i) {
        for (const auto& [at, act] : t.acts) if (at == i) act();
        step();
        Picture now = whole();
        int64_t changed = 0;
        for (size_t k = 0; k < now.bgra.size(); ++k) changed += std::abs(int(now.bgra[k]) - int(before.bgra[k]));
        changes.push_back(static_cast<float>(changed) / 1000.0f);
        if (keep && !ReduceMotion()) Save(std::format(L"{}\\{}_{:02}.png", std::wstring(folder), std::wstring(t.name, t.name + strlen(t.name)), i), now);
        before = std::move(now);
    }
    for (int i = 0; i < 120; ++i) step();
    last = whole();
    return changes;
}
void MovesEvenly(const Transition& t, const std::function<void()>& reset) {
    reset();
    Picture moved, still;
    const std::vector<float> c = Play(t, moved);
    const float all = std::ranges::fold_left(c, 0.0f, std::plus());
    for (size_t i = 1; i + 1 < c.size(); ++i) {
        const float beside = std::max(c[i - 1], c[i + 1]);
        if (t.counts || c[i] <= 0.08f * all || c[i] < 3.0f * beside) continue;
        const bool rests = i >= 8 && std::all_of(c.begin() + static_cast<int>(i) - 8, c.begin() + static_cast<int>(i), [&](float change) { return change < 0.002f * all; });
        if (t.lands && rests) continue;
        ++g_failures;
        std::printf("  FAILED %s: picture %zu changes by %.0f, those beside it by %.0f, all by %.0f\n", t.name, i, c[i], beside, all);
    }
    if (GetEnvironmentVariableW(L"ISLAND_FRAMES", nullptr, 0)) {
        std::printf("%s:", t.name);
        for (const float change : c) std::printf(" %.0f", change);
        std::printf("\n");
    }
    g_reduceMotion = true;
    reset();
    Play(t, still);
    g_reduceMotion = false;
    if (const size_t apart = Different(moved, still); apart > 150) ++g_failures, std::printf("  FAILED %s: it ends %zu pixels away from where it does without motion\n", t.name, apart);
}
// The time lines are on the clock's 15 seconds. Both runs of an animation start on one, so that they end alike.
void FillTheGraphsOnTheQuarter() {
    g_now = std::ceil(g_now / 15.0) * 15.0;
    FillTheGraphs(63);
}
void TheSystemMovesEvenly() {
    if (g_write || g_readmes) return;
    g_now = 1997.0;
    ALaptop();
    GoToTab(Tab::System);
    const auto stat = [](int which) { return [which] { System::shown = which; }; };
    const auto system = [&](int from) { return [from] { System::shown = from, g_store.pointer.hovered = Spot{}, FillTheGraphsOnTheQuarter(); }; };
    MovesEvenly({"system_opens", {{0, stat(2)}}}, system(0));
    MovesEvenly({"system_opens_hovered", {{0, [] { System::shown = 2, g_store.pointer.hovered = Spot{}; }}}}, [] { System::shown = 0, FillTheGraphsOnTheQuarter(), g_store.pointer.hovered = Spot{HitKind::Stat, System::kCells + 1}; });
    MovesEvenly({"system_closes", {{0, stat(0)}}}, system(2));
    MovesEvenly({"system_closes_battery", {{0, stat(0)}}}, system(6));
    MovesEvenly({"system_opens_and_closes", {{0, stat(2)}, {9, stat(0)}}}, system(0));
    MovesEvenly({"system_closes_and_opens", {{0, stat(0)}, {9, stat(2)}}}, system(2));
    MovesEvenly({"system_closes_and_opens_another", {{0, stat(0)}, {9, stat(4)}}}, system(2));
    MovesEvenly({"system_goes_on", {{0, stat(3)}}}, system(2));
    MovesEvenly({"system_goes_on_twice", {{0, stat(3)}, {6, stat(4)}}}, system(2));
    MovesEvenly({"system_goes_on_thrice", {{0, stat(3)}, {12, stat(4)}, {18, stat(6)}}}, system(2));
    MovesEvenly({"system_goes_on_and_back", {{0, stat(3)}, {8, stat(2)}}}, system(2));
    System::shown = 0;
}
// The hours' times are the same in every mode. Drawn twice while it changes, their edges would get brighter for a moment.
void TheTimesDoNotGlow() {
    const auto light = [] {
        const Picture p = Capture();
        const UINT middle = p.height / 2;   // the times are the first line under it
        size_t sum = 0;
        for (UINT y = middle; y < middle + static_cast<UINT>(12 * g_size); ++y) for (UINT x = 0; x < p.width; ++x) sum += p.bgra[(static_cast<size_t>(y) * p.width + x) * 4 + 1];
        return static_cast<double>(sum);
    };
    Weather::mode = 4;
    Shot(nullptr, Open());
    const double rest = light();
    double most = rest;
    Weather::mode = 6;
    for (int i = 0; i < 4; ++i) Shot(nullptr, Open(), std::nullopt, 1), most = std::max(most, light());
    if (rest <= 0.0 || most > rest * 1.02) ++g_failures, std::printf("  FAILED: the times glow, %.0f and at rest %.0f\n", most, rest);
    Weather::mode = 0;
    Shot(nullptr, Open());
}
// The clock's and the calendar's settings, changed while they are open.
void TheClockMovesEvenly() {
    if (g_write || g_readmes) return;
    g_now = 1997.0;
    const Settings kept = g_shown;
    g_fixedHour = 15;
    const auto plain = [&] {
        g_shown = kept;
        g_shown.clockFollowSystem = g_shown.use24HourClock = g_shown.secondsExpanded = g_shown.amPmExpanded = g_shown.dateFirst = false;
        g_shown.dateFormat = L"dddd, MMMM d";
        g_shown.zones.clear();
    };
    const auto zones = [](size_t count) {
        return [count] {
            const std::vector<ZoneChoice> all = {{L"Tokyo Standard Time", L"Tokyo"}, {L"GMT Standard Time", L"London"}, {L"Eastern Standard Time", L"New York"}};
            g_shown.zones.assign(all.begin(), all.begin() + static_cast<ptrdiff_t>(count));
        };
    };
    const auto day = [] { g_shown.use24HourClock = true; };
    const auto half = [] { g_shown.use24HourClock = false; };
    GoToTab(Tab::Clock);
    MovesEvenly({"clock_24_hours", {{3, day}}}, plain);
    MovesEvenly({"clock_24_hours_and_back", {{3, day}, {10, half}}}, plain);
    MovesEvenly({"clock_seconds", {{3, [] { g_shown.secondsExpanded = true; }}}}, plain);
    MovesEvenly({"clock_am_pm", {{3, [] { g_shown.amPmExpanded = true; }}}}, plain);
    MovesEvenly({"clock_date_format", {{3, [] { g_shown.dateFormat = L"ddd, MMM d"; }}}}, plain);
    MovesEvenly({"clock_date_above", {{3, [] { g_shown.dateFirst = true; }}}}, plain);
    MovesEvenly({"clock_one_zone", {{3, zones(1)}}}, plain);
    MovesEvenly({"clock_three_zones", {{3, zones(3)}}}, [&] { plain(), zones(1)(); });
    MovesEvenly({"clock_no_zones", {{3, zones(0)}}}, [&] { plain(), zones(3)(); });
    const auto starts = [](int on) { return [on] { g_shown.firstDayOfWeek = on; }; };
    GoToTab(Tab::Calendar);
    MovesEvenly({"calendar_starts_on_monday", {{3, starts(1)}}}, starts(0));
    MovesEvenly({"calendar_starts_on_sunday_and_back", {{3, starts(0)}, {10, starts(1)}}}, starts(1));
    g_shown = kept;
    g_fixedHour = 10;
}
void TheWeatherMovesEvenly() {
    if (g_write || g_readmes) return;
    g_now = 1997.0;
    AddForecast();
    GoToTab(Tab::Weather);
    TheTimesDoNotGlow();
    const auto detail = [](int which) { return [which] { Weather::mode = which; }; };
    const auto fresh = [&](int from) { return [from] { Weather::mode = from, g_state.weather.Edit().lastUpdated = g_now; }; };
    MovesEvenly({"weather_goes_on", {{0, detail(1)}}}, fresh(0));
    MovesEvenly({"weather_goes_on_twice", {{0, detail(2)}, {7, detail(3)}}}, fresh(1));
    MovesEvenly({"weather_goes_on_and_back", {{0, detail(2)}, {8, detail(1)}}}, fresh(1));
    const Weather::State loaded = *g_state.weather;
    const auto comes = [loaded] { g_state.weather.Edit() = loaded, g_state.weather.Edit().lastUpdated = g_now; };
    MovesEvenly({"weather_loads", {{0, comes}}}, [] { Weather::mode = 0, g_state.weather.Edit() = {}; });
    MovesEvenly({"weather_fails", {{0, [] { g_state.weather.Edit().requestFailed = true; }}}}, [] { g_state.weather.Edit() = {}; });
    comes();
    const auto imperial = [](bool on) { return [on] { g_shown.weatherFahrenheit = on; }; };
    MovesEvenly({"weather_other_units", {{3, imperial(true)}}}, [&] { fresh(0)(), g_shown.weatherFahrenheit = false; });
    g_shown.weatherFahrenheit = false;

    GoToTab(Tab::Clock);
    const auto closed = [&] { comes(), g_shown.weatherRainNote = true, g_shown.weather = g_shown.weatherInPill = true; };
    MovesEvenly({.name = "rain_goes", .acts = {{0, [] { g_shown.weatherRainNote = false; }}}, .closed = true}, closed);
    MovesEvenly({.name = "rain_comes", .acts = {{0, [] { g_shown.weatherRainNote = true; }}}, .closed = true}, [&] { closed(), g_shown.weatherRainNote = false; });
    MovesEvenly({.name = "rain_another_hour", .acts = {{0, [] { for (auto& h : g_state.weather.Edit().hours) h.minutes += 60; }}}, .closed = true}, closed);
}
// So many reminders, a day apart.
void SomeReminders(size_t count) {
    ToolsNow().reminders.clear();
    for (size_t i = 0; i < count; ++i) ToolsNow().reminders.push_back({static_cast<int64_t>(i) + 1, UnixNowSeconds() + 86400 * (static_cast<int64_t>(i) + 1), std::format(L"Reminder {}", i + 1)});
}
void TheToolsMoveEvenly() {
    if (g_write || g_readmes) return;
    g_now = 1997.0;
    GoToTab(Tab::Control);
    using namespace Tools;
    const auto timer = [] { g_ui.page = ToolPage::kTimer, g_ui.dial = {}, ResetTimer(), SetTimerMinutes(5.0f); };
    g_eachFrame = [] { if (ToolsNow().timer.phase == TimerState::Phase::Running) ToolsNow().timer.endsAt = ToolClock::now() + ToolMs(299900); };
    const auto start = [] { ToggleTimer(), g_eachFrame(); };
    MovesEvenly({"timer_starts", {{0, start}}}, timer);
    MovesEvenly({"timer_stops", {{0, [] { ResetTimer(); }}}}, [&] { timer(), start(); });
    MovesEvenly({"timer_starts_and_stops", {{0, start}, {8, [] { ResetTimer(); }}}}, timer);
    MovesEvenly({"timer_glides", {{0, [] { SetTimerMinutes(45.0f); }}}}, timer);
    MovesEvenly({"timer_glides_to_the_end", {{0, [] { SetTimerMinutes(120.0f); }}}}, timer);
    MovesEvenly({"timer_glides_from_beyond", {{0, [] { SetTimerMinutes(60.0f); }}}}, [&] { timer(), SetTimerMinutes(180.0f); });
    g_eachFrame = nullptr;
    timer();
    const auto month = [](int by) { return [by] { MovePickerMonth(by); }; };
    const auto picker = [] { g_ui.page = ToolPage::kDatePicker, g_form.day = {2026, 4, 0, 14, 0, 0, 0, 0}, g_form.picking = {2026, 4, 0, 14, 0, 0, 0, 0}, g_form.pickingByKeys = false; };
    MovesEvenly({"month_five_to_six_weeks", {{0, month(1)}}}, picker);
    MovesEvenly({"month_six_to_five_weeks", {{0, month(-1)}}}, [&] { picker(), MovePickerMonth(1); });
    MovesEvenly({"month_twice", {{0, month(1)}, {8, month(1)}}}, picker);
    MovesEvenly({"month_and_back", {{0, month(1)}, {8, month(-1)}}}, picker);
    // Tab goes on from the name, with the pointer on it and without.
    const auto form = [] {
        OpenReminderForm(0, g_shown);
        IslandKeys::active = true;
        g_store.pointer.hovered = Spot{};
    };
    const auto tab = [](int by) { return [by] { FocusNextField(by); }; };
    g_eachFrame = [] { g_form.caretAt = g_now; };
    MovesEvenly({"form_tab", {{3, tab(1)}}}, form);
    MovesEvenly({"form_tab_hovered", {{3, tab(1)}}}, [&] { form(), g_store.pointer.hovered = Spot{HitKind::Tool, ToolHit::kFieldMessage}; });
    MovesEvenly({"form_tab_and_back", {{3, tab(1)}, {10, tab(-1)}}}, form);
    g_eachFrame = nullptr;
    IslandKeys::active = false;
    g_form = {};
    // The list of reminders fills up, and has room again.
    const auto holds = [](size_t count) {
        return [count] {
            g_ui.page = ToolPage::kReminders;
            SomeReminders(count);
        };
    };
    // As in the mod: they were ticked off a while ago, fade, and then go.
    const auto fade = [](size_t count) {
        return [count] { for (size_t i = 0; i < count; ++i) ToolsNow().reminders[i].tickedAt = g_now - kTickSec + Fades::kRow.sec; };
    };
    const auto go = [] { std::erase_if(ToolsNow().reminders, [](const Reminder& r) { return r.tickedAt > 0.0; }); };
    constexpr int kFaded = 22;
    const auto full = holds(kMaxReminders), almost = holds(kMaxReminders - 1);
    MovesEvenly({"reminders_fill_up", {{0, full}}}, almost);
    MovesEvenly({"reminders_fill_up_hovered", {{0, full}}}, [&] { almost(), g_store.pointer.hovered = Spot{HitKind::Tool, ToolHit::kReminderNew}; });
    g_store.pointer.hovered = Spot{};
    MovesEvenly({"reminders_have_room", {{0, fade(1)}, {kFaded, go}}}, full);
    MovesEvenly({"reminders_fill_up_and_have_room", {{0, full}, {8, almost}}}, almost);
    MovesEvenly({"reminders_have_room_and_fill_up", {{0, almost}, {8, full}}}, full);
    MovesEvenly({"reminders_all_go", {{0, fade(kMaxReminders)}, {kFaded, go}}}, full);
    MovesEvenly({"reminders_last_one_saved", {{0, full}}}, [&] { almost(), g_ui.page = ToolPage::kReminderForm; });
    holds(0)();
    g_ui.page = 0;

    SomeDevices();
    GoToTab(Tab::Toggles);
    MovesEvenly({"toggles_change", {{0, [] { g_state.devices.Edit().wifi.reported = 0; }}}}, [] { SomeDevices(); });

}
void TheMusicMovesEvenly() {
    if (g_write || g_readmes) return;
    g_now = 1997.0;
    PlayTheMadeUpSong();
    GoToTab(Tab::Media);
    g_state.media.Edit().playing.reported = false;
    const auto point = [](Spot at) { return [at] { g_store.pointer.hovered = at; }; };
    const auto player = [] { Media::g_ui.lyricsOpen = false, g_store.pointer.hovered = Spot{}; };
    MovesEvenly({"volume_opens", {{0, point({HitKind::Transport, kSpeaker})}}, IslandKind::Media}, player);
    MovesEvenly({"volume_closes", {{0, point({})}}, IslandKind::Media}, point({HitKind::Transport, kSpeaker}));
    MovesEvenly({"volume_opens_and_closes", {{0, point({HitKind::Transport, kSpeaker})}, {16, point({})}}, IslandKind::Media, false, 100}, player);
    {   // passing over the speaker opens nothing
        Picture last;
        player();
        Play({"volume_passed_over", {{0, point({HitKind::Transport, kSpeaker})}, {7, point({})}}, IslandKind::Media}, last);
        if (g_renderer->media_.volume_.hotAt > g_now - 2.0) ++g_failures, std::printf("  FAILED: the volume opens as the pointer passes over the speaker\n");
    }
    const auto sing = [](int64_t at) { return [at] { g_state.media.Edit().positionTicks = at * 10000, ++g_state.media.Edit().seeks; }; };
    const auto words = [&](int64_t at) { return [=] { g_store.pointer.hovered = Spot{}, Lyrics::g_browse.on = false, Media::g_ui.lyricsOpen = true, sing(at)(); }; };
    const auto wheel = [](float by) { return [by] { Lyrics::g_browse.By(by); }; };
    MovesEvenly({"lyrics_go_on", {{0, sing(54500)}}, IslandKind::Media}, words(49000));
    MovesEvenly({"lyrics_after_the_intro", {{0, sing(42500)}}, IslandKind::Media}, words(20000));
    MovesEvenly({"lyrics_hovered", {{0, point({HitKind::LyricLine, 2})}}, IslandKind::Media}, words(49000));
    MovesEvenly({"lyrics_browsed", {{0, wheel(1.0f)}, {4, wheel(1.0f)}, {8, wheel(1.0f)}}, IslandKind::Media, false, 280}, words(49000));
    MovesEvenly({"lyrics_browsed_as_they_go_on", {{0, wheel(-1.0f)}, {10, sing(54500)}}, IslandKind::Media, false, 280}, words(49000));
    Lyrics::g_browse = {};
    g_store.pointer.hovered = Spot{};
    Media::g_ui.lyricsOpen = false;
}

// Settings, and what they rewrite, changed while it is in sight. Each has to end where it does without motion, also when
// it is taken back halfway.
void PublishShown() { g_publishedSettings = std::make_shared<Settings>(g_shown); }
std::function<void()> HoursOnTheClock(bool all) { return [all] { g_shown.use24HourClock = all, PublishShown(); }; }
void WhileSettingsChange(const std::function<void(const Settings& kept, const std::function<void()>& base)>& moves) {
    if (g_write || g_readmes) return;
    g_now = 1997.0;
    g_fixedHour = 15;
    const Settings kept = g_shown;
    moves(kept, [&] {
        g_shown = kept;
        g_shown.clockFollowSystem = g_shown.use24HourClock = g_shown.weatherFeelsLike = g_shown.weatherFahrenheit = false;
        g_shown.karaokeLyrics = true;
        g_store.pointer.hovered = Spot{};
        PublishShown();
    });
    g_shown = kept;
    PublishShown();
}
void TheClosedIslandKeepsUp() {
    WhileSettingsChange([](const Settings&, const std::function<void()>& base) {
        AddForecast();
        const auto closed = [&] {
            base();
            g_shown.weather = g_shown.weatherInPill = g_shown.weatherRainNote = true;
            g_state.weather.Edit().lastUpdated = g_now;
            g_state.alerts.Edit().battery = {.percent = 60};
        };
        const auto pill = [&](const char* name, std::vector<std::pair<int, std::function<void()>>> acts, const std::function<void()>& from) {
            MovesEvenly({.name = name, .acts = std::move(acts), .closed = true, .lands = true}, from);
        };
        const auto seconds = [](bool on) { return [on] { g_shown.secondsCollapsed = on; }; };
        const auto battery = [&] { closed(), g_shown.batteryInPill = PillBattery::On; };
        const auto plug = [](bool in) { return [in] { g_state.alerts.Edit().battery.plugged = in; }; };
        pill("closed_24_hours", {{3, HoursOnTheClock(true)}}, closed);
        pill("closed_24_hours_and_back", {{3, HoursOnTheClock(true)}, {10, HoursOnTheClock(false)}}, closed);
        pill("closed_seconds", {{3, seconds(true)}}, closed);
        pill("closed_seconds_and_back", {{3, seconds(false)}, {10, seconds(true)}}, [&] { closed(), seconds(true)(); });
        pill("closed_feels_like", {{3, [] { g_shown.weatherFeelsLike = true; }}}, closed);
        MovesEvenly({.name = "closed_charges", .acts = {{3, plug(true)}}, .closed = true}, battery);
        MovesEvenly({.name = "closed_charges_and_stops", .acts = {{3, plug(true)}, {9, plug(false)}}, .closed = true}, battery);
    });
}
// Gaps and soft ends are cut out and not painted black. On white, that would show.
void NothingIsPaintedBlack() {
    const auto look = [](const char* name, const std::function<void()>& draw) {
        g_renderer->BeginFrameResources();
        g_renderer->target_->BeginDraw();
        g_renderer->target_->Clear(IslandUI::White(1.0f));
        draw();
        g_renderer->target_->EndDraw();
        const Picture drawn = CaptureWindow();
        size_t dark = 0;
        for (size_t k = 0; k < drawn.bgra.size(); k += 4) dark += std::max({drawn.bgra[k], drawn.bgra[k + 1], drawn.bgra[k + 2]}) < 200;
        if (dark) ++g_failures, std::printf("  FAILED %s paints black: %zu\n", name, dark);
    };
    const D2D1_RECT_F pill = D2D1::RectF(20.0f, 20.0f, 300.0f, 78.0f);
    look("the bolt", [] { g_renderer->glyphs_.DrawBattery({60.0f, 60.0f}, 48.0f, 0.8f, true, IslandUI::White(1.0f)); });
    AppState state;
    state.alerts.Edit().notification.count = 3;
    look("the count of notifications", [&] { g_renderer->alerts_.DrawNotification(state, pill); });
    state.mediaSources.Edit() = {{.aumid = L"a", .badge = L"A", .playing = true}, {.aumid = L"b", .badge = L"B", .playing = true}};
    look("the dot of an app that plays", [&] { g_renderer->media_.DrawSourceDock(state, 20.0f, 60.0f, false); });
    state.tools.Edit().stopwatch.running = true;
    look("the hand of the stopwatch", [&] { g_renderer->tools_.live_.DrawLiveBubble(*state.tools, pill, 1.0f); });
    look("the line of the timer", [] { g_renderer->tools_.timer_.DrawDial(g_renderer->IslandUiFor(g_shown, 1.0f), 10.0f, 1.0f, false); });
    ScrollList list{.target = 50.0f, .at = 50.0f};
    look("a list that scrolls", [&] { const ListView view(*g_renderer, list, pill, 200.0f); });
    look("a long title", [&] { const ScrollingText::SoftLine line(g_renderer->titles_, pill, 1.0f, 1.0f); });
}
// Several notifications from one app: the count comes up on the icon, and the icon makes room for it.
void TheCountPopsIn() {
    WhileSettingsChange([](const Settings&, const std::function<void()>& base) {
        const auto arrives = [](const wchar_t* text) {
            return [text] { Reducer::Apply(g_state, Alerts::NotificationsArrived{{{.active = true, .app = L"Mail", .title = L"Somebody", .body = text}}}, g_now); };
        };
        const auto first = [&] { base(), g_state.alerts.Edit().notification = {}, arrives(L"The first message")(); };
        MovesEvenly({.name = "count_second", .acts = {{3, arrives(L"The second one")}}, .kind = IslandKind::Notification, .closed = true}, first);
        MovesEvenly({.name = "count_second_and_third", .acts = {{3, arrives(L"The second one")}, {40, arrives(L"And a third")}}, .kind = IslandKind::Notification, .closed = true}, first);
        // The third one comes while the second one's words are on their way: nothing jumps.
        for (const int at : {5, 7, 9, 11, 14, 18}) {
            Picture last;
            first();
            const std::vector<float> c = Play({.name = std::format("count_third_at_{}", at).c_str(), .acts = {{3, arrives(L"The second one")}, {at, arrives(L"And a third")}}, .kind = IslandKind::Notification, .closed = true}, last);
            for (int i = at; i < at + 3; ++i) {
                if (c[i] > 1.5f * std::max(c[at - 1], c[at + 3]) + 60.0f) ++g_failures, std::printf("  FAILED: a third notification at %d jumps by %.0f, after %.0f\n", at, c[i], c[at - 1]);
            }
        }
        g_state.alerts.Edit().notification = {};
    });
}
void TheSystemKeepsUp() {
    WhileSettingsChange([](const Settings&, const std::function<void()>& base) {
        GoToTab(Tab::System);
        const auto battery = [](bool on) { return [on] { g_state.system.Edit().battery = on ? 76 : -1; }; };
        const auto page = [&](int shown, bool on) {
            return [&, shown, on] {
                base();
                ALaptop();
                battery(on)();
                System::shown = shown;
                FillTheGraphsOnTheQuarter();
            };
        };
        MovesEvenly({"system_battery_comes", {{3, battery(true)}}}, page(0, false));
        MovesEvenly({"system_battery_goes", {{3, battery(false)}}}, page(0, true));
        MovesEvenly({"system_battery_comes_and_goes", {{3, battery(true)}, {10, battery(false)}}}, page(0, false));
        MovesEvenly({"system_battery_goes_and_comes", {{3, battery(false)}, {10, battery(true)}}}, page(0, true));
        MovesEvenly({"system_battery_goes_from_memory", {{3, battery(false)}}}, page(3, true));
        MovesEvenly({"system_battery_goes_from_its_page", {{3, battery(false)}}}, page(6, true));
        MovesEvenly({"system_opens_as_battery_goes", {{3, battery(false)}, {8, [] { System::shown = 3; }}}}, page(0, true));
        NothingIsPaintedBlack();
        TheCountPopsIn();
        System::shown = 0;
        g_state.system.Edit() = {};
    });
}
void TheMusicKeepsUp() {
    WhileSettingsChange([](const Settings& kept, const std::function<void()>& base) {
        const auto seconds = [](bool on) { return [on] { g_shown.secondsCollapsed = on; }; };
        PlayTheMadeUpSong();
        GoToTab(Tab::Media);
        g_state.media.Edit().playing.reported = false;
        const auto music = [&](bool words) {
            return [&, words] {
                base();
                g_shown.mediaPillClock = g_shown.collapsedLyrics = true;
                Media::g_ui.lyricsOpen = words;
                g_state.media.Edit().positionTicks = 49000LL * 10000, ++g_state.media.Edit().seeks;
            };
        };
        const auto sings = [](bool on) { return [on] { g_shown.karaokeLyrics = on; }; };
        const auto total = [](bool on) { return [on] { g_shown.showTotalTime = on; }; };
        MovesEvenly({"music_24_hours", {{3, HoursOnTheClock(true)}}, IslandKind::Media, true}, music(false));
        MovesEvenly({"music_24_hours_and_back", {{3, HoursOnTheClock(true)}, {10, HoursOnTheClock(false)}}, IslandKind::Media, true}, music(false));
        MovesEvenly({"music_seconds", {{3, seconds(true)}}, IslandKind::Media, true}, music(false));
        MovesEvenly({"music_sings_along", {{3, sings(false)}}, IslandKind::Media, true}, music(false));
        MovesEvenly({"words_sing_along", {{3, sings(false)}}, IslandKind::Media}, music(true));
        MovesEvenly({"words_sing_along_and_back", {{3, sings(false)}, {8, sings(true)}}, IslandKind::Media}, music(true));
        MovesEvenly({"player_total_time", {{3, total(!kept.showTotalTime)}}, IslandKind::Media}, music(false));
        MovesEvenly({"player_total_time_and_back", {{3, total(!kept.showTotalTime)}, {10, total(kept.showTotalTime)}}, IslandKind::Media}, music(false));
        Media::g_ui.lyricsOpen = false;
    });
}
// With music, the island at rest isn't cut to its shape, so nothing on it may stick out while it changes.
void TheOutlineStays(const char* name, const std::function<void()>& act) {
    const auto step = [] {
        const Activity open = Open(IslandKind::Media);
        g_now += 1.0 / 60.0;
        g_renderer->Render(g_state, g_shown, open, std::nullopt, 0.0f, open.width, open.height, false, false, g_now);
        return Capture();
    };
    for (int i = 0; i < 90; ++i) step();
    const Picture rest = step();
    act();
    size_t most = 0;
    for (int i = 0; i < 40; ++i) {
        const Picture now = step();
        size_t out = now.bgra.size() == rest.bgra.size() ? 0 : now.bgra.size();
        for (size_t k = 3; k < std::min(now.bgra.size(), rest.bgra.size()); k += 4) out += std::abs(int(now.bgra[k]) - int(rest.bgra[k])) > 2;
        most = std::max(most, out);
    }
    if (most) ++g_failures, std::printf("  FAILED %s: %zu pixels of its outline change\n", name, most);
}
void TheWeatherKeepsUp() {
    WhileSettingsChange([](const Settings&, const std::function<void()>& base) {
        AddForecast();
        GoToTab(Tab::Weather);
        const auto page = [&](std::vector<int> pages, int mode = 0) {
            return [&, pages, mode] { base(), Weather::mode = mode, g_shown.weatherTabs = pages, g_state.weather.Edit().lastUpdated = g_now; };
        };
        const auto pages = [](std::vector<int> to) { return [to] { Weather::PagesChanged(g_shown.weatherTabs, to), g_shown.weatherTabs = to; }; };
        const std::vector<int> every{0, 1, 2, 3, 4, 5, 6};
        MovesEvenly({"weather_24_hours", {{3, HoursOnTheClock(true)}}}, page(every));
        MovesEvenly({"weather_24_hours_and_back", {{3, HoursOnTheClock(true)}, {10, HoursOnTheClock(false)}}}, page(every));
        MovesEvenly({"weather_fewer_pages", {{3, pages({0, 2, 5})}}}, page(every, 2));
        MovesEvenly({"weather_more_pages", {{3, pages(every)}}}, page({0, 2, 5}, 5));
        MovesEvenly({"weather_fewer_pages_and_back", {{3, pages({0, 2, 5})}, {10, pages(every)}}}, page(every, 2));
        MovesEvenly({"weather_shown_page_goes", {{3, pages({0, 1})}}}, page(every, 4));
        MovesEvenly({"weather_one_page", {{3, pages({0})}}}, page(every));
        MovesEvenly({"weather_one_page_and_back", {{3, pages({0})}, {8, pages({0, 1})}}}, page(every));
        const auto units = [](bool imperial) { return [imperial] { g_shown.weatherFahrenheit = imperial; }; };
        for (const auto& [name, mode] : {std::pair{"rain_other_units", 1}, {"wind_other_units", 2}, {"humidity_other_units", 4}, {"visibility_other_units", 5}, {"pressure_other_units", 6}}) {
            MovesEvenly({.name = name, .acts = {{3, units(true)}}, .counts = true}, page(every, mode));
        }
        MovesEvenly({.name = "wind_other_units_and_back", .acts = {{3, units(true)}, {10, units(false)}}, .counts = true}, page(every, 2));
        MovesEvenly({.name = "pressure_other_units_and_on", .acts = {{3, units(true)}, {10, [] { Weather::mode = 2; }}}, .counts = true}, page(every, 6));
        const auto feels = [](bool on) { return [on] { g_shown.weatherFeelsLike = on; }; };
        MovesEvenly({.name = "weather_feels_like", .acts = {{3, feels(true)}}, .counts = true}, page(every));
        MovesEvenly({.name = "weather_feels_like_and_back", .acts = {{3, feels(true)}, {8, feels(false)}}, .counts = true}, page(every));
        page(every)();
        TheOutlineStays("weather_outline_feels_like", feels(true));
        TheOutlineStays("weather_outline_units", units(true));
        base();
        MovesEvenly({"weather_two_pages", {{3, pages({0, 1})}}}, page({0}));
        Weather::mode = 0;
    });
}
void TheToolsKeepUp() {
    WhileSettingsChange([](const Settings&, const std::function<void()>& base) {
        using namespace Tools;
        GoToTab(Tab::Control);
        const auto tools = [&](int at, int reminders) { return [&, at, reminders] { base(), SomeReminders(reminders), g_ui.page = at; }; };
        MovesEvenly({"card_24_hours", {{3, HoursOnTheClock(true)}}}, tools(ToolPage::kGrid, 1));
        MovesEvenly({"reminders_24_hours", {{3, HoursOnTheClock(true)}}}, tools(ToolPage::kReminders, 4));
        MovesEvenly({"reminders_24_hours_and_back", {{3, HoursOnTheClock(true)}, {10, HoursOnTheClock(false)}}}, tools(ToolPage::kReminders, 4));
        const auto timer = [&] { tools(ToolPage::kTimer, 0)(), StartTimer(ToolMs(25 * 60 * 1000), L""); };
        g_eachFrame = [] { ToolsNow().timer.endsAt = ToolClock::now() + ToolMs(299900); };   // its seconds stay
        MovesEvenly({"timer_24_hours", {{3, HoursOnTheClock(true)}}}, timer);
        const auto both = [&] {   // the timer is paused, and the stopwatch runs
            timer();
            g_ui.page = ToolPage::kGrid;   // the time stays on the pill
            ToggleTimer();
            ToolsNow().stopwatch = {.running = true};
        };
        g_eachFrame = [] { ToolsNow().timer.endsAt = ToolClock::now() + ToolMs(299900), ToolsNow().stopwatch.startedAt = ToolClock::now() - ToolMs(83100); };
        MovesEvenly({.name = "pill_timer_resumes", .acts = {{3, ToggleTimer}}, .closed = true, .tool = true}, both);
        MovesEvenly({.name = "pill_timer_resumes_and_pauses", .acts = {{3, ToggleTimer}, {9, ToggleTimer}}, .closed = true, .tool = true}, both);
        ToolsNow().stopwatch = {};
        ResetTimer();
        const auto key = [](WPARAM which) { return [which] { FormKeyDown(which, false, false); }; };
        const auto form = [&] {
            tools(0, 0)();
            OpenReminderForm(0, g_shown);
            IslandKeys::active = true;
            g_form.message.Set(L"Take the sourdough out of the oven before it burns the kitchen");
        };
        g_eachFrame = [] { g_form.caretAt = g_now; };
        MovesEvenly({"long_name_tab", {{3, [] { FocusNextField(1); }}}}, form);
        MovesEvenly({"long_name_home", {{3, key(VK_HOME)}}}, form);
        MovesEvenly({"long_name_home_and_end", {{3, key(VK_HOME)}, {10, key(VK_END)}}}, form);
        const auto starts = [=](int on) { return [=] { g_shown.firstDayOfWeek = on, PublishShown(); }; };
        const auto picker = [&] { form(), starts(0)(), g_ui.page = ToolPage::kDatePicker, g_form.picking = g_form.day; };
        MovesEvenly({"picker_starts_on_monday", {{3, starts(1)}}}, picker);
        MovesEvenly({"picker_starts_on_monday_and_back", {{3, starts(1)}, {10, starts(0)}}}, picker);
        MovesEvenly({"picker_starts_on_monday_in_another_month", {{3, starts(1)}, {8, [] { MovePickerMonth(1); }}}}, picker);
        // What is typed shows at once, also while the text is on its way.
        form();
        for (int i = 0; i < 60; ++i) Shot(nullptr, Open(), std::nullopt, 1);
        const Animated& scroll = g_renderer->tools_.forms_.fieldScroll_;
        key(VK_HOME)();
        for (int i = 0; i < 4; ++i) Shot(nullptr, Open(), std::nullopt, 1);
        const bool glided = scroll.value > 1.0f;
        g_form.message.Insert(L"B");
        Shot(nullptr, Open(), std::nullopt, 1);
        if (!glided || scroll.value != 0.0f) ++g_failures, std::printf("  FAILED: Home glides (%d), and a letter ends that at once (%.1f)\n", glided, scroll.value);
        g_eachFrame = nullptr;
        IslandKeys::active = false;
        g_form = {};
        g_ui.page = 0;
        SomeReminders(3);
        GoToTab(Tab::Calendar);
        MovesEvenly({"calendar_reminders_24_hours", {{3, HoursOnTheClock(true)}}}, base);
    });
}
int main() {
    g_write = wcsstr(GetCommandLineW(), L"--write") != nullptr;
    g_readmes = wcsstr(GetCommandLineW(), L"--readmes") != nullptr;
    if (g_readmes) g_size *= 2.0f;
    HDESK desk = CreateDesktopW(L"IslandShots", nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desk || !SetThreadDesktop(desk)) {
        std::printf("screenshot tests skipped: no desktop to run them on\n");
        return 2;
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&g_wic));
    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.lpszClassName = L"IslandShots";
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
    Renderer renderer;
    g_renderer = &renderer;
    if (!g_wic || !renderer.Initialize(window)) {
        std::printf("screenshot tests skipped: can't draw here\n");
        return 2;
    }
    SomethingToShow();
    // Each group has a run of its own, so they can be drawn at the same time (see PARTS in build.py).
    struct Part { void (*draw)(); const wchar_t* film = nullptr; };
    constexpr Part kParts[] = {{ThePills}, {TheAlerts}, {TheTabs}, {TheTimesIn24Hours}, {TheFullTabs}, {Music}, {Covers}, {TheTools}, {TheSystemMovesEvenly}, {TheWeatherMovesEvenly}, {TheToolsMoveEvenly}, {TheClockMovesEvenly}, {TheMusicMovesEvenly}, {TheClosedIslandKeepsUp}, {TheSystemKeepsUp}, {TheMusicKeepsUp}, {TheWeatherKeepsUp}, {TheToolsKeepUp}, {TheReadmes},
                               {FilmTheTabs, L"tabs"}, {FilmMedia, L"media"}, {FilmTheClosedMusic, L"closed-music"}, {FilmTheIdleIsland, L"idle"}, {FilmAlerts, L"alerts"},
                               {FilmTheWeather, L"weather-pages"}, {FilmTheSystem, L"system-pages"}, {FilmTheIsland, L"island"}, {FilmTheToggles, L"quick-toggles"},
                               {FilmTheKeys, L"keyboard"}, {FilmControlCenter, L"control-center"}, {FilmTimer, L"timer"},
                               {FilmStopwatch, L"stopwatch"}, {FilmTheClosedClock, L"closed-everything"}};
    const wchar_t* part = wcsstr(GetCommandLineW(), L"--part=");
    for (int i = 0; i < static_cast<int>(std::size(kParts)); ++i) {
        if ((!part || _wtoi(part + 7) == i) && (!kParts[i].film || Wanted(kParts[i].film))) kParts[i].draw();
    }
    std::printf(g_failures ? "%d picture(s) changed\n" : g_write || g_readmes ? "pictures written\n" : "all pictures look the same\n", g_failures);
    return g_failures ? 1 : 0;
}
