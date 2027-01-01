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

// The output that is followed. It owns the interface and the callback for as long as the one is registered with the other.
class WatchedOutput {
   public:
	WatchedOutput() = default;
	WatchedOutput(const WatchedOutput&) = delete;
	WatchedOutput& operator=(const WatchedOutput&) = delete;
	~WatchedOutput() { Stop(); }

	// Instead of the one before. False if Windows won't say what its volume is, or when it changes: worth another try.
	bool Follow(const std::wstring& output, ComPtr<IAudioEndpointVolume> volume) {
		Stop();
		if (!volume) return false;
		auto callback = winrt::make_self<OutputVolumeCallback>(output);
		const bool registered = SUCCEEDED(volume->RegisterControlChangeNotify(callback.get()));
		if (registered) volume_ = volume, callback_ = std::move(callback);
		BOOL muted = FALSE;
		float level = 0.0f;
		const bool known = SUCCEEDED(volume->GetMute(&muted)) && SUCCEEDED(volume->GetMasterVolumeLevelScalar(&level));
		if (known) PostEvent(VolumeReported{output, level, muted != FALSE});
		return registered && known;
	}
	void Stop() {
		if (volume_) volume_->UnregisterControlChangeNotify(callback_.get());
		volume_.Reset();
		callback_ = nullptr;
	}

   private:
	ComPtr<IAudioEndpointVolume> volume_;
	winrt::com_ptr<OutputVolumeCallback> callback_;
};

// The same for the news about all outputs, which stays registered once it is.
class WatchedDevices {
   public:
	bool Follow(ComPtr<IMMDeviceEnumerator> devices) {
		if (!devices) return false;
		auto client = winrt::make_self<DeviceNotifyClient>();
		if (FAILED(devices->RegisterEndpointNotificationCallback(client.get()))) return false;
		devices_ = std::move(devices), client_ = std::move(client);
		return true;
	}
	bool Following() const { return devices_ != nullptr; }

   private:
	ComPtr<IMMDeviceEnumerator> devices_;
	winrt::com_ptr<DeviceNotifyClient> client_;
};

// On g_audioWork only, but for the last. They are never let go of: the process ends right after the last of the work.
WatchedDevices g_watchedDevices;
WatchedOutput g_watchedOutput;
std::atomic<bool> g_outputFollowed{false};   // else the loop asks again now and then

// Any output, whether in use or not: one just picked on the island may not be yet.
ComPtr<IAudioEndpointVolume> VolumeOf(const std::wstring& output) {
	const auto devices = DeviceEnumerator();
	ComPtr<IMMDevice> device;
	if (!devices || output.empty() || FAILED(devices->GetDevice(output.c_str(), &device))) return nullptr;
	return Activate<IAudioEndpointVolume>(device.Get(), __uuidof(IAudioEndpointVolume));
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
		const bool devices = g_watchedDevices.Following() || g_watchedDevices.Follow(DeviceEnumerator());
		AudioDevices outputs{.list = ListAudioDevices(eRender)};
		winrt::guid container{};
		for (const AudioOutput& output : outputs.list) if (output.isDefault) outputs.inUse.reported = output.id, container = output.container;
		std::wstring name = announced && CurrentSettings()->outputPill ? outputs.Name() : std::wstring();
		PostEvent(OutputsListed{std::move(outputs.list)});
		// Its volume counts only once it is known to be in use. Anew each time, also for the same output: it may have been
		// disconnected meanwhile.
		const bool output = g_watchedOutput.Follow(outputs.inUse.reported, VolumeOf(outputs.inUse.reported));
		g_outputFollowed = devices && output;
		if (!name.empty()) PostEvent(Alerts::OutputChanged{std::move(name), container});
	});
}
