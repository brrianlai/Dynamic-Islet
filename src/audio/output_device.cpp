// The default output
//
// Its volume, and the other outputs. Windows
// says when any of that changes. Asking takes some milliseconds, so it happens on g_audioWork.
void FollowOutput(bool announce);

// Windows calls these on threads of its own, and doesn't allow asking for anything meanwhile.
struct DeviceNotifyClient : winrt::implements<DeviceNotifyClient, IMMNotificationClient> {
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override {
        if (flow == eRender && role == eConsole) {
            ++g_audioEndpointVersion;
            FollowOutput(NowSeconds() - g_selfAudioSwitchAt.load(std::memory_order_relaxed) >= 2.0);   // one picked on the island shows there already
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return Others(); }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return Others(); }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return Others(); }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY key) override { return IsNameOfDevice(key) ? Others() : S_OK; }

   private:
    // If there was no output to follow, this may be one.
    static HRESULT Others() {
        FollowOutput(false);
        return S_OK;
    }
};

// Follows the default output's mute state and volume, so nothing polls them.
struct OutputVolumeCallback : winrt::implements<OutputVolumeCallback, IAudioEndpointVolumeCallback> {
    HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA data) override {
        if (!data) return S_OK;
        PostEvent(VolumeReported{data->fMasterVolume, data->bMuted != FALSE});
        return S_OK;
    }
};

// On g_audioWork only, but for the last. They are never let go of: the process ends right after the last of the work.
ComPtr<IMMDeviceEnumerator> g_deviceEnumerator;
ComPtr<IAudioEndpointVolume> g_outputVolume;
winrt::com_ptr<OutputVolumeCallback> g_outputVolumeCallback;
winrt::com_ptr<DeviceNotifyClient> g_deviceNotifyClient;
std::atomic<bool> g_outputFound{false};

void UnwatchOutputVolume() {
    if (g_outputVolume && g_outputVolumeCallback) g_outputVolume->UnregisterControlChangeNotify(g_outputVolumeCallback.get());
    g_outputVolume.Reset();
}

void WatchOutputVolume(IMMDevice* device) {
    UnwatchOutputVolume();
    if (!device) return;
    if (!g_outputVolumeCallback) g_outputVolumeCallback = winrt::make_self<OutputVolumeCallback>();
    g_outputVolume = Activate<IAudioEndpointVolume>(device, __uuidof(IAudioEndpointVolume));
    if (!g_outputVolume) return;
    BOOL muted = FALSE;
    float level = 0.0f;
    if (SUCCEEDED(g_outputVolume->GetMute(&muted)) && SUCCEEDED(g_outputVolume->GetMasterVolumeLevelScalar(&level))) {
        PostEvent(VolumeReported{level, muted != FALSE});
    }
    g_outputVolume->RegisterControlChangeNotify(g_outputVolumeCallback.get());
}

void BindOutputDevice() {
    if (!g_deviceNotifyClient) g_deviceNotifyClient = winrt::make_self<DeviceNotifyClient>();
    if (!g_deviceEnumerator) {
        g_deviceEnumerator = DeviceEnumerator();
        if (!g_deviceEnumerator) return;
        g_deviceEnumerator->RegisterEndpointNotificationCallback(g_deviceNotifyClient.get());
    }

    ComPtr<IMMDevice> device;
    g_deviceEnumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
    WatchOutputVolume(device.Get());
    g_outputFound = g_outputVolume != nullptr;
}

// Ordinary writes use the watched interface. If it is missing or the write fails, bind the default endpoint once.
template <typename Endpoint, typename Bind, typename Write>
void WriteOutputVolume(const Endpoint& volume, Bind bind, Write write) {
    if (volume && SUCCEEDED(write(volume.Get()))) return;
    bind();
    if (volume) write(volume.Get());
}

void SetOutputMute(bool muted) {
    g_audioWork.Post([muted] {
        WriteOutputVolume(g_outputVolume, BindOutputDevice, [muted](IAudioEndpointVolume* volume) { return volume->SetMute(muted, nullptr); });
    });
}

// A drag sends many levels, so the queue applies only the newest.
std::atomic<float> g_outputLevelWanted{-1.0f};
std::atomic<bool> g_outputLevelPosted{false};
void SetOutputVolume(float level) {
    g_outputLevelWanted = level;
    if (g_outputLevelPosted.exchange(true)) return;
    g_audioWork.Post([] {
        g_outputLevelPosted = false;
        const float want = g_outputLevelWanted.exchange(-1.0f);
        if (want < 0.0f) return;
        WriteOutputVolume(g_outputVolume, BindOutputDevice, [want](IAudioEndpointVolume* volume) { return volume->SetMasterVolumeLevelScalar(want, nullptr); });
    });
}

// Any thread. Plugging something in is several changes at once, which are looked at together. `announce`: another
// program picked it, so the island says which one it is.
void FollowOutput(bool announce) {
    static std::atomic<bool> posted{false}, news{false};
    if (announce) news = true;
    if (posted.exchange(true)) return;
    g_audioWork.Post([] {
        posted = false;
        const bool announced = news.exchange(false);
        BindOutputDevice();
        AudioDevices outputs{.list = ListAudioDevices(eRender)};
        winrt::guid container{};
        for (const AudioOutput& output : outputs.list) if (output.isDefault) outputs.inUse.reported = output.id, container = output.container;
        std::wstring name = announced && CurrentSettings()->outputPill ? outputs.Name() : std::wstring();
        PostEvent(OutputsListed{std::move(outputs.list)});
        if (!name.empty()) PostEvent(Alerts::OutputChanged{std::move(name), container});
    });
}
