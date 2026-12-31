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

// Follows an output's mute state and volume, so nothing polls them.
struct OutputVolumeCallback : winrt::implements<OutputVolumeCallback, IAudioEndpointVolumeCallback> {
	explicit OutputVolumeCallback(std::wstring output) : output_(std::move(output)) {}
	HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA data) override {
		if (!data) return S_OK;
		PostEvent(VolumeReported{output_, data->fMasterVolume, data->bMuted != FALSE});
		return S_OK;
	}

   private:
	const std::wstring output_;
};

// On g_audioWork only, but for the last. They are never let go of: the process ends right after the last of the work.
ComPtr<IMMDeviceEnumerator> g_deviceEnumerator;
ComPtr<IAudioEndpointVolume> g_outputVolume;
winrt::com_ptr<OutputVolumeCallback> g_outputVolumeCallback;
winrt::com_ptr<DeviceNotifyClient> g_deviceNotifyClient;
std::atomic<bool> g_outputFound{false};

// Any output, whether in use or not: one just picked on the island may not be yet.
ComPtr<IAudioEndpointVolume> VolumeOf(const std::wstring& output) {
	const auto devices = DeviceEnumerator();
	ComPtr<IMMDevice> device;
	if (!devices || output.empty() || FAILED(devices->GetDevice(output.c_str(), &device))) return nullptr;
	return Activate<IAudioEndpointVolume>(device.Get(), __uuidof(IAudioEndpointVolume));
}

// Anew each time, also for the same output: it may have been disconnected meanwhile.
void WatchOutputVolume(const std::wstring& output) {
	if (g_outputVolume) g_outputVolume->UnregisterControlChangeNotify(g_outputVolumeCallback.get());
	g_outputVolume = VolumeOf(output);
	g_outputFound = g_outputVolume != nullptr;
	if (!g_outputVolume) return;
	g_outputVolumeCallback = winrt::make_self<OutputVolumeCallback>(output);
	g_outputVolume->RegisterControlChangeNotify(g_outputVolumeCallback.get());
	BOOL muted = FALSE;
	float level = 0.0f;
	if (SUCCEEDED(g_outputVolume->GetMute(&muted)) && SUCCEEDED(g_outputVolume->GetMasterVolumeLevelScalar(&level))) {
		PostEvent(VolumeReported{output, level, muted != FALSE});
	}
}

void WatchDevices() {
	if (g_deviceEnumerator) return;
	g_deviceEnumerator = DeviceEnumerator();
	if (!g_deviceEnumerator) return;
	g_deviceNotifyClient = winrt::make_self<DeviceNotifyClient>();
	g_deviceEnumerator->RegisterEndpointNotificationCallback(g_deviceNotifyClient.get());
}

void SetOutputMute(const std::wstring& output, bool muted) {
	g_audioWork.Post([output, muted] {
		if (const auto volume = VolumeOf(output)) volume->SetMute(muted, nullptr);
	});
}

// A drag sends many levels, so the queue applies only the newest for each output.
std::mutex g_levelsMutex;
std::map<std::wstring, float> g_levelsWanted;   // by the output's id
void SetOutputVolume(const std::wstring& output, float level) {
	{
		std::lock_guard lock(g_levelsMutex);
		if (!g_levelsWanted.insert_or_assign(output, level).second) return;   // on its way already
	}
	g_audioWork.Post([output] {
		std::unique_lock lock(g_levelsMutex);
		const float newest = g_levelsWanted.extract(output).mapped();
		lock.unlock();
		if (const auto volume = VolumeOf(output)) volume->SetMasterVolumeLevelScalar(newest, nullptr);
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
		WatchDevices();
		AudioDevices outputs{.list = ListAudioDevices(eRender)};
		winrt::guid container{};
		for (const AudioOutput& output : outputs.list) if (output.isDefault) outputs.inUse.reported = output.id, container = output.container;
		std::wstring name = announced && CurrentSettings()->outputPill ? outputs.Name() : std::wstring();
		PostEvent(OutputsListed{std::move(outputs.list)});
		WatchOutputVolume(outputs.inUse.reported);   // its volume counts only once it is known to be in use
		if (!name.empty()) PostEvent(Alerts::OutputChanged{std::move(name), container});
	});
}
