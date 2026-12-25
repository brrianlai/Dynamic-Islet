// Quick toggles
//
// Wi-Fi and Bluetooth through Windows' radio controls (the ones Quick Settings uses),
// the default microphone's mute, and the sound devices. Read and
// changed on a queue of their own, since the radios can take a while; the tab shows
// what was read last and refreshes every couple of seconds while it's open.
namespace Devices {

struct QuickToggles {
    std::atomic<double> refreshedAt{-100.0};
    std::atomic<bool> refreshing{false};
    double btReadAt = -100.0;   // the queue only
} g_toggles;
WorkQueue g_toggleWork;

// The connected Wi-Fi network and its signal quality (0-100, what the taskbar's bars
// show). Returns false when Wi-Fi isn't connected.
bool ReadWifiConnection(std::wstring* name, int* quality) {
    HANDLE h = nullptr;
    DWORD ver = 0;
    if (WlanOpenHandle(2, nullptr, &ver, &h) != ERROR_SUCCESS) return false;
    bool found = false;
    const auto close = wil::scope_exit([&] { WlanCloseHandle(h, nullptr); });
    PWLAN_INTERFACE_INFO_LIST list = nullptr;
    if (WlanEnumInterfaces(h, nullptr, &list) == ERROR_SUCCESS && list) {
        const auto freeList = wil::scope_exit([&] { WlanFreeMemory(list); });
        for (DWORD i = 0; i < list->dwNumberOfItems && !found; ++i) {
            const WLAN_INTERFACE_INFO& it = list->InterfaceInfo[i];
            if (it.isState != wlan_interface_state_connected) continue;
            DWORD size = 0;
            PWLAN_CONNECTION_ATTRIBUTES ca = nullptr;
            WLAN_OPCODE_VALUE_TYPE vt;
            if (WlanQueryInterface(h, &it.InterfaceGuid, wlan_intf_opcode_current_connection, nullptr, &size,
                                   reinterpret_cast<PVOID*>(&ca), &vt) == ERROR_SUCCESS && ca) {
                const auto freeAttributes = wil::scope_exit([&] { WlanFreeMemory(ca); });
                const DOT11_SSID& ssid = ca->wlanAssociationAttributes.dot11Ssid;
                std::wstring n;
                if (ssid.uSSIDLength > 0) {
                    const int len = MultiByteToWideChar(CP_UTF8, 0, reinterpret_cast<const char*>(ssid.ucSSID),
                                                        static_cast<int>(ssid.uSSIDLength), nullptr, 0);
                    n.resize(len);
                    MultiByteToWideChar(CP_UTF8, 0, reinterpret_cast<const char*>(ssid.ucSSID),
                                        static_cast<int>(ssid.uSSIDLength), n.data(), len);
                }
                if (n.empty()) n = ca->strProfileName;   // Windows can withhold the SSID; the profile is named after it
                *name = n;
                *quality = static_cast<int>(ca->wlanAssociationAttributes.wlanSignalQuality);
                found = true;
            }
        }
    }
    return found;
}

namespace QuickTogglesImpl {
using winrt::Windows::Devices::Radios::Radio;
using winrt::Windows::Devices::Radios::RadioKind;
using winrt::Windows::Devices::Radios::RadioState;

// On g_toggleWork only.
Task<> ReadAll() {
    DevicesRead read;
    int& wifi = read.wifi;
    int& bluetooth = read.bluetooth;
    try {
        if (co_await Answered(Radio::RequestAccessAsync()) == winrt::Windows::Devices::Radios::RadioAccessStatus::Allowed) {
            const auto radios = co_await Answered(Radio::GetRadiosAsync());
            if (radios) for (const Radio& r : radios) {
                const int on = r.State() == RadioState::On ? 1 : 0;
                if (r.Kind() == RadioKind::WiFi) wifi = std::max(wifi, on);
                else if (r.Kind() == RadioKind::Bluetooth) bluetooth = std::max(bluetooth, on);
            }
        }
    } catch (...) {
        static bool logged = false;   // it is read every few seconds
        if (!std::exchange(logged, true)) Wh_Log(L"The radios can't be read; Wi-Fi and Bluetooth show as not there.");
    }
    if (ComPtr<IAudioEndpointVolume> v = VolumeOf(eCapture)) {
        BOOL m = FALSE;
        if (SUCCEEDED(v->GetMute(&m))) read.micMuted = m ? 1 : 0;
    }
    if (wifi > 0 && !ReadWifiConnection(&read.wifiName, &read.wifiSignal)) read.wifiSignal = -1;
    // Connected Bluetooth devices (classic and LE). Slower than the rest, so every 6 s.
    if (bluetooth > 0 && NowSeconds() - g_toggles.btReadAt > 6.0) {
        g_toggles.btReadAt = NowSeconds();
        std::wstring& btName = read.bluetoothName.emplace();
        try {
            using namespace winrt::Windows::Devices;
            std::vector<std::wstring> names;
            for (const winrt::hstring& sel : {
                     Bluetooth::BluetoothDevice::GetDeviceSelectorFromConnectionStatus(Bluetooth::BluetoothConnectionStatus::Connected),
                     Bluetooth::BluetoothLEDevice::GetDeviceSelectorFromConnectionStatus(Bluetooth::BluetoothConnectionStatus::Connected)}) {
                const auto found = co_await Answered(Enumeration::DeviceInformation::FindAllAsync(sel));
                if (found) for (const auto& d : found) {
                    std::wstring n(d.Name());
                    if (!n.empty() && std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
                }
            }
            if (!names.empty()) btName = names.size() == 1 ? names[0] : std::format(L"{} +{}", names[0], names.size() - 1);
        } catch (...) {
            static bool logged = false;
            if (!std::exchange(logged, true)) Wh_Log(L"The names of the Bluetooth devices can't be read.");
        }
    }
    read.outputs = ListAudioDevices(eRender);
    read.inputs = ListAudioDevices(eCapture);
    PostEvent(std::move(read));
    g_toggles.refreshedAt = NowSeconds();
}

Task<> SetRadio(RadioKind kind, bool on) {
    bool refused = false;
    try {
        const auto radios = co_await Answered(Radio::GetRadiosAsync());
        refused = !radios;
        if (radios) for (const Radio& r : radios) {
            if (r.Kind() != kind) continue;
            const auto answer = co_await Answered(r.SetStateAsync(on ? RadioState::On : RadioState::Off));
            if (answer != winrt::Windows::Devices::Radios::RadioAccessStatus::Allowed) refused = true;
        }
    } catch (...) {
        refused = true;
    }
    if (refused) {
        Wh_Log(L"Couldn't switch a radio");
        PostEvent(ToggleRefused{kind == RadioKind::Bluetooth ? Toggle::Bluetooth : Toggle::Wifi});
    }
}
}  // namespace QuickTogglesImpl

void RefreshQuickToggles() {
    if (g_toggles.refreshing.exchange(true)) return;
    g_toggleWork.Post([]() -> Task<> {
        const auto done = wil::scope_exit([] { g_toggles.refreshing = false; });
        co_await QuickTogglesImpl::ReadAll();
    });
}

// Both say so when Windows refuses, and read everything back.
void SwitchRadio(bool bluetooth, bool on) {
    using winrt::Windows::Devices::Radios::RadioKind;
    g_toggleWork.Post([bluetooth, on]() -> Task<> {
        co_await QuickTogglesImpl::SetRadio(bluetooth ? RadioKind::Bluetooth : RadioKind::WiFi, on);
        co_await QuickTogglesImpl::ReadAll();
    });
}
void SwitchMicMute(bool muted) {
    g_toggleWork.Post([muted]() -> Task<> {
        const ComPtr<IAudioEndpointVolume> v = VolumeOf(eCapture);
        if (!v || FAILED(v->SetMute(muted ? TRUE : FALSE, nullptr))) PostEvent(ToggleRefused{Toggle::Microphone});
        co_await QuickTogglesImpl::ReadAll();
    });
}
void SwitchSoundDevice(bool input, const std::wstring& id) {
    g_toggleWork.Post([input, id]() -> Task<> {
        if (!SetDefaultSoundDevice(id)) PostEvent(ToggleRefused{input ? Toggle::Input : Toggle::Output});
        co_await QuickTogglesImpl::ReadAll();
    });
}

// Hit ids for HitKind::Toggle.
namespace ToggleHit {
    constexpr int kWifi = 0, kBluetooth = 1, kMic = 2, kSound = 3, kMute = 4, kBrightness = 5, kVolume = 6, kMicMute = 7;
}

// The outputs or the microphones, the one in use with a check mark.
MenuItems DeviceItems(bool input) {
    const auto audio = CurrentState()->audio;
    const AudioDevices& devices = input ? audio->inputs : audio->outputs;
    const std::vector<std::wstring> names = AudioDeviceNames(devices.list);
    const std::wstring inUse = devices.inUse.Shown();
    MenuItems items;
    for (size_t i = 0; i < names.size(); ++i) {
        const std::wstring& id = devices.list[i].id;
        items.push_back({.label = names[i], .run = [input, id] { Send(SoundDevicePicked{input, id}); }, .checked = id == inUse});
    }
    if (items.empty()) items.push_back({.label = input ? L"No microphone" : L"No output", .enabled = false});
    return items;
}
// The same with mute under them.
MenuItems SoundItems(bool input) {
    const auto audio = CurrentState()->audio;
    MenuItems items = DeviceItems(input);
    items.push_back(MenuLine());
    if (input) items.push_back({.label = audio->micMuted.Shown() > 0 ? L"Unmute" : L"Mute", .run = [] { Send(ToggleClicked{Toggle::Microphone}); }, .enabled = audio->micMuted.Shown() >= 0});
    else items.push_back({.label = audio->muted.Shown() ? L"Unmute" : L"Mute", .run = [] { Send(MuteToggled{}); }});
    return items;
}

// That menu in another one, for any page: which one it is, and at its right the device in use.
MenuItem SoundItem(bool input) {
    const auto audio = CurrentState()->audio;
    return {.label = input ? L"Microphone" : L"Output", .detail = (input ? audio->inputs : audio->outputs).Name(), .sub = SoundItems(input)};
}

// A click on the tab. The sliders are held instead: the window follows the pointer for those.
void RunToggleHit(int id) {
    using namespace ToggleHit;
    if (id == kMic || id == kSound) {
        OpenMenu(MenuPlace(), [input = id == kMic] { return SoundItems(input); });
    }
    else if (id == kMute) Send(MuteToggled{});
    else if (id == kMicMute) Send(ToggleClicked{Toggle::Microphone});
    else if (id == kWifi) Send(ToggleClicked{Toggle::Wifi});
    else if (id == kBluetooth) Send(ToggleClicked{Toggle::Bluetooth});
}

}  // namespace Devices
