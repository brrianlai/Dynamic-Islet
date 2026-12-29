// The default output
//
// Its volume, and the other outputs. Windows
// says when any of that changes. Asking takes some milliseconds, so it happens on g_audioWork.
void FollowOutput(bool announce);

// Each version names one endpoint. A callback can announce B before the audio queue
// binds it. If the lookup already sees C, writes for B must not inherit C's interface.
// Only publication takes this lock. Neither Windows calls nor queued work run under it.
namespace DefaultOutput {
std::mutex mutex;
std::wstring expectedId;

void Announce(LPCWSTR id) {
	std::lock_guard lock(mutex);
	expectedId = id ? id : L"";
	++g_audioEndpointVersion;
}

unsigned Confirm(unsigned observed, const std::wstring& id) {
	std::lock_guard lock(mutex);
	if (observed != g_audioEndpointVersion.load()) return observed;   // superseded during lookup
	if (id != expectedId) {
		expectedId = id;
		++g_audioEndpointVersion;
	}
	return g_audioEndpointVersion.load();
}
}

// Windows calls these on threads of its own, and doesn't allow asking for anything meanwhile.
struct DeviceNotifyClient : winrt::implements<DeviceNotifyClient, IMMNotificationClient> {
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR id) override {
        if (flow == eRender && role == eConsole) {
			DefaultOutput::Announce(id);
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
struct OutputBinding {
    unsigned version = 0;
    std::wstring id;

    void Update(unsigned observed, std::wstring next) {
		version = DefaultOutput::Confirm(observed, next);
		id = std::move(next);
	}
	bool Matches(unsigned asked) const { return version == asked && !id.empty(); }
} g_boundOutput;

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

// Looks the output up until it stayed the same meanwhile, and returns the version that what was found belongs to.
template <typename Lookup>
unsigned LookUpCurrentOutput(Lookup lookup) {
    unsigned version;
    do {
        version = g_audioEndpointVersion.load();
        lookup();
    } while (version != g_audioEndpointVersion.load());
    return version;
}

void BindOutputDevice() {
    if (!g_deviceNotifyClient) g_deviceNotifyClient = winrt::make_self<DeviceNotifyClient>();
    if (!g_deviceEnumerator) {
        g_deviceEnumerator = DeviceEnumerator();
        if (!g_deviceEnumerator) return;
        g_deviceEnumerator->RegisterEndpointNotificationCallback(g_deviceNotifyClient.get());
    }

    ComPtr<IMMDevice> device;
    const unsigned observed = LookUpCurrentOutput([&] { g_deviceEnumerator->GetDefaultAudioEndpoint(eRender, eConsole, device.ReleaseAndGetAddressOf()); });
    wil::unique_cotaskmem_string id;
    g_boundOutput.Update(observed, device && SUCCEEDED(device->GetId(&id)) ? id.get() : L"");
    WatchOutputVolume(device.Get());
    g_outputFound = g_outputVolume != nullptr;
}

// A write is for the output that was in use when it was asked for (`asked`), and is dropped once that is another: a level
// meant for speakers must not land on headphones. Ordinary writes use the watched interface. If it is missing, of an
// earlier output, or the write fails, bind the default endpoint once.
template <typename Endpoint, typename Bind, typename Write>
void WriteOutputVolume(unsigned asked, const OutputBinding& bound, const Endpoint& volume, Bind bind, Write write) {
    if (asked != g_audioEndpointVersion.load()) return;
    if (bound.Matches(asked) && volume && SUCCEEDED(write(volume.Get()))) return;
    bind();
    if (bound.Matches(asked) && asked == g_audioEndpointVersion.load() && volume) write(volume.Get());
}

void SetOutputMute(bool muted) {
    g_audioWork.Post([muted, asked = g_audioEndpointVersion.load()] {
        WriteOutputVolume(asked, g_boundOutput, g_outputVolume, BindOutputDevice, [muted](IAudioEndpointVolume* volume) { return volume->SetMute(muted, nullptr); });
    });
}

// A drag sends many levels, so the queue applies only the newest.
struct OutputLevel {
    float level = -1.0f;   // none wanted
    unsigned asked = 0;
};
std::atomic<OutputLevel> g_outputLevelWanted{};
std::atomic<bool> g_outputLevelPosted{false};
void SetOutputVolume(float level) {
    g_outputLevelWanted = {level, g_audioEndpointVersion.load()};
    if (g_outputLevelPosted.exchange(true)) return;
    g_audioWork.Post([] {
        g_outputLevelPosted = false;
        const OutputLevel want = g_outputLevelWanted.exchange({});
        if (want.level < 0.0f) return;
        WriteOutputVolume(want.asked, g_boundOutput, g_outputVolume, BindOutputDevice,
                          [level = want.level](IAudioEndpointVolume* volume) { return volume->SetMasterVolumeLevelScalar(level, nullptr); });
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
