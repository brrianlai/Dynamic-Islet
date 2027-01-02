// What events ask for outside the state. Window thread; the slow ones go to a queue.
void RunEffect(const Effect& effect) {
	struct {
		void operator()(const SetVolume& e) const { SetOutputVolume(e.output, e.level); }
		void operator()(const SetMute& e) const { SetOutputMute(e.output, e.muted); }
		void operator()(const SetMicMute& e) const { Devices::SwitchMicMute(e.muted, e.request); }
		void operator()(const Devices::SetRadio& e) const { Devices::SwitchRadio(e.bluetooth, e.on, e.request); }
		void operator()(const Devices::SetSoundDevice& e) const { Devices::SwitchSoundDevice(e.input, e.id, e.request); }
		void operator()(const Devices::SetBrightness& e) const { Devices::Brightness::Set(e.level); }
		void operator()(const Media::Transport& e) const { Media::SendTransport(e.player, e.button); }
		void operator()(const Media::SetShuffle& e) const { Media::SwitchShuffle(e.player, e.on); }
		void operator()(const Media::SetRepeat& e) const { Media::SwitchRepeat(e.player, e.mode); }
		void operator()(const Media::SeekTo& e) const { Media::MovePlayer(e); }
		void operator()(const Tools::Ring& e) const { Tools::g_soundWork.Post([timer = e.timer] { Tools::StartSound(timer); }); }
		void operator()(const Tools::Hush&) const { Tools::g_soundWork.Post(Tools::Silence); }
		void operator()(const Alerts::RemoveFromWindows& e) const { Alerts::RemoveNotifications(e.ids); }
		void operator()(const Alerts::OpenSender& e) const { Alerts::OpenNotification(e); }
		void operator()(const Tools::SaveReminders& e) const { Tools::g_reminderStorage.Save(Tools::TextOf(e.list)); }
		void operator()(const Tools::SaveClocks& e) const { Tools::g_clockStorage.Save(Tools::TextOf(e.clocks, Tools::BothClocks::Now())); }
	} run;
	std::visit(run, effect);
}
