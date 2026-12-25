// The settings in force. A published copy is never changed: LoadSettings() (Windhawk's settings
// thread) and the monitor's DPI check publish a new one, and anyone
// still reading the old one keeps it alive. The lock only covers the pointer.
std::mutex g_settingsMutex;   // leaf lock: never take another while holding it
std::shared_ptr<const Settings> g_publishedSettings = std::make_shared<Settings>();

std::shared_ptr<const Settings> CurrentSettings() {
    std::lock_guard lock(g_settingsMutex);
    return g_publishedSettings;
}

// The spectrum changes with every audio packet, so it lives outside the published state and is
// read lock-free each frame: smoothed 0..1 magnitude per band, low to high.
std::array<std::atomic<float>, kSpectrumBands> g_bands{};
std::atomic<uint64_t> g_artGenerationCounter = 0;

HWND g_hwnd = nullptr;
HANDLE g_stopEvent = nullptr;
HANDLE g_renderThread = nullptr;
HANDLE g_audioThread = nullptr;
std::atomic<bool> g_bannersEnabled{true};
std::atomic<bool> g_respectDnd{true};
std::atomic<unsigned> g_audioEndpointVersion{0};

// The audio device enumerator. Made anew each time: it belongs to the COM apartment that asked for it, and it is cheap.
ComPtr<IMMDeviceEnumerator> DeviceEnumerator() {
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator)))) return nullptr;
    return enumerator;
}

// One of an audio device's interfaces, or nullptr.
template <class T>
ComPtr<T> Activate(IMMDevice* device, const IID& id) {
    ComPtr<T> made;
    if (!device || FAILED(device->Activate(id, CLSCTX_ALL, nullptr, reinterpret_cast<void**>(made.GetAddressOf())))) return nullptr;
    return made;
}
// The volume of the output (eRender) or the microphone (eCapture) in use.
ComPtr<IAudioEndpointVolume> VolumeOf(EDataFlow flow) {
    const auto devices = DeviceEnumerator();
    ComPtr<IMMDevice> device;
    if (!devices || FAILED(devices->GetDefaultAudioEndpoint(flow, eConsole, &device))) return nullptr;
    return Activate<IAudioEndpointVolume>(device.Get(), __uuidof(IAudioEndpointVolume));
}

// What asks Windows or another program for something and may take a while, one after another.
WorkQueue g_slowWork;
// What asks a player for something: one that hangs holds up nothing else.
WorkQueue g_playerWork;
// The same for the sound output, so that nothing else ever holds up the volume.
WorkQueue g_audioWork;

// What wakes the background tasks.
Signal g_notificationsWake;   // Windows has a new one, or the setting changed

Watched<bool> g_defaultOutputIsBluetooth{false};  // set by output_device.cpp, event-driven

// The sound is captured only while a waveform is on screen; the capture thread sleeps otherwise.
std::atomic<bool> g_audioCaptureNeeded = false;
wil::unique_handle g_audioWake{CreateEventW(nullptr, FALSE, FALSE, nullptr)};
void NeedAudio(bool need) {
    if (g_audioCaptureNeeded.exchange(need) != need && need) SetEvent(g_audioWake.get());
}
bool g_hotkeyRegistered = false;


std::atomic<bool> g_isDnDActive = false;
void* g_wnfDndSubscription = nullptr;
void* g_wnfToastSubscriptions[2] = {};

constexpr GUID kSubTypeIeeeFloat = {
    0x00000003,
    0x0000,
    0x0010,
    {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71},
};

double NowSeconds() {
    using clock = std::chrono::steady_clock;
    static const auto start = clock::now();
    return std::chrono::duration<double>(clock::now() - start).count();
}

float Clamp(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

// Smoothstep easing (ease in / ease out).
float SmoothStep01(float t) {
    t = Clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// A text that takes the place of another: the old one leaves and the new one rises after it, or both the other way with a `way`
// of -1. They go half as far as the letters are large, but large ones no further than kMost.
struct TextTurn {
    static constexpr float kSec = 0.5f, kMost = 10.0f;   // kSec: how long all of it takes
    float goneAlpha = 0.0f, goneDy = 0.0f, alpha = 1.0f, dy = 0.0f;

    // `since`: seconds, as from MotionSince.
    static TextTurn At(float since, float px, float way = 1.0f) {
        if (since >= kSec) return {};
        const float reach = Shift(std::min(0.5f * px, kMost)) * way, slid = SpringCurve(since, Springs::kSlide);
        return {1.0f - SmoothStep01(since / 0.14f), -reach * slid, SmoothStep01((since - 0.05f) / 0.22f), reach * (1.0f - slid)};
    }
};

int ClampInt(int v, int lo, int hi) {
    return std::max(lo, std::min(hi, v));
}

// What Windows said may be different: the loop looks at it again on its next turn. Any thread.
enum Look : uint32_t { kFrontWindow = 1, kMonitors = 2, kPower = 4, kEverything = 7 };
std::atomic<uint32_t> g_lookAgain{kEverything};
void LookAgain(Look what) { g_lookAgain |= what; }
