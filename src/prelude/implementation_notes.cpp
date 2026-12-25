
// Implementation notes
// Process. The island runs as a Windhawk "mod as a tool": Wh_ModInit in each windhawk.exe decides whether it is the
// tool process and, if not, starts one with CreateProcessInternalW (undocumented kernelbase call, part of Windhawk's
// standard tool template). Nothing is injected into Explorer.
//
// Network. HTTPS GETs over WinHTTP, nothing else:
//   wttr.in/?format=j1 or wttr.in/<city>?format=j1, every 15 minutes while Weather is on (sooner after a failure).
//   lrclib.net/api/get?track_name&artist_name[&album_name&duration], once per new track while a lyrics view is on;
//   lrclib.net/api/search?q=... or ?track_name=... only when the exact lookup misses. Answers go to the on-disk cache.
//   Privacy > Block network access stops both, in HttpGet, which every request goes through, and ends a request that is still out.
//   A failed weather request is tried again later and keeps the last answer until it is too old; a failed lyrics request is tried
//   again after 4 s, up to every 60 s.
//
// Hooks and input.
//   WH_MOUSE_LL, only while the pointer is over the expanded island: forwards the wheel, because some mouse drivers send
//     it to the focused window instead.
//   Raw Input for Caps Lock (while Show Caps Lock is on) and Previous/Next (while the media player is on, for the way a
//     new song slides). The Caps Lock state shown comes from GetKeyState. After a click on the open island, any other key
//     says that somebody types elsewhere, and Tab, Space, and Page Up and Down are no longer the island's. Which key it was
//     is neither kept nor passed on.
//   GetLastInputInfo, for Dim when idle and Hide when idle: when a key or the mouse was last used, not which or where.
//   SetWinEventHook (out of context) for foreground changes, used by Hide in full screen and the hidden-apps list.
//   Media controls go through each player's GlobalSystemMediaTransportControlsSession; no keys are simulated.
//
// Undocumented or sensitive APIs.
//   IPolicyConfig (undocumented COM): sets the default
//     output when one is picked from the output list. Nothing else calls it.
//   NtQueryWnfStateData / RtlSubscribeWnfStateChangeNotification (ntdll): says when a notification arrives, as the
//     listener's own event doesn't work for an app without a package, and reads the Do Not Disturb state. Windows
//     offers no supported way to switch it, so the mod never writes it. The subscriptions are removed on unload.
//   D3DKMTQueryAdapterInfo, query type 62: GPU temperature for the System tab, the same source Task Manager uses.
//   IOCTL_STORAGE_QUERY_PROPERTY on the system drive, opened with no data access: drive temperature for the System tab.
//   WASAPI loopback capture: loudness only, for the waveform. Nothing is stored.
//   Windows.Devices.Radios: switches Wi-Fi and Bluetooth from the Quick toggles tab.
//   IAudioEndpointVolume on the default output: the player's mute button, with a change callback instead of polling.
//   Brightness: WMI (ROOT\WMI, WmiMonitorBrightnessMethods) for a laptop panel, else DDC/CI (dxva2) for the
//     island's monitor. Set only when the slider is dragged, read when the tab opens; both in the background.
//   Power notifications (plugged in, percent left, battery saver, energy saver) plus a 20 s check, for the
//     battery alerts. Without a battery, only low power mode can show one.
//   A DeviceWatcher on paired Bluetooth devices (classic and LE), watching System.Devices.Aep.IsConnected,
//     and one on USB devices as they are plugged in.
//   HKLM\SYSTEM\CurrentControlSet\Control\RadioManagement\SystemRadioState is read, never written, to tell when
//     airplane mode turns on or off. RegNotifyChangeKeyValue says when it may have.
//   Reminders are kept in the mod's local storage (value "Reminders").

#define NOMINMAX
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

