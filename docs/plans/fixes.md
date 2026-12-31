# Fixes plan

[Phase 1](../roadmap.md#phase-1---fixes) · [Phase 2](../roadmap.md#bugs-to-fix-first) · [Architecture](../architecture.md)

Each entry has the cause, the fix that removes it, and how to check it. Several replace an earlier fix that only hid the symptom. The old code goes in the same commit as its replacement.

## Broken by the last round

### Test events

- **Cause.** `20ba3f8` made `PostEvent` drop events while `Tasks::stopping` is set. The click and random tests set that flag to keep clicks away from the PC's sound, radios, and apps, so their own events are dropped too. 38 click checks fail, and all pass without that line.
- **Fix.** Keep the guard. Give the tests a switch of their own for outside work, and leave `stopping` for shutdown.
- **Check.** All click tests pass. The random test also fails if none of its events arrive.

### Alert text

- **Cause.** Windows draws small text only at whole pixel sizes. An alert swells from 96% to 100%, so its letters jump to the next size on the way. At 125% scaling, 14 px text rests at 17.5 px, and the jump comes just as the alert lands. Turning off font hinting doesn't help.
- **Now.** `beb620e` draws each label into a picture and scales that. The jump is gone, but the text is blurry until it lands, and every other zoom still has the jump.
- **Fix.** Text at rest stays as it is. Alerts and turning tabs move their words without resizing them. Labels that do change size, as on System pages, are outlines on the way, and the usual letters again before they stop. A hiding island still scales its text. This removes `AlertText` and its surfaces.

| Way | Biggest jump at 125% | Sharpness while moving, compared with at rest |
| --- | --- | --- |
| Before `beb620e` | 9.6% | 100% |
| Scaled picture (now) | 1.0% | 87% |
| Outlines instead of cached letters | 1.1% | 100%, but all text is a little softer at rest |
| Letters keep their size | 0.4% | 100% |

Measured on 14 px semibold text with Windows' software renderer. The scaled picture drops to 67% at 175%.

- **Tried and dropped.** Outlines at all times move perfectly, but text is 4–19% lighter and softer, and no longer looks like Segoe UI Variable. Outlines that give way to the usual letters once text has stopped show it: the dot of an i floats up, and text changes in weight. Direct2D also draws outlines bolder in a solid color than in a see-through one, so text pops at the end of a fade unless it is never quite solid.
- **Check.** Prototype it first, next to the current version, with slow motion. Then compare at 100%, 125%, 150%, and 175%.

### Text that jumps as it settles

- **Cause.** Each line of text remembers its place between pixels, and has to be recognized from one frame to the next. Before `110e1d0`, that went by the text's layout, which is replaced when its width changes. Now it goes by the line of code that draws it, which changes when a label moves from a System page to the overview. `f0cc7fb` adds row IDs to most lists to make up for that, and one figure still jumps.
- **Fix.** Recognize a label by its words and font, without the width. A trial brought all six figures back to exactly how smooth they were before. Keep row IDs only in lists that can show the same words twice.
- **Check.** The figure check in `tests/shots_test.cpp` passes, `text_motion` still covers a width change and reordered rows, and the 27 changed pictures are looked at again.

## Fixes that hid the symptom

### Volume on the wrong output

- **Cause.** A volume or mute request doesn't say which output it is for. Five commits (`2e89305`, `cd9dc39`, `e941255`, `0263809`, `fde4ddc`) work that out afterward with versions, a lock, and retries. A change made right after picking another output can still reach the old one.
- **Fix.** Put the output's ID in `SetVolume` and `SetMute`, and open that output to write to it. `VolumeReported` carries the ID too, so a late report from the former output is ignored. `OutputBinding`, `DefaultOutput`, and the retries in `WriteOutputVolume` go. The waveform still needs to know when the output changes.
- **Check.** Switch from A to B to C while dragging the slider, with late and missing notifications from Windows. Each level reaches only the output that was shown.

### Reminder time

- **Cause.** Setting the hour also overwrites AM or PM, and separate flags try to remember whether it was chosen. Typed and pasted times go different ways.
- **Seen.** Picking PM and pasting `3:30` gives 3:30 AM. After midnight, changing only the minutes of a 3 PM reminder can also move it to the morning.
- **Fix.** One function takes an hour, a minute, and maybe AM or PM. AM or PM in the text goes first, then a 24-hour time, then the half that was picked or loaded, and then whichever comes sooner. `halfChosen` becomes the picked half, or none.
- **Check.** Typed and pasted times with and without a picked half, 00, noon, midnight, and editing only the minutes.

### Alerts that erase each other

- **Cause.** Do Not Disturb takes down a low battery warning before the loop decides whether it may show at all. Each alert clears the others by hand, and the block that follows doesn't say which alert it meant, so it can also take down airplane mode.
- **Fix.** Keep one rule for which alert replaces which. A low battery warning waits under other alerts instead of being cleared. `DoNotDisturbBlocked` carries the alert's revision.
- **Check.** Low battery, then Do Not Disturb on, blocked, and off. Airplane mode right before a block.

### Bluetooth announced by name

- **Cause.** One device can connect as both classic and LE, and repeats are dropped by name within five seconds. A quick reconnect or a second device with the same name is never announced.
- **Fix.** Announce a device when the first of its connections comes up, by its container ID. A device without one counts on its own. Read a new container ID even when the connection didn't change.
- **Check.** Two devices with one name, a quick reconnect, and a device with both kinds of connection. Real headphones have to show that both kinds share a container ID.

## Other bugs

### Timer menu

"Pause timer" toggles whatever state the timer is in, so if it ends while the menu is open, the click starts it again. Send pause and resume as actions of their own that do nothing in any other state. The stopwatch's menu has the same pattern.

### Menus after a graphics reset

The menu keeps a line style that belongs to the former graphics device. Drawing with it failed in a trial with `D2DERR_WRONG_FACTORY`, so rows with a tick or an arrow would stay blank until a restart. Reset it with the rest in `CloseNow` (`src/menus/menu_window.cpp`). Check it by replacing the renderer between two openings.

### New lap while going back

- **Wanted.** A new lap goes on moving into place while its page leaves, as `dev` does. A version that froze the laps and moved them with the page was tried and turned down.
- **Cause.** If the lap and Back land in the same frame, the new row is there at once instead. `DrawLaps` makes room for it only on a page that stays (`live`).
- **Fix.** Make room for it on a page that leaves as well.
- **Check.** Add a motion test with a lap before, and in the same frame as, the click on Back. Also return to the page halfway.

### Clicked notifications

A click removes the notification from Windows before it is known whether its app opens, so one whose app can't be found is lost. Take the banner down at once as now, and remove it from Windows once the app has opened. A banner that stands for several still removes them all. Dismissing stays as it is.

### Open menu

The full-screen check is skipped while a menu is open, but stays due. After about five seconds, the loop wakes about 30 times a second for nothing, and on a 59 Hz screen it never sleeps. Move the check to when the menu closes (`src/island/loop.cpp`), and check the number of wakes at 59 and 60 Hz.

### Replaced notifications

An app can replace a notification and keep its number. If the old one is dismissed on the island while the new one waits behind another app's, the new one is removed from Windows. Keep the time next to the number, let a replacement take the old one's place without raising the count, and compare the time again before removing it.

## Smaller fixes

- An app that was just excluded can still show a notification that was already waiting. Check waiting ones again when the setting changes.
- A song with the same title and artist as the one before, such as a live version, keeps the other one's lyrics. Compare the album and length as well, and allow for details that arrive late.
- While the graphics can't be brought back, timers, reminders, and the sleep timer don't go off on a visible island. Check them before waiting for the graphics.

## Found in review

Left over from the fixes above, and found by reading the code. Reproduce each one with a failing test before fixing it.

### Volume while the output changes

- **Cause.** Requests name their output now, but the level that is shown isn't tied to one. After a switch, the island names the new output at once and still has the old one's level until Windows reports the new one. The wheel and the arrow keys count from the level that is shown, so they can give the headphones what the speakers had. `Send` also applies events that were waiting first, so the output can change between a click and its effect.
- **Fix.** Keep the ID of the output that the level and mute were reported for. Send that ID with each volume and mute request, and drop the request if another output is shown by then. Until the new output has reported, its level can't be changed from the old one's. The ID of the shown output alone isn't enough, since that changes before the level does.
- **Check.** Speakers at 80% and headphones at 20%. Turn the wheel, press an arrow key, mute, and drag the slider with the switch still waiting, after the switch but before the report, and after both. Do it for a switch in Windows and one picked on the island.

### Excluding the app that is showing

- **Cause.** `AppsChosen` only goes through the notifications that wait. The one on the island stays, and opening the island puts it back in line, so it shows once more on closing.
- **Fix.** Take it down as well, and go on to the next one. All of them stay in Windows.
- **Check.** Exclude the app that is showing with and without others waiting, then open and close the island.

### Low power warning that is out of date

- **Cause.** `BatteryRead` drops or updates a low battery warning only while it waits for the island to close. One that is up, or covered by a Bluetooth or USB alert, stays as it was. Opening the island then puts the old one in line, and it can show much later.
- **Fix.** Use one rule for the warning wherever it is.
- **Check.** Turn the energy saver off and plug in while the warning is up, covered, and waiting. With it covered, also open and close the island.

### Weather pages after an update

- **Cause.** `c694092` removed the code that read the old Weather pages setting, as unused. 0.9.0 still has that setting, so anybody who left pages out there gets all of them back with 0.9.1. The lyric timing setting is still carried over.
- **Fix.** Read the old setting until pages have been picked in the menu, as before `c694092`. The order isn't kept, since pages have a fixed one now.
- **Check.** An old setting with some pages, with none, and with a pick in the menu.

### Smaller ones

- `OpenNotificationApp` says that it worked whenever it finds a window, even if Windows doesn't bring it to the front. Return what `SetForegroundWindow` says, and keep the notification in Windows if that failed.
- Dismissing an alert can cut short the one under it. A notification with five seconds left and a Caps Lock alert over it for half a second goes two seconds after that is dismissed. `DismissQuick` takes off all the time that the upper alert had left, not only what was added for the wait.
- A player command looks up its player when its turn comes. If the player before it doesn't answer for some seconds and another one is picked meanwhile, a skip or a seek reaches that one. Name the player in the request. The sleep timer still pauses whatever plays.

## Found while planning phase 2

Found by reading the code. Reproduce each one with a failing test before fixing it.

### Expand shortcut without the keyboard

- **Cause.** `TakeForShortcut` marks the island as opened by the shortcut before it knows whether Windows handed over the keyboard. Only losing the keyboard ends that by itself, and an island that never had it can't lose it. `Lost`, `Release`, and the menu's `Close` each clear the mark by hand.
- **Fix.** Keep one session for the shortcut, with one place that ends it. It ends when the keyboard goes to another app or, if the island never got it, when another app comes to the front. The island's own menu doesn't end it.
- **Check.** Windows refusing the keyboard, then another app coming to the front. Also the shortcut again, a click, the menu, and hiding the island.

### Pinned over a full-screen app

- **Cause.** `DecideShowing` lets a pinned island show over a full-screen app. `OpenOrCloseWithKeys` and `TakeInput` work it out again and leave out the pin, so the shortcut is ignored, and so is the wheel with mouse drivers that send it to the focused window.
- **Fix.** Both use the same answer as the drawing. The [full-screen step](architecture.md#1-full-screen) then removes the remaining copies.
- **Check.** The shortcut and the wheel over a full-screen app, with the island pinned, revealed, and neither.

### Alert buttons

- **Cause.** Snooze and Dismiss answer whichever alert is first when the button is released. Clicks are ignored for 0.4 seconds after the first one changes, which doesn't help when the button is held for longer.
- **Fix.** Remember the alert's ID when the button is pressed, and send it with the answer, as the right-click menu does. Enter uses the alert that is shown.
- **Check.** Press on a reminder, let a timer end, and release after 0.2 and 0.6 seconds. Neither alert may be answered. Then answer two alerts in a row.

### Reminder rows

- **Cause.** A click area carries the row's number, and the reminder is looked up by it in the newest list. The list may have changed since the row was drawn or pressed.
- **Fix.** Put the reminder's ID in the click area. Clicks, the right-click menu, and the keyboard all use it.
- **Check.** Press on a row, remove the one above it, and release. Do the same with the circle, beside the calendar, and with the menu.

## Looked at and left out

These were in the bug review but aren't worth a change. They are intended, have no effect that shows, or need timing that doesn't happen in practice.

- **Shutdown.** Sounds or work that end late, and the total waiting time. The process ends right after.
- **Rare failures of Windows.** The window or a brush can't be made, part of a media or audio subscription fails, or an output switch is refused after a newer one.
- **Split-second races.** A notification right as Do Not Disturb turns on, one that expires as the island opens, a lyric timing change during a reload, or an output change during a lookup.
- **Menus that change.** After a pick, a device or player that is replaced by another in the same moment takes its row. That needs one to go and one to come while the menu is open.
- **Player switches.** Another player that starts within four seconds of picking one doesn't open the island.
- **Intended.** The quiet time after waking for USB and after picking a device, the slower check for notifications, icons that come after the text, and rows that stay while a menu is open.
- **No effect.** Lyrics turned on in a menu that was open while network access was blocked, since nothing is requested. Skips on ignored players, border sizes that aren't in the list, and menus taller than the screen, which takes about 30 rows.
