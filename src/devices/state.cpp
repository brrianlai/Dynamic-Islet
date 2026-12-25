// Wi-Fi, Bluetooth and the screen's brightness.
namespace Devices {

struct State {
    bool read = false;                                              // looked at once. Until then nothing is known of what follows
    Pending<int> wifi{.reported = -1}, bluetooth{.reported = -1};   // -1 no such radio, 0 off, 1 on
    int wifiSignal = -1;                                            // 0..100, -1 not connected
    std::wstring wifiName, bluetoothName;                           // what they are connected to, or empty
    Pending<int> brightness{.reported = 50};                        // 0..100
    bool brightnessRead = false;
    bool brightnessDrag = false;                                    // its slider is held
    bool operator==(const State&) const = default;
};

// One look at the radios, the microphone and the names of things.
struct DevicesRead {
    int wifi = -1, bluetooth = -1, micMuted = -1, wifiSignal = -1;
    std::wstring wifiName;
    std::optional<std::wstring> bluetoothName;   // empty: not looked up this time
    std::vector<AudioOutput> outputs, inputs;
};
enum class Toggle { Wifi, Bluetooth, Microphone, Output, Input };
struct ToggleClicked { Toggle which{}; };        // one of the first three
struct SoundDevicePicked { bool input = false; std::wstring id; };
struct ToggleRefused { Toggle which{}; };        // Windows said no
struct BrightnessReported { int level = 0; };
struct BrightnessDragged { int level = 0; bool done = false; };
using Event = std::variant<DevicesRead, ToggleClicked, SoundDevicePicked, ToggleRefused, BrightnessReported, BrightnessDragged>;

struct SetRadio { bool bluetooth = false, on = false; };
struct SetBrightness { int level = 0; };
struct SetSoundDevice { bool input = false; std::wstring id; };

}  // namespace Devices
