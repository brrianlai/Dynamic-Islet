constexpr double kTogglePatience = 3.0;   // a radio takes a while
constexpr double kBrightnessPatience = 1.0;

namespace Devices {
// When a clicked tile has waited long enough and should be read again. 0: none is waiting.
double LookAgainAt(const AppState& app) {
	double at = 0.0;
	const auto look = [&at](const auto& asked, double patience = kTogglePatience) {
		const double due = asked.wantedAt + patience + 0.05;
		if (asked.wanted && (at == 0.0 || due < at)) at = due;
	};
	look(app.devices->wifi);
	look(app.devices->bluetooth);
	look(app.audio->micMuted);
	look(app.audio->outputs.inUse, kDevicePatience);
	look(app.audio->inputs.inUse, kDevicePatience);
	return at;
}
}

namespace Reducer {

Outcome Apply(AppState& app, Devices::DevicesRead&& e, double now) {
	const AudioState audioWas = *app.audio;
	const Devices::State devicesWas = *app.devices;
	AudioState& audio = app.audio.Edit();
	Devices::State& devices = app.devices.Edit();
	const auto read = [now](Pending<int>& p, int value) {
		if (value < 0) p.wanted.reset();   // it is gone: nothing to wait for
		p.Report(value, now, kTogglePatience);
	};
	devices.read = true;
	read(devices.wifi, e.wifi);
	read(devices.bluetooth, e.bluetooth);
	read(audio.micMuted, e.micMuted);
	devices.wifiSignal = e.wifiSignal;
	devices.wifiName = std::move(e.wifiName);
	if (e.bluetooth <= 0) devices.bluetoothName.clear();
	else if (e.bluetoothName) devices.bluetoothName = std::move(*e.bluetoothName);
	ReportDevices(audio.outputs, std::move(e.outputs), now);
	ReportDevices(audio.inputs, std::move(e.inputs), now);
	return {.changed = audio != audioWas || devices != devicesWas};
}

Outcome Apply(AppState& app, Devices::ToggleClicked&& e, double now) {
	const auto flip = [now](Pending<int>& p) {
		const bool on = p.Shown() == 0;
		p.Want(on ? 1 : 0, now);
		return on;
	};
	if (e.which == Devices::Toggle::Microphone) {
		if (app.audio->micMuted.Shown() < 0) return {};
		Pending<int>& muted = app.audio.Edit().micMuted;
		const bool on = flip(muted);
		return {.changed = true, .effects = {SetMicMute{on, muted.request}}};
	}
	const bool bluetooth = e.which == Devices::Toggle::Bluetooth;
	if ((bluetooth ? app.devices->bluetooth : app.devices->wifi).Shown() < 0) return {};
	Devices::State& devices = app.devices.Edit();
	Pending<int>& radio = bluetooth ? devices.bluetooth : devices.wifi;
	const bool on = flip(radio);
	return {.changed = true, .effects = {Devices::SetRadio{bluetooth, on, radio.request}}};
}

Outcome Apply(AppState& app, Devices::SoundDevicePicked&& e, double now) {
	const AudioDevices& before = e.input ? app.audio->inputs : app.audio->outputs;
	const bool known = std::ranges::contains(before.list, e.id, &AudioOutput::id);
	if (!known || before.inUse.Shown() == e.id) return {};
	AudioState& audio = app.audio.Edit();
	Pending<std::wstring>& inUse = (e.input ? audio.inputs : audio.outputs).inUse;
	inUse.Want(e.id, now);
	return {.changed = true, .effects = {Devices::SetSoundDevice{e.input, std::move(e.id), inUse.request}}};
}

Outcome Apply(AppState& app, Devices::ToggleRefused&& e, double) {
	using enum Devices::Toggle;
	switch (e.which) {
		case Wifi: return {.changed = app.devices.Edit().wifi.Refused(e.request)};
		case Bluetooth: return {.changed = app.devices.Edit().bluetooth.Refused(e.request)};
		case Microphone: return {.changed = app.audio.Edit().micMuted.Refused(e.request)};
		case Output: return {.changed = app.audio.Edit().outputs.inUse.Refused(e.request)};
		case Input: return {.changed = app.audio.Edit().inputs.inUse.Refused(e.request)};
	}
	return {};
}

Outcome Apply(AppState& app, Devices::BrightnessReported&& e, double now) {
	Devices::State& devices = app.devices.Edit();
	const bool first = !std::exchange(devices.brightnessRead, true);
	const bool here = e.level >= 0, news = std::exchange(devices.brightnessHere, here) != here || first;
	if (!here) {
		devices.brightnessDrag = false;
		return {.changed = devices.brightness.GiveUp() || news};
	}
	if (devices.brightnessDrag) {
		devices.brightness.reported = e.level;
		return {.changed = news};
	}
	return {.changed = devices.brightness.Report(e.level, now, kBrightnessPatience) || news};
}

Outcome Apply(AppState& app, Devices::BrightnessDragged&& e, double now) {
	if (!app.devices->brightnessHere) return {};
	Devices::State& devices = app.devices.Edit();
	const int level = std::clamp(e.level, 0, 100);
	Outcome out{.changed = true};
	if (level != devices.brightness.Shown()) out.effects.push_back(Devices::SetBrightness{level});
	devices.brightness.Want(level, now);
	devices.brightnessDrag = !e.done;
	return out;
}

}
