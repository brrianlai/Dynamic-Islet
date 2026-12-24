struct AudioOutput {
    std::wstring id;
    std::wstring name;
    bool isDefault = false;
    bool operator==(const AudioOutput&) const = default;
};

// "Headphones (Corsair HS80 ...)" -> "Corsair HS80 ...": the device, not the endpoint's role.
std::wstring AudioDeviceShortName(std::wstring name) {
    const size_t open = name.find(L" ("), close = name.rfind(L')');
    if (open != std::wstring::npos && close == name.size() - 1 && close > open + 2) {
        name = name.substr(open + 2, close - open - 2);
    }
    return name;
}
// The names of a list of devices. Two on the same card would have the same short name, so those keep the whole one.
std::vector<std::wstring> AudioDeviceNames(const std::vector<AudioOutput>& devices) {
    std::vector<std::wstring> names;
    for (const AudioOutput& device : devices) names.push_back(AudioDeviceShortName(device.name));
    const std::vector<std::wstring> all = names;
    for (size_t i = 0; i < names.size(); ++i) if (std::count(all.begin(), all.end(), all[i]) > 1) names[i] = devices[i].name;
    return names;
}

// The outputs or the microphones, and the one in use, by its id.
struct AudioDevices {
    std::vector<AudioOutput> list;
    Pending<std::wstring> inUse;
    std::wstring Name() const {
        const auto it = std::find_if(list.begin(), list.end(), [id = inUse.Shown()](const AudioOutput& d) { return d.id == id; });
        return it == list.end() ? std::wstring() : AudioDeviceNames(list)[static_cast<size_t>(it - list.begin())];
    }
    bool operator==(const AudioDevices&) const = default;
};

// The sound: the default output's volume and mute, the microphone's mute, and the devices.
struct AudioState {
    Pending<float> level{.reported = 1.0f};    // 0..1
    Pending<bool> muted;
    Pending<int> micMuted{.reported = -1};     // -1 no microphone
    AudioDevices outputs, inputs;
    bool dragging = false;                     // the volume slider is held
    bool operator==(const AudioState&) const = default;
};

struct VolumeReported { float level = 0.0f; bool muted = false; };
struct OutputsListed { std::vector<AudioOutput> outputs; };   // whenever that changes
struct VolumeDragged { float level = 0.0f; bool done = false; };
struct MuteToggled {};
using AudioEvent = std::variant<VolumeReported, OutputsListed, VolumeDragged, MuteToggled>;

struct SetVolume { float level = 0.0f; };
struct SetMute { bool muted = false; };
struct SetMicMute { bool muted = false; };
