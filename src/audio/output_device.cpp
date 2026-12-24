
// The default output
//
// Its volume, whether it is a Bluetooth one (its lyrics have an offset of their own), and which others there are. Windows
// says when any of that changes; nothing here is polled. Asking takes some milliseconds, so it happens on g_audioWork.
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
    // The list is another one. If there was no output to follow, this may be one.
    static HRESULT Others() {
        FollowOutput(false);
        return S_OK;
    }
};

// Keeps the default output's mute state and volume current, so the speaker button and the volume slider never poll.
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

void SetOutputMute(bool muted) {
    g_audioWork.Post([muted] {
        if (ComPtr<IAudioEndpointVolume> volume = VolumeOf(eRender)) volume->SetMute(muted, nullptr);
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
        if (ComPtr<IAudioEndpointVolume> volume = VolumeOf(eRender)) volume->SetMasterVolumeLevelScalar(want, nullptr);
    });
}

// "BTH*" enumerator names (BTHENUM, BTHHFENUM, BTHLEENUM) mean a Bluetooth endpoint.
void UpdateDefaultOutputBluetoothFlag(IMMDevice* device) {
    // PKEY_Device_EnumeratorName {A45C254E-DF1C-4EFD-8020-67D146A850E0}, 24
    static const PROPERTYKEY kPkeyEnumeratorName = {
        {0xA45C254E, 0xDF1C, 0x4EFD, {0x80, 0x20, 0x67, 0xD1, 0x46, 0xA8, 0x50, 0xE0}}, 24};

    bool isBluetooth = false;
    bool readFailed = false;
    if (device) {
        readFailed = true;
        ComPtr<IPropertyStore> store;
        if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store)) && store) {
            unique_prop value;
            if (SUCCEEDED(store->GetValue(kPkeyEnumeratorName, &value))) {
                readFailed = false;
                isBluetooth = value.vt == VT_LPWSTR && value.pwszVal &&
                              _wcsnicmp(value.pwszVal, L"BTH", 3) == 0;
            }
        }
    }

    if (readFailed) {
        static bool s_loggedReadFailure = false;
        if (!s_loggedReadFailure) {
            s_loggedReadFailure = true;
            Wh_Log(L"Lyrics sync: could not read the output's enumerator name; treating it as non-Bluetooth.");
        }
    }

    static bool s_logged = false;
    const bool changed = g_defaultOutputIsBluetooth.exchange(isBluetooth, std::memory_order_relaxed) != isBluetooth;
    if (changed || !s_logged) {
        s_logged = true;
        Wh_Log(L"Lyrics sync: default audio output is %s.", isBluetooth ? L"Bluetooth" : L"not Bluetooth");
    }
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
    UpdateDefaultOutputBluetoothFlag(device.Get());
    WatchOutputVolume(device.Get());
    g_outputFound = device != nullptr;
}

// Looks at the output and the others again. `announce`: another program picked it, so the island says which one it is.
// Any thread. Plugging something in is several changes at once, which are looked at together.
void FollowOutput(bool announce) {
    static std::atomic<bool> posted{false}, news{false};
    if (announce) news = true;
    if (posted.exchange(true)) return;
    g_audioWork.Post([] {
        posted = false;
        const bool announced = news.exchange(false);
        BindOutputDevice();
        AudioDevices outputs{.list = ListAudioDevices(eRender)};
        for (const AudioOutput& output : outputs.list) if (output.isDefault) outputs.inUse.reported = output.id;
        std::wstring name = announced && CurrentSettings()->outputPill ? outputs.Name() : std::wstring();
        PostEvent(OutputsListed{std::move(outputs.list)});
        if (!name.empty()) PostEvent(Alerts::OutputChanged{std::move(name)});
    });
}
