// The settings in force. A published copy is never changed: LoadSettings() (Windhawk's settings thread) and the
// monitor's DPI check publish a new one. The lock only covers the pointer.
std::mutex g_settingsMutex;   // leaf lock: never take another while holding it
std::shared_ptr<const Settings> g_publishedSettings = std::make_shared<Settings>();

std::shared_ptr<const Settings> CurrentSettings() {
    std::lock_guard lock(g_settingsMutex);
    return g_publishedSettings;
}

// The spectrum changes with every audio packet, so it lives outside the published state and is read lock-free: 0..1 per
// band, low to high.
std::array<std::atomic<float>, kSpectrumBands> g_bands{};
std::atomic<uint64_t> g_artGenerationCounter = 0;

std::atomic<HWND> g_hwnd = nullptr;
HANDLE g_stopEvent = nullptr;
HANDLE g_renderThread = nullptr;
HANDLE g_audioThread = nullptr;
std::atomic<bool> g_bannersEnabled{true};
std::atomic<bool> g_respectDnd{true};
std::atomic<bool> g_isDnDActive{false};
std::atomic<unsigned> g_audioEndpointVersion{0};

// Made anew each time: it belongs to the COM apartment that asked for it, and it is cheap.
ComPtr<IMMDeviceEnumerator> DeviceEnumerator() {
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator)))) return nullptr;
    return enumerator;
}

// nullptr if there is none.
template <class T>
ComPtr<T> Activate(IMMDevice* device, const IID& id) {
    ComPtr<T> made;
    if (!device || FAILED(device->Activate(id, CLSCTX_ALL, nullptr, reinterpret_cast<void**>(made.GetAddressOf())))) return nullptr;
    return made;
}
// The output (eRender) or the microphone (eCapture) in use.
ComPtr<IAudioEndpointVolume> VolumeOf(EDataFlow flow) {
    const auto devices = DeviceEnumerator();
    ComPtr<IMMDevice> device;
    if (!devices || FAILED(devices->GetDefaultAudioEndpoint(flow, eConsole, &device))) return nullptr;
    return Activate<IAudioEndpointVolume>(device.Get(), __uuidof(IAudioEndpointVolume));
}

// For whatever asks Windows or another program for something slow.
WorkQueue g_slowWork;
// For players: one that hangs holds up nothing else.
WorkQueue g_playerWork;
// For the sound output, so that nothing else holds up the volume.
WorkQueue g_audioWork;

Signal g_notificationsWake;   // Windows has a new one, or the setting changed

Watched<bool> g_defaultOutputIsBluetooth{false};  // set by output_device.cpp

// Only while a waveform is on screen; the capture thread sleeps otherwise.
std::atomic<bool> g_audioCaptureNeeded = false;
wil::unique_handle g_audioWake{CreateEventW(nullptr, FALSE, FALSE, nullptr)};
void NeedAudio(bool need) {
    if (g_audioCaptureNeeded.exchange(need) != need && need) SetEvent(g_audioWake.get());
}
bool g_hotkeyRegistered = false;

double NowSeconds() {
    using clock = std::chrono::steady_clock;
    static const auto start = clock::now();
    return std::chrono::duration<double>(clock::now() - start).count();
}

float SmoothStep01(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
// `since`: seconds since it began to come or go.
float FadeIn(float since, FadeTime time) { return SmoothStep01((since - time.after) / time.sec); }
float FadeOut(float since, FadeTime time) { return 1.0f - FadeIn(since, time); }

// One text replacing another: the old one leaves, and the new one rises after it. With a `way` of -1, the other way.
// Large letters move no further than kMost.
struct TextTurn {
    static constexpr float kSec = 0.5f, kMost = 10.0f;   // kSec: how long all of it takes
    float goneAlpha = 0.0f, goneDy = 0.0f, alpha = 1.0f, dy = 0.0f;

    // `since`: seconds, as from MotionSince.
    static TextTurn At(float since, float px, float way = 1.0f) {
        if (since >= kSec) return {};
        const float reach = Shift(std::min(0.5f * px, kMost)) * way, slid = SpringCurve(since, Springs::kSlide);
        return {FadeOut(since, Fades::kOut), -reach * slid, FadeIn(since, Fades::kFollow), reach * (1.0f - slid)};
    }
};

// What may have changed: the loop looks at it again on its next turn. Any thread.
enum Look : uint32_t { kFrontWindow = 1, kMonitors = 2, kPower = 4, kEverything = 7 };
std::atomic<uint32_t> g_lookAgain{kEverything};
void LookAgain(Look what) { g_lookAgain |= what; }
