# Roadmap

Ideas for future versions.

## Planned

### Fixes

- **Expand shortcut over a full-screen app**: after showing the island with the hide/show shortcut, the expand shortcut grows it slightly for about half a second before it opens, and pressing it again hides the island completely instead of only closing it. The tests fake the full-screen app and the keyboard, so reproduce it in real Windows.
- **Expand shortcut won't collapse after full screen**: after leaving a full-screen app, the shortcut still opens the island but no longer closes it. Seen after using the shortcuts inside the app. It may be because the shortcut closes the island only while the island has the keyboard, or because using the hide/show shortcut inside the app left the island's state out of step. Both are unconfirmed.
- **Keyboard highlight while the island hides**: it fades on its own instead of shrinking with the island. Each tab page in the tab strip should record where the pill has moved it, so `RideWithPage` can carry the highlight. This also affects the highlight during opening, closing, and tab switches, so run the animation tests and add one for hide, show, hide.

### Alerts

- **Separate battery alerts from other status alerts**: comes before the new alerts below, which would otherwise look and act like battery alerts.
- **Focus session alert**: when a focus session starts or ends.
- **Countdown on the timer's up message**: it should probably start counting down somewhere.
- **Device battery**: the charge of Bluetooth devices and game controllers when they connect, and an alert when it's low. Not every device reports it.

### Look

- **Light mode and acrylic**: a light version of the island, and a setting for a blurred background in either mode. [The plan](plans/light-mode.md).
- **Acrylic while dimmed**: Windows' blurred background behind the island while it is dimmed. [The plan](plans/acrylic-while-dimmed.md).
- **Weather texts that change on their own**: when the units change or a new forecast arrives, only the texts that differ fade, such as "km/h", instead of the whole page.
- **Redesign the new timer menu**.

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

## Once Windhawk 2.0 is stable

- Sliders and minimum and maximum values for number settings.
- A font picker, and a box to press a shortcut in.
- Hiding settings that don't apply, such as the weather settings while weather is off.

These can also be added earlier with [2.0 annotations that 1.7.3 ignores](https://github.com/ramensoftware/windhawk/wiki/Creating-a-new-mod#settings-compatibility-with-windhawk-173).
