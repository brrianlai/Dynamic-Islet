// Tests for sound, the quick toggles and brightness (see build/build.py --test).

Outcome Send(AppState& app, StateEvent e, double now) {
    return std::visit([&](auto& ev) { return Reducer::Apply(app, std::move(ev), now); }, e);
}
template <typename T>
const T* Asked(const Outcome& out) {
    for (const Effect& e : out.effects) if (const T* found = std::get_if<T>(&e)) return found;
    return nullptr;
}

void ADragLeads() {
    AppState app;
    Send(app, VolumeReported{{}, 0.20f, false}, 0.0);
    const Outcome out = Send(app, VolumeDragged{0.50f, false}, 1.0);
    CHECK(Asked<SetVolume>(out) && Asked<SetVolume>(out)->level == 0.50f && !Asked<SetMute>(out));
    Send(app, VolumeReported{{}, 0.50f, false}, 1.05);
    Send(app, VolumeReported{{}, 0.30f, false}, 1.1);          // Windows is still working through earlier steps
    CHECK(app.audio->level.Shown() == 0.50f && app.audio->dragging);
    Send(app, VolumeDragged{0.60f, true}, 1.2);
    Send(app, VolumeReported{{}, 0.55f, false}, 1.25);
    CHECK(app.audio->level.Shown() == 0.60f && !app.audio->dragging);
    Send(app, VolumeReported{{}, 0.60f, false}, 1.3);
    CHECK(!app.audio->level.wanted);
}
void TheKeyboardRightAfterADragStillCounts() {
    AppState app;
    Send(app, VolumeDragged{0.60f, true}, 1.0);
    Send(app, VolumeReported{{}, 0.70f, false}, 1.5);
    CHECK(app.audio->level.Shown() == 0.60f);
    CHECK(!Reducer::Expire(app, 1.9));
    CHECK(Reducer::Expire(app, 2.1) && app.audio->level.Shown() == 0.70f);
    CHECK(!Reducer::Expire(app, 2.2));
}
void AHeldSliderNeverGivesUp() {
    AppState app;
    Send(app, VolumeDragged{0.60f, false}, 1.0);
    CHECK(!Reducer::Expire(app, 60.0) && app.audio->level.Shown() == 0.60f);
}
void RaisingTheLevelUnmutes() {
    AppState app;
    Send(app, VolumeReported{{}, 0.2f, true}, 2.0);
    CHECK(!Asked<SetMute>(Send(app, VolumeDragged{0.0f, false}, 2.05)));
    const Outcome out = Send(app, VolumeDragged{0.4f, true}, 2.1);
    CHECK(Asked<SetMute>(out) && !Asked<SetMute>(out)->muted && !app.audio->muted.Shown());
}
void MuteAnswersAtOnce() {
    AppState app;
    const Outcome out = Send(app, MuteToggled{}, 1.0);
    CHECK(out.changed && Asked<SetMute>(out)->muted && app.audio->muted.Shown());
    Send(app, VolumeReported{{}, 1.0f, true}, 1.1);
    CHECK(!app.audio->muted.wanted && app.audio->muted.Shown());
}
void ARefusedToggleGoesBack() {
    AppState app;
    Send(app, Devices::DevicesRead{.wifi = 1}, 3.0);
    const Outcome out = Send(app, Devices::ToggleClicked{Devices::Toggle::Wifi}, 3.1);
    CHECK(Asked<Devices::SetRadio>(out) && !Asked<Devices::SetRadio>(out)->bluetooth && !Asked<Devices::SetRadio>(out)->on);
    CHECK(app.devices->wifi.Shown() == 0);
    Send(app, Devices::DevicesRead{.wifi = 1}, 3.2);                 // read before the click took effect
    CHECK(app.devices->wifi.Shown() == 0);
    Send(app, Devices::DevicesRead{.wifi = 1}, 6.2);
    CHECK(app.devices->wifi.Shown() == 1);
}
void ARefusalGoesBackAtOnce() {
    AppState app;
    Send(app, Devices::DevicesRead{.wifi = 1, .bluetooth = 1, .micMuted = 0}, 3.0);
    for (const auto which : {Devices::Toggle::Wifi, Devices::Toggle::Bluetooth, Devices::Toggle::Microphone}) Send(app, Devices::ToggleClicked{which}, 3.1);
    CHECK(Send(app, Devices::ToggleRefused{Devices::Toggle::Wifi, app.devices->wifi.request}, 3.2).changed);
    CHECK(app.devices->wifi.Shown() == 1 && app.devices->bluetooth.Shown() == 0 && app.audio->micMuted.Shown() == 1);
    Send(app, Devices::ToggleRefused{Devices::Toggle::Bluetooth, app.devices->bluetooth.request}, 3.2);
    Send(app, Devices::ToggleRefused{Devices::Toggle::Microphone, app.audio->micMuted.request}, 3.2);
    CHECK(app.devices->bluetooth.Shown() == 1 && app.audio->micMuted.Shown() == 0);
}
// Without an answer, the page has to look again when the patience ends, or the tile would stay wrong.
void AnUnansweredClickIsLookedAtAgain() {
    AppState app;
    Send(app, Devices::DevicesRead{.wifi = 1, .micMuted = 0}, 3.0);
    CHECK(Devices::LookAgainAt(app) == 0.0);
    Send(app, Devices::ToggleClicked{Devices::Toggle::Wifi}, 4.0);
    Send(app, Devices::ToggleClicked{Devices::Toggle::Microphone}, 5.0);
    const double first = Devices::LookAgainAt(app);
    CHECK(first > 7.0 && first < 7.5);
    Send(app, Devices::DevicesRead{.wifi = 1, .micMuted = 0}, first);
    CHECK(app.devices->wifi.Shown() == 1 && app.audio->micMuted.Shown() == 1);
    Send(app, Devices::DevicesRead{.wifi = 1, .micMuted = 0}, Devices::LookAgainAt(app));
    CHECK(app.audio->micMuted.Shown() == 0 && Devices::LookAgainAt(app) == 0.0);
}
void WhatIsMissingCantBeClicked() {
    AppState app;
    CHECK(Send(app, Devices::ToggleClicked{Devices::Toggle::Wifi}, 7.1).effects.empty());
    CHECK(Send(app, Devices::ToggleClicked{Devices::Toggle::Microphone}, 7.1).effects.empty());
    Send(app, Devices::DevicesRead{.bluetooth = 1, .micMuted = 0}, 8.0);
    CHECK(Asked<SetMicMute>(Send(app, Devices::ToggleClicked{Devices::Toggle::Microphone}, 8.1))->muted);
    Send(app, Devices::ToggleClicked{Devices::Toggle::Bluetooth}, 8.1);
    Send(app, Devices::DevicesRead{}, 8.2);                          // the adapter was pulled out: nothing to wait for
    CHECK(app.devices->bluetooth.Shown() == -1);
}
void NamesFollowWhatIsConnected() {
    AppState app;
    CHECK(Send(app, Devices::DevicesRead{.wifi = 1, .bluetooth = 1, .wifiSignal = 60, .wifiName = L"Home", .bluetoothName = L"Headset", .outputs = {{L"a", L"Speakers", true}}}, 1.0).changed);
    CHECK(app.audio->outputs.Name() == L"Speakers" && app.devices->wifiName == L"Home");
    const Devices::DevicesRead again{.wifi = 1, .bluetooth = 1, .wifiSignal = 60, .wifiName = L"Home", .outputs = {{L"a", L"Speakers", true}}};
    CHECK(!Send(app, again, 3.0).changed);
    CHECK(app.devices->bluetoothName == L"Headset");        // its name is read less often: kept until then
    Send(app, Devices::DevicesRead{.wifi = 1}, 5.0);
    CHECK(app.devices->bluetoothName.empty());
}
void APickedDeviceShowsAtOnce() {
    AppState app;
    const Devices::DevicesRead read{.outputs = {{L"a", L"Speakers (Desk)", true}, {L"b", L"Headphones (Headset)"}}, .inputs = {{L"m", L"Mic", true}}};
    Send(app, Devices::DevicesRead(read), 1.0);
    CHECK(app.audio->outputs.Name() == L"Desk" && app.audio->inputs.Name() == L"Mic");
    const Outcome out = Send(app, Devices::SoundDevicePicked{false, L"b"}, 2.0);
    CHECK(Asked<Devices::SetSoundDevice>(out) && Asked<Devices::SetSoundDevice>(out)->id == L"b" && app.audio->outputs.Name() == L"Headset");
    Send(app, Devices::DevicesRead(read), 2.1);                      // read before the change
    CHECK(app.audio->outputs.Name() == L"Headset" && Devices::LookAgainAt(app) > 5.0);
    CHECK(Send(app, Devices::ToggleRefused{Devices::Toggle::Output, app.audio->outputs.inUse.request}, 2.2).changed && app.audio->outputs.Name() == L"Desk");
    CHECK(Send(app, Devices::SoundDevicePicked{false, L"a"}, 3.0).effects.empty());      // already in use
    CHECK(Send(app, Devices::SoundDevicePicked{true, L"gone"}, 3.0).effects.empty());
}
// Windows says which outputs there are whenever that changes. The microphones aren't part of it.
void TheOutputsAreAlwaysKnown() {
    AppState app;
    Send(app, Devices::DevicesRead{.inputs = {{L"m", L"Mic", true}}}, 1.0);
    const std::vector<AudioOutput> both = {{L"a", L"Speakers (Desk)", true}, {L"b", L"Headphones (Headset)"}};
    CHECK(Send(app, OutputsListed{both}, 2.0).changed && app.audio->outputs.Name() == L"Desk" && app.audio->inputs.Name() == L"Mic");
    CHECK(!Send(app, OutputsListed{both}, 2.1).changed);
    Send(app, Devices::SoundDevicePicked{false, L"b"}, 3.0);
    Send(app, OutputsListed{both}, 3.1);                             // read before the change
    CHECK(app.audio->outputs.Name() == L"Headset");
    Send(app, OutputsListed{{{L"a", L"Speakers (Desk)"}, {L"b", L"Headphones (Headset)", true}}}, 3.2);
    CHECK(app.audio->outputs.Name() == L"Headset" && !app.audio->outputs.inUse.wanted);
    Send(app, OutputsListed{}, 9.0);                                 // the last one was unplugged
    CHECK(app.audio->outputs.list.empty() && app.audio->outputs.Name().empty());
}
OutputsListed Outputs(const std::wstring& inUse) {
    OutputsListed all;
    for (const wchar_t* id : {L"a", L"b", L"c"}) all.outputs.push_back({id, id, inUse == id});
    return all;
}
// Switching from one output to the next with the slider held: each level is for the one it was asked for, and a late
// report about an earlier one changes nothing.
void EachOutputKeepsItsVolume() {
    AppState app;
    // The output that is asked to change, or "" for none.
    const auto drag = [&](float level, double now) {
        const Outcome out = Send(app, VolumeDragged{level, false, app.audio->levelOf}, now);
        return Asked<SetVolume>(out) ? Asked<SetVolume>(out)->output : L"";
    };
    Send(app, Outputs(L"a"), 1.0);
    CHECK(drag(0.3f, 1.0) == L"");                                   // nothing is known about it yet
    Send(app, VolumeReported{L"a", 0.2f, false}, 1.0);
    CHECK(drag(0.3f, 1.1) == L"a");
    Send(app, Devices::SoundDevicePicked{false, L"b"}, 1.2);
    CHECK(drag(0.4f, 1.3) == L"");                                   // Windows hasn't switched yet
    Send(app, Outputs(L"b"), 1.4);
    Send(app, VolumeReported{L"a", 0.9f, true}, 1.5);
    CHECK(app.audio->level.reported != 0.9f && !app.audio->muted.Shown());
    Send(app, Outputs(L"c"), 1.6);                                   // by another program
    CHECK(drag(0.5f, 1.7) == L"");
    CHECK(app.audio->dragging);
    Send(app, VolumeReported{L"c", 0.6f, false}, 1.8);
    CHECK(!app.audio->dragging);                                     // the drag was the earlier one's
    CHECK(app.audio->level.Shown() == 0.6f && drag(0.5f, 1.8) == L"c");   // still held
    Send(app, VolumeDragged{0.5f, true, L"c"}, 1.9);
    Send(app, VolumeReported{L"c", 0.5f, false}, 2.0);
    Send(app, VolumeReported{L"b", 0.4f, false}, 2.1);
    CHECK(app.audio->level.Shown() == 0.5f && !app.audio->level.wanted);
    CHECK(Asked<SetMute>(Send(app, MuteToggled{L"c"}, 2.2))->output == L"c");
    // Refused: back to the one that was in use, whose reports still count.
    Send(app, Devices::SoundDevicePicked{false, L"a"}, 4.0);
    Send(app, VolumeReported{L"c", 0.7f, true}, 4.1);
    Send(app, Devices::ToggleRefused{Devices::Toggle::Output, app.audio->outputs.inUse.request}, 4.2);
    CHECK(app.audio->level.Shown() == 0.7f && drag(0.8f, 4.3) == L"c");
}
// Loud speakers, and headphones that are turned down: what was asked of the one never reaches the other. The switch may
// still be on its way when the wheel turns, or Windows may not have told the new output's volume yet.
void ASwitchNeverPassesTheVolumeOn() {
    for (const bool picked : {false, true}) {
        for (const int ask : {0, 1, 2}) {                            // a step up, the end of a drag, and mute
            for (const int told : {0, 1, 2}) {                       // that it shows, that it is in use, and how loud it is
                AppState app;
                Send(app, Outputs(L"a"), 1.0);
                Send(app, VolumeReported{L"a", 0.8f, true}, 1.0);
                if (ask == 1) Send(app, VolumeDragged{0.9f, false, L"a"}, 1.1);
                if (picked) Send(app, Devices::SoundDevicePicked{false, L"b"}, 1.2);
                if (told >= 1 || !picked) Send(app, Outputs(L"b"), 1.3);
                if (told == 2) Send(app, VolumeReported{L"b", 0.2f, false}, 1.4);
                const Outcome out = ask == 2 ? Send(app, MuteToggled{L"a"}, 1.5) : Send(app, VolumeDragged{ask ? 0.9f : 0.82f, true, L"a"}, 1.5);
                CHECK(out.effects.empty() && !app.audio->dragging);
                Send(app, Outputs(L"b"), 1.6);
                Send(app, VolumeReported{L"b", 0.2f, false}, 1.7);
                CHECK(app.audio->level.Shown() == 0.2f && !app.audio->muted.Shown());
                CHECK(Asked<SetVolume>(Send(app, VolumeDragged{0.22f, true, L"b"}, 1.8))->output == L"b");
            }
        }
    }
}
void TwoDevicesOfOneNameKeepTheirRole() {
    const auto names = AudioDeviceNames({{L"a", L"Speakers (Sound Card)"}, {L"b", L"Headphones (Sound Card)"}, {L"c", L"Headset (Wireless)"}});
    CHECK((names == std::vector<std::wstring>{L"Speakers (Sound Card)", L"Headphones (Sound Card)", L"Wireless"}));
    const AudioDevices same{.list = {{L"a", L"Speakers (Card)"}, {L"b", L"Headphones (Card)"}}, .inUse = {.reported = L"b"}};
    CHECK(same.Name() == L"Headphones (Card)");   // wherever its name shows, as in the menu
}
// Clicked again while Windows was still at it, the answer to the first click says nothing about the second.
void ALateRefusalIsOfItsOwnClick() {
    AppState app;
    using enum Devices::Toggle;
    Send(app, Devices::DevicesRead{.wifi = 1, .bluetooth = 1, .micMuted = 0, .outputs = {{L"a", L"Desk", true}, {L"b", L"Headset"}, {L"c", L"TV"}}}, 1.0);
    const int first = Asked<Devices::SetRadio>(Send(app, Devices::ToggleClicked{Wifi}, 2.0))->request;
    Send(app, Devices::ToggleClicked{Wifi}, 2.1);
    const int third = Asked<Devices::SetRadio>(Send(app, Devices::ToggleClicked{Wifi}, 2.2))->request;
    CHECK(!Send(app, Devices::ToggleRefused{Wifi, first}, 2.3).changed && app.devices->wifi.Shown() == 0);
    CHECK(Send(app, Devices::ToggleRefused{Wifi, third}, 2.4).changed && app.devices->wifi.Shown() == 1);
    const int toB = Asked<Devices::SetSoundDevice>(Send(app, Devices::SoundDevicePicked{false, L"b"}, 3.0))->request;
    Send(app, Devices::SoundDevicePicked{false, L"c"}, 3.1);
    CHECK(!Send(app, Devices::ToggleRefused{Output, toB}, 3.2).changed && app.audio->outputs.Name() == L"TV");
}
void BrightnessFollowsTheDrag() {
    AppState app;
    CHECK(Asked<Devices::SetBrightness>(Send(app, Devices::BrightnessDragged{70, false}, 1.0))->level == 70);
    CHECK(Send(app, Devices::BrightnessDragged{70, false}, 1.1).effects.empty());   // no change, nothing to send
    Send(app, Devices::BrightnessReported{50}, 1.2);
    CHECK(app.devices->brightness.Shown() == 70);
    Send(app, Devices::BrightnessDragged{70, true}, 1.3);
    CHECK(!app.devices->brightnessDrag);
    Reducer::Expire(app, 60.0);
    CHECK(app.devices->brightness.Shown() == 70);           // until Windows says something else
    Send(app, Devices::BrightnessReported{40}, 61.0);
    CHECK(app.devices->brightness.Shown() == 40);
}
void AScreenCanHaveNoBrightness() {
    AppState app;
    Send(app, Devices::BrightnessReported{50}, 1.0);
    Send(app, Devices::BrightnessDragged{70, false}, 2.0);
    CHECK(Send(app, Devices::BrightnessReported{-1}, 2.1).changed);
    CHECK(!app.devices->brightnessHere && !app.devices->brightnessDrag && app.devices->brightness.Shown() == 50);
    CHECK(Send(app, Devices::BrightnessDragged{80, false}, 2.2).effects.empty() && !app.devices->brightnessDrag);
    CHECK(!Send(app, Devices::BrightnessReported{-1}, 4.0).changed);
    CHECK(Send(app, Devices::BrightnessReported{50}, 6.0).changed && app.devices->brightnessHere);   // on another screen
    CHECK(Asked<Devices::SetBrightness>(Send(app, Devices::BrightnessDragged{80, true}, 7.0)));
}

