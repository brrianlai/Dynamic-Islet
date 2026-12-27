// What events ask for outside the state. Window thread; the slow ones go to a queue.
void RunEffect(const Effect& effect) {
    struct {
        void operator()(const SetVolume& e) const { SetOutputVolume(e.level); }
        void operator()(const SetMute& e) const { SetOutputMute(e.muted); }
        void operator()(const SetMicMute& e) const { Devices::SwitchMicMute(e.muted); }
        void operator()(const Devices::SetRadio& e) const { Devices::SwitchRadio(e.bluetooth, e.on); }
        void operator()(const Devices::SetSoundDevice& e) const { Devices::SwitchSoundDevice(e.input, e.id); }
        void operator()(const Devices::SetBrightness& e) const { Devices::Brightness::Set(e.level); }
        void operator()(const Media::Transport& e) const { Media::SendTransport(e.button); }
        void operator()(const Media::SetShuffle& e) const { Media::SwitchShuffle(e.on); }
        void operator()(const Media::SetRepeat& e) const { Media::SwitchRepeat(e.mode); }
        void operator()(const Media::SeekTo& e) const { Media::MovePlayer(e.position); }
        void operator()(const Tools::Ring& e) const {
            Tools::g_soundWork.Post([settings = CurrentSettings(), timer = e.timer] { Tools::PlayToolSound(*settings, timer); });
        }
        void operator()(const Tools::Hush&) const { Tools::g_soundWork.Post(Tools::StopToolSound); }
        void operator()(const Alerts::RemoveFromWindows& e) const { Alerts::RemoveNotifications(e.ids); }
        void operator()(const Tools::SaveReminders& e) const { Wh_SetStringValue(L"Reminders", Tools::TextOf(e.list).c_str()); }
    } run;
    std::visit(run, effect);
}
