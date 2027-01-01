namespace Devices {

struct State {
	bool read = false;                                              // until then, nothing below is known
	Pending<int> wifi{.reported = -1}, bluetooth{.reported = -1};   // -1 no such radio, 0 off, 1 on
	int wifiSignal = -1;                                            // 0..100, -1 not connected
	std::wstring wifiName, bluetoothName;                           // what they are connected to, or empty
	Pending<int> brightness{.reported = 50};                        // 0..100
	bool brightnessRead = false;
	bool brightnessHere = true;                                     // false: nothing can change it on the island's screen
	bool brightnessDrag = false;
	bool operator==(const State&) const = default;
};

struct DevicesRead {
	int wifi = -1, bluetooth = -1, micMuted = -1, wifiSignal = -1;
	std::wstring wifiName;
	std::optional<std::wstring> bluetoothName;   // empty: not looked up this time
	std::vector<AudioOutput> outputs, inputs;
};
enum class Toggle { Wifi, Bluetooth, Microphone, Output, Input };
struct ToggleClicked { Toggle which{}; };        // one of the first three
struct SoundDevicePicked { bool input = false; std::wstring id; };
struct ToggleRefused { Toggle which{}; int request = 0; };   // Windows said no. `request`: to which one (Pending::request)
struct BrightnessReported { int level = 0; };    // -1: nothing can change it
struct BrightnessDragged { int level = 0; bool done = false; };
using Event = std::variant<DevicesRead, ToggleClicked, SoundDevicePicked, ToggleRefused, BrightnessReported, BrightnessDragged>;

struct SetRadio { bool bluetooth = false, on = false; int request = 0; };
struct SetBrightness { int level = 0; };
struct SetSoundDevice { bool input = false; std::wstring id; int request = 0; };

}
