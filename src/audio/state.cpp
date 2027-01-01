struct AudioOutput {
	std::wstring id;
	std::wstring name;
	bool isDefault = false;
	winrt::guid container{};   // of the hardware it is part of, which a Bluetooth device shares with its connection
	bool operator==(const AudioOutput&) const = default;
};

// "Headphones (Corsair HS80 ...)" -> "Corsair HS80 ...".
std::wstring AudioDeviceShortName(std::wstring name) {
	const size_t open = name.find(L" ("), close = name.rfind(L')');
	if (open != std::wstring::npos && close == name.size() - 1 && close > open + 2) {
		name = name.substr(open + 2, close - open - 2);
	}
	return name;
}
// Two devices on the same card would get the same short name, so those keep the whole one.
std::vector<std::wstring> AudioDeviceNames(const std::vector<AudioOutput>& devices) {
	std::vector<std::wstring> names;
	for (const AudioOutput& device : devices) names.push_back(AudioDeviceShortName(device.name));
	const std::vector<std::wstring> all = names;
	for (size_t i = 0; i < names.size(); ++i) if (std::ranges::count(all, all[i]) > 1) names[i] = devices[i].name;
	return names;
}

// `current`: by its id.
struct AudioDevices {
	std::vector<AudioOutput> list;
	Pending<std::wstring> inUse;
	std::wstring Name() const {
		const auto it = std::ranges::find(list, inUse.Shown(), &AudioOutput::id);
		return it == list.end() ? std::wstring() : AudioDeviceNames(list)[static_cast<size_t>(it - list.begin())];
	}
	bool operator==(const AudioDevices&) const = default;
};

struct AudioState {
	Pending<float> level{.reported = 1.0f};    // 0..1
	Pending<bool> muted;
	std::wstring levelOf;                      // the output that both are of, by its id: right after a switch, still the earlier one
	Pending<int> micMuted{.reported = -1};     // -1: no microphone
	AudioDevices outputs, inputs;
	bool dragging = false;
	bool operator==(const AudioState&) const = default;
};

struct VolumeReported { std::wstring output; float level = 0.0f; bool muted = false; };   // `output`: its id
struct OutputsListed { std::vector<AudioOutput> outputs; };
// `output`: whose volume it was when it was asked for (AudioState::levelOf).
struct VolumeDragged { float level = 0.0f; bool done = false; std::wstring output; };
struct MuteToggled { std::wstring output; };
using AudioEvent = std::variant<VolumeReported, OutputsListed, VolumeDragged, MuteToggled>;

struct SetVolume { std::wstring output; float level = 0.0f; };
struct SetMute { std::wstring output; bool muted = false; };
struct SetMicMute { bool muted = false; int request = 0; };