// An output that Windows can refuse to report about.
struct PretendOutput : winrt::implements<PretendOutput, IAudioEndpointVolume> {
    bool refuses = false, silent = false;           // to report, and to say what its volume is
    IAudioEndpointVolumeCallback* told = nullptr;   // who is registered
    int wrong = 0;                                  // let go of one that wasn't
    HRESULT STDMETHODCALLTYPE RegisterControlChangeNotify(IAudioEndpointVolumeCallback* callback) override {
        if (refuses) return E_FAIL;
        told = callback;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE UnregisterControlChangeNotify(IAudioEndpointVolumeCallback* callback) override {
        wrong += !told || told != callback;
        told = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetMasterVolumeLevelScalar(float* level) override { return *level = 0.4f, S_OK; }
    HRESULT STDMETHODCALLTYPE GetMute(BOOL* muted) override { return *muted = FALSE, silent ? E_FAIL : S_OK; }
    HRESULT STDMETHODCALLTYPE GetChannelCount(UINT*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetMasterVolumeLevel(float, LPCGUID) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetMasterVolumeLevelScalar(float, LPCGUID) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetMasterVolumeLevel(float*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetChannelVolumeLevel(UINT, float, LPCGUID) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetChannelVolumeLevelScalar(UINT, float, LPCGUID) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetChannelVolumeLevel(UINT, float*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetChannelVolumeLevelScalar(UINT, float*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetMute(BOOL, LPCGUID) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetVolumeStepInfo(UINT*, UINT*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE VolumeStepUp(LPCGUID) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE VolumeStepDown(LPCGUID) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE QueryHardwareSupport(DWORD*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetVolumeRange(float*, float*, float*) override { return E_NOTIMPL; }
};
// One output is followed at a time, and what was registered is let go of. If Windows refuses, its volume shows anyway, and another try can work.
void OnlyTheOutputInUseIsFollowed() {
    const auto first = winrt::make_self<PretendOutput>(), second = winrt::make_self<PretendOutput>();
    const auto volume = [](const auto& output) { return ComPtr<IAudioEndpointVolume>(output.get()); };
    const auto reported = [] {
        std::wstring outputs;
        for (const StateEvent& e : std::exchange(StateStore::events, {})) if (const auto* v = std::get_if<VolumeReported>(&e)) outputs += v->output;
        return outputs;
    };
    {
        WatchedOutput watched;
        CHECK(!watched.Follow(L"none", nullptr) && reported().empty());
        CHECK(watched.Follow(L"a", volume(first)) && first->told && reported() == L"a");
        AUDIO_VOLUME_NOTIFICATION_DATA news{.fMasterVolume = 0.7f};
        first->told->OnNotify(&news);
        CHECK(reported() == L"a");
        second->refuses = true;
        CHECK(!watched.Follow(L"b", volume(second)) && !first->told && !second->told && reported() == L"b");
        second->refuses = false;
        CHECK(watched.Follow(L"b", volume(second)) && second->told && reported() == L"b");
        CHECK(watched.Follow(L"b", volume(second)) && second->told);   // it was gone and is back
        CHECK(!watched.Follow(L"none", nullptr) && !second->told);
        CHECK(watched.Follow(L"a", volume(first)) && first->told);
        reported();
        first->silent = true;
        CHECK(!watched.Follow(L"a", volume(first)) && first->told && reported().empty());   // it reports, but the level isn't known yet
        first->silent = false;
        CHECK(watched.Follow(L"a", volume(first)) && first->told && reported() == L"a");
    }
    CHECK(!first->told && first->wrong == 0 && second->wrong == 0);
    StateStore::events.clear();
}

int main() {
    ADragLeads();
    TheKeyboardRightAfterADragStillCounts();
    AHeldSliderNeverGivesUp();
    RaisingTheLevelUnmutes();
    MuteAnswersAtOnce();
    ARefusedToggleGoesBack();
    ARefusalGoesBackAtOnce();
    AnUnansweredClickIsLookedAtAgain();
    WhatIsMissingCantBeClicked();
    NamesFollowWhatIsConnected();
    APickedDeviceShowsAtOnce();
    TheOutputsAreAlwaysKnown();
    EachOutputKeepsItsVolume();
    ASwitchNeverPassesTheVolumeOn();
    TwoDevicesOfOneNameKeepTheirRole();
    ALateRefusalIsOfItsOwnClick();
    BrightnessFollowsTheDrag();
    AScreenCanHaveNoBrightness();
    OnlyTheOutputInUseIsFollowed();
    std::printf(g_failures ? "%d check(s) failed\n" : "all device tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
