# Roadmap

Ideas for future versions.

## Planned

### Fixes

- **Hover only what is under the mouse**: a fix for the collapsed pill also gaining its hover effect while the mouse is only over an alert or a notification. They should be separate objects.

### Alerts

- **Separate battery alerts from other status alerts**: comes before the new alerts below, which would otherwise look and act like battery alerts.
- **Num Lock alert**: like the one for Caps Lock, with its own setting.
- **Focus session alert**: when a focus session starts or ends.
- **Device battery**: the charge of Bluetooth devices and game controllers when they connect, and an alert when it's low. Not every device reports it.

### Notifications

- **Clear from Windows**: dismissing a notification on the island also removes it from Windows.
- **Choose the apps** whose notifications show.

### Look

- **Faint border**: off, 1 px, or 2 px, so the island stands out on dark backgrounds.
- **Light mode and acrylic**: a light version of the island, and a setting for a blurred background in either mode. [The plan](plans/light-mode.md).
- **Acrylic while dimmed**: Windows' blurred background behind the island while it is dimmed. [The plan](plans/acrylic-while-dimmed.md).
- **Weather texts that change on their own**: when the units change or a new forecast arrives, only the texts that differ fade, such as "km/h", instead of the whole page.

### Other

- **Microphone and camera in use**: a small dot while an app uses either one, and which app it is.
- **Keyboard shortcut to expand the island**, so it can be used without the mouse.

## Ideas

- **Night light**: a button that opens its page in Windows' settings, since Windows has no supported way for apps to switch it.
- **Lock and sleep** buttons.

Both need a new layout first, since quick toggles and the control center are full.

## Code cleanup

One at a time, with nothing that looks or works differently.

- **Split up `src/island/loop.cpp`**: move the monitor and position code into a class of its own, give each way of being hidden in `Hidden()` its own function, and build the facts for `DecideShowing` in one place.
- **Split up `src/tools/forms.cpp`**: move the click handling, menus, and global hotkeys out, and leave the forms and the date picker.
- **Split up `tests/clicks_test.cpp`** by theme, still compiled as one program.
- **Share the counting big number** between the weather and system tabs, which each have their own copy.
- **Look up a label's text layout once**: it is looked up to measure it, and again to draw it. Too quick to notice, but simpler.
- **Ask for the first day of the week once** in the date picker, and pass it on, instead of asking for each day. Also for simplicity.

## Once Windhawk 2.0 is stable

- Sliders and minimum and maximum values for number settings.
- A font picker, and a box to press a shortcut in.
- Hiding settings that don't apply, such as the weather settings while weather is off.

These can also be added earlier with [2.0 annotations that 1.7.3 ignores](https://github.com/ramensoftware/windhawk/wiki/Creating-a-new-mod#settings-compatibility-with-windhawk-173).
