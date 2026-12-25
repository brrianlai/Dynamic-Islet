// Listens to what the computer plays, for the bars. Only while they are on screen and move.

// The sound on its way to the default output.
class Loopback {
   public:
    static std::optional<Loopback> Open() {
        Loopback loopback;
        const auto devices = DeviceEnumerator();
        ComPtr<IMMDevice> output;
        constexpr REFERENCE_TIME kRoom = 200 * kTicksPerMs;
        if (!devices || FAILED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &output)) ||
            !(loopback.client_ = Activate<IAudioClient>(output.Get(), __uuidof(IAudioClient)))) return std::nullopt;
        // On its own: out_param only hands the format over at the end of the whole statement.
        if (FAILED(loopback.client_->GetMixFormat(wil::out_param(loopback.format_)))) return std::nullopt;
        if (FAILED(loopback.client_->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, kRoom, 0, loopback.format_.get(), nullptr)) ||
            FAILED(loopback.client_->GetService(IID_PPV_ARGS(&loopback.capture_))) || FAILED(loopback.client_->Start())) return std::nullopt;
        return loopback;
    }
    Loopback(Loopback&&) = default;
    ~Loopback() {
        if (client_) client_->Stop();
    }

    enum class Heard { Nothing, Something, Broken };
    // What has come since the last time. Broken when the output is gone.
    Heard Read(Spectrum& spectrum) {
        Heard heard = Heard::Nothing;
        for (;;) {
            BYTE* data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            const HRESULT result = capture_->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
            if (FAILED(result)) return Heard::Broken;
            if (result == AUDCLNT_S_BUFFER_EMPTY || frames == 0) break;
            heard = Heard::Something;
            if (flags & AUDCLNT_BUFFERFLAGS_SILENT) spectrum.Silence();
            else spectrum.Hear(data, frames, *format_);
            capture_->ReleaseBuffer(frames);
        }
        if (heard == Heard::Nothing) spectrum.Silence();
        return heard;
    }

   private:
    Loopback() = default;
    ComPtr<IAudioClient> client_;
    ComPtr<IAudioCaptureClient> capture_;
    wil::unique_cotaskmem_ptr<WAVEFORMATEX> format_;
};

// Until the bars are gone, the output changes or it breaks.
void ListenTo(Loopback& loopback, Spectrum& spectrum) {
    constexpr double kStalled = 5.0;   // Windows sometimes stops sending while something plays
    const unsigned output = g_audioEndpointVersion.load();
    double heardAt = NowSeconds();
    while (WaitForSingleObject(g_stopEvent, 16) == WAIT_TIMEOUT && g_audioCaptureNeeded.load() && output == g_audioEndpointVersion.load()) {
        const Loopback::Heard heard = loopback.Read(spectrum);
        if (heard == Loopback::Heard::Broken) return;
        for (int band = 0; band < kSpectrumBands; ++band) g_bands[band].store(spectrum.Now()[static_cast<size_t>(band)], std::memory_order_relaxed);
        const double now = NowSeconds();
        if (heard == Loopback::Heard::Something) heardAt = now;
        else if (now - heardAt > kStalled && CurrentState()->media->playing.reported) return;
    }
}

DWORD WINAPI AudioThreadProc(void*) {
    SetThreadDescription(GetCurrentThread(), L"Island: audio");
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    const auto leave = wil::scope_exit([&] { if (com) CoUninitialize(); });
    Spectrum spectrum;
    const HANDLE events[] = {g_stopEvent, g_audioWake.get()};
    DWORD wait = 0;
    while (WaitForMultipleObjects(ARRAYSIZE(events), events, FALSE, wait) != WAIT_OBJECT_0) {
        wait = INFINITE;   // until there are bars
        if (!g_audioCaptureNeeded.load()) continue;
        std::optional<Loopback> loopback = Loopback::Open();
        if (loopback) ListenTo(*loopback, spectrum);
        else for (auto& band : g_bands) band.store(0.0f, std::memory_order_relaxed);   // or the bars would stand still as they were
        wait = loopback ? 0 : 2500;   // there may be no output at all
    }
    return 0;
}
