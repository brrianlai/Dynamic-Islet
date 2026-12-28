# Roadmap

Ideas for future versions.

## Planned

### Fixes

- **Expand shortcut over a full-screen app**: after showing the island with the hide/show shortcut, the expand shortcut grows it slightly for about half a second before it opens, and pressing it again hides the island completely instead of only closing it. The tests fake the full-screen app and the keyboard, so reproduce it in real Windows.
- **Expand shortcut won't collapse after full screen**: after leaving a full-screen app, the shortcut still opens the island but no longer closes it. Seen after using the shortcuts inside the app. It may be because the shortcut closes the island only while the island has the keyboard, or because using the hide/show shortcut inside the app left the island's state out of step. Both are unconfirmed.
- **Keyboard highlight while the island hides**: it fades on its own instead of shrinking with the island. Each tab page in the tab strip should record where the pill has moved it, so `RideWithPage` can carry the highlight. This also affects the highlight during opening, closing, and tab switches, so run the animation tests and add one for hide, show, hide.
- **Do Not Disturb waits behind Caps Lock**: turned on a second after Caps Lock is pressed, it shows only once that alert ends. Do Not Disturb and airplane mode should replace a Caps Lock, Num Lock, or output alert, which then doesn't come back.
- **Two alerts when Bluetooth headphones connect**: "Connected" is followed by the output change. Skip the output alert when the output switches to the device that just connected, in either order, and only while Bluetooth alerts are on. Windows' output name usually includes the Bluetooth name, so check with real AirPods that matching names is enough. Matching Windows' [container ID](https://learn.microsoft.com/en-us/windows/win32/properties/props-system-devices-aep-containerid) may be more reliable.

### Alerts

- **Separate battery alerts from other status alerts**: comes before the new alerts below, which would otherwise look and act like battery alerts.
- **Focus session alert**: when a focus session starts or ends.
- **Countdown on the timer's up message**: it should probably start counting down somewhere.
- **Device battery**: the charge of Bluetooth devices and game controllers when they connect, and an alert when it's low. Not every device reports it. Not yet tried on real devices:
  - Bluetooth LE devices with the [Battery Service](https://learn.microsoft.com/en-us/uwp/api/windows.devices.bluetooth.genericattributeprofile.gattserviceuuids.battery): supported, 0 to 100%.
  - Game controllers: [`TryGetBatteryReport`](https://learn.microsoft.com/en-us/uwp/api/windows.gaming.input.gamepad.trygetbatteryreport), or [XInput](https://learn.microsoft.com/en-us/windows/win32/api/xinput/nf-xinput-xinputgetbatteryinformation) with only four levels. Supported, but not every controller reports well.
  - [`System.Devices.BatteryLife`](https://learn.microsoft.com/en-us/windows/win32/properties/props-system-devices-batterylife): supported, but [reportedly empty for classic audio](https://github.com/Favisya/battery-tray).
  - Classic Bluetooth headsets: the undocumented device property [`{104EA319-6EE2-4701-BD47-8DDBF425BBE5} 2`](https://github.com/fredle/battery-tray), reportedly the number Windows' settings show.
  - AirPods and Beats: [Apple's Bluetooth LE advertisements](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor/pull/130), reverse-engineered, with left, right, and case in steps of about 10%. Nearby strangers' AirPods send them too, so filtering by signal strength can still pick the wrong pair.

### Online data

Each new service needs a row in the readmes' privacy table and has to respect **Block network access**.

- **Moon page**: the moon's phase, illumination, moonrise, and moonset in the weather tab. wttr.in's forecast, which the mod already downloads, includes them.
- **Sun page**: sunrise, sunset, and the sun's position in the weather tab. wttr.in gives only sunrise and sunset, and the mod already works out the position from the coordinates and the time. It can show golden hour's start and end too, by solving the sunrise formula in `src/weather/conditions.cpp` for other heights, usually -4° and 6°. Near the poles, there are days without one.
- **Thunder and frost warnings**: next to the collapsed island's rain note, from the chances in wttr.in's hourly forecast.
- **Dew point**: shown only as a note under Humidity now, worked out from the temperature and humidity. wttr.in's hourly forecast includes it too.
- **Hourly or three-day forecast**: a switch between the two in the weather tab. wttr.in's answer already covers three days with each day's high and low, but the mod reads only today's.
- **Heat index**: wttr.in gives it only in the hourly forecast, not in the current conditions.
- **Public holidays**: a colored dot under the date on the calendar tab, with the holiday's name on hover. From [Nager.Date](https://date.nager.at).
- **Currency exchange rates**: from [Frankfurter](https://frankfurter.dev/). Where they go on the island is still open.

### Look

- **Light mode and acrylic**: a light version of the island, and a setting for a blurred background in either mode. [The plan](plans/light-mode.md).
- **Acrylic while dimmed**: Windows' blurred background behind the island while it is dimmed. [The plan](plans/acrylic-while-dimmed.md).
- **Weather texts that change on their own**: when the units change or a new forecast arrives, only the texts that differ fade, such as "km/h", instead of the whole page.
- **Redesign the new timer menu**.
- **Redesign the tools page**: maybe make the screenshot and calculator buttons rounded squares, so that four tool buttons fit.
- **Buttons when a timer ends**: a gray X and an orange restart icon.

### Other

- **Microphone and camera in use**: a small dot while an app uses either one, and which app it is.
- **Middle-click to play or pause**: on the collapsed island, without opening the player.

## Ideas

- **Acrylic border**: the faint border as a blurred edge instead of a plain one, after [the acrylic](plans/light-mode.md#acrylic).
- **Night light**: a button that opens its page in Windows' settings, since Windows has no supported way for apps to switch it.
- **Lock and sleep** buttons.

The last two need a new layout first, since quick toggles and the control center are full.

## Code cleanup

One at a time, with nothing that looks or works differently.

- **Split up `src/island/loop.cpp`**: move the monitor and position code into a class of its own, give each way of being hidden in `Hidden()` its own function, and build the facts for `DecideShowing` in one place.
- **Split up `src/tools/forms.cpp`**: move the click handling, menus, and global hotkeys out, and leave the forms and the date picker.
- **Split up `src/render/canvas.cpp`**: move click areas and keyboard outlines into one file, and the rounded shapes with their cache into another. Use `std::array`, a default `==`, and `std::ranges::min_element`.
- **Split up `src/alerts/notifications.cpp`**: move Do Not Disturb detection away from notification reading, and give the subscribe function a name that covers notification events too. Use `using` and handles that release themselves. Do Not Disturb needs trying in real Windows.
- **Split up `src/render/cover_art.cpp`**: move the general image-drawing helpers out, leaving the cover, its colors, and the app icon. Use `std::optional` instead of `~0ull` for no value.
- **Split up `src/weather/conditions.cpp`**: separate the sun math from the weather descriptions. Use `std::numbers::pi` and `std::from_chars`.
- **Tidy `src/render/measure.cpp`**: move its unrelated pieces next to what uses them.
- **Tidy `src/media/source_choice.cpp`**: keep the picked source's shared values together, and use `std::ranges::find`.
- **Tidy `src/ui/time_format.cpp`**: separate time zones from time and date formatting.
- **Keep the roll tests' members private**: `ends_` in `src/tools/timer_page.cpp` and `rows_` in `src/tools/reminders_page.cpp` are public only so that the tests can see whether they roll. A small read-only accessor on each page, saying whether it is rolling and from what, would let them be private again.

## Once Windhawk 2.0 is stable

- Sliders and minimum and maximum values for number settings.
- A font picker, and a box to press a shortcut in.
- Hiding settings that don't apply, such as the weather settings while weather is off.

These can also be added earlier with [2.0 annotations that 1.7.3 ignores](https://github.com/ramensoftware/windhawk/wiki/Creating-a-new-mod#settings-compatibility-with-windhawk-173).
