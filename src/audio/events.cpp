constexpr double kVolumePatience = 1.0;
constexpr double kDevicePatience = 3.0;   // a device switch can take a while

namespace Reducer {

// What Windows says about the outputs or the microphones.
void ReportDevices(AudioDevices& devices, std::vector<AudioOutput>&& found, double now) {
	std::wstring id;
	for (const AudioOutput& device : found) if (device.isDefault) id = device.id;
	devices.list = std::move(found);
	devices.inUse.Report(id, now, kDevicePatience);
}

Outcome Apply(AppState& app, OutputsListed&& e, double now) {
	AudioDevices outputs = app.audio->outputs;
	ReportDevices(outputs, std::move(e.outputs), now);
	if (outputs == app.audio->outputs) return {};
	app.audio.Edit().outputs = std::move(outputs);
	return {.changed = true};
}

// A report about an output that is no longer in use comes too late.
// While the slider is held, echoes of its own earlier steps would pull it back.
Outcome Apply(AppState& app, VolumeReported&& e, double now) {
	if (e.output != app.audio->outputs.inUse.reported) return {};
	AudioState& audio = app.audio.Edit();
	if (audio.levelOf != e.output) {   // the first one after a switch: what is still asked for is the earlier output's, as is a drag
		audio.levelOf = std::move(e.output);
		audio.level = {.reported = e.level};
		audio.muted = {.reported = e.muted};
		audio.dragging = false;
		return {.changed = true};
	}
	bool changed = audio.muted.Report(e.muted, now, kVolumePatience);
	if (audio.dragging) audio.level.reported = e.level;
	else changed |= audio.level.Report(e.level, now, kVolumePatience);
	return {.changed = changed};
}

// Another output may show by now, whose own volume isn't known until it is reported: a step from the earlier one's could
// be far too loud there.
bool StillFor(const AudioState& audio, const std::wstring& output) { return output == audio.levelOf && output == audio.outputs.inUse.Shown(); }

// Raising the level also unmutes, as in Windows.
Outcome Apply(AppState& app, VolumeDragged&& e, double now) {
	if (!StillFor(*app.audio, e.output)) {
		if (!e.done || !app.audio->dragging) return {};
		app.audio.Edit().dragging = false;
		return {.changed = true};
	}
	AudioState& audio = app.audio.Edit();
	const float level = std::clamp(e.level, 0.0f, 1.0f);
	Outcome out{.changed = true};
	if (level != audio.level.Shown()) out.effects.push_back(SetVolume{e.output, level});
	if (level > 0.0f && audio.muted.Shown()) {
		audio.muted.Want(false, now);
		out.effects.push_back(SetMute{e.output, false});
	}
	audio.level.Want(level, now);
	audio.dragging = !e.done;
	return out;
}

Outcome Apply(AppState& app, MuteToggled&& e, double now) {
	if (!StillFor(*app.audio, e.output)) return {};
	AudioState& audio = app.audio.Edit();
	const bool want = !audio.muted.Shown();
	audio.muted.Want(want, now);
	return {.changed = true, .effects = {SetMute{std::move(e.output), want}}};
}

// A held slider never gives up.
constexpr auto kAudioWaits = [](auto& audio, const auto& each) {
	if (!audio.dragging) each(audio.level, kVolumePatience);
	each(audio.muted, kVolumePatience);
};
bool ExpireAudio(AppState& app, double now) { return ExpireWaits(app.audio, kAudioWaits, now); }
double NextAudioExpiry(const AppState& app) { return NextWait(app.audio, kAudioWaits); }

}
