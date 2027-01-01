# Roadmap

All plans are in [docs/plans](plans/). The [code conventions](code-conventions.md#conventions-for-ongoing-changes) apply to every change.

## Before 0.9.1

Still to try in Windhawk. The tests can't cover these, or only with stand-ins.

| Check                 | Exercise                                                                                                                                                          | Expected result                                                                                                              |
| --------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------- |
| Audio outputs         | Change the volume while switching quickly between outputs, also with the slider held. Then disable one in Windows' sound settings and enable it again.            | Each output keeps its own volume, and the controls work after it is back.                                                    |
| Brightness            | On a laptop with one or more external monitors, move the slider on each screen and use the brightness keys with the tab open. Try a screen that can't be changed. | Only the screen the island is on changes, the slider follows the keys, and it says Unavailable where nothing can be changed. |
| Players               | Seek, pause, and resume in Spotify, Apple Music, and a browser. Hold the timeline while a repeated song starts again.                                             | The position stays right, and nothing jumps in the new song.                                                                 |
| Sleep timer           | Let it end with two players and an ignored app playing.                                                                                                           | Both players pause, and the ignored app plays on.                                                                            |
| Alarm                 | Try each length, and dismiss and snooze halfway. Change the volume and turn on Do Not Disturb.                                                                    | It rings for that long and stops at once when answered.                                                                      |
| Notifications         | Send from apps with the same name, from unknown senders, and with text that arrives late. Dismiss one, and one that its app has replaced.                         | The others stay in Windows, each has its own app's icon, and late text shows.                                                |
| Clicked notifications | Click one from a desktop app, one from a Store app, and one whose app can't be opened.                                                                            | The banner goes at once. It stays in Windows if its app can't be opened or isn't sure to be the right one.                   |
| Battery               | Run low over a real game, and after nobody has been at the PC.                                                                                                    | The warning shows.                                                                                                           |
| Devices               | Pair a Bluetooth device that connects at once. Plug in two identical USB devices, then one with several parts.                                                    | Each device is announced once.                                                                                               |
| Long menu             | Scroll one that is taller than the screen, and click while it still moves.                                                                                        | It scrolls smoothly, and the row under the pointer is picked.                                                                |
| Keyboard              | Open the right-click menu with the keyboard, and choose a shortcut that another program has.                                                                      | The menu works, and the island goes on without that shortcut.                                                                |
| Restart               | Turn the mod off during an output change or a USB connection, and turn it on again twice.                                                                         | No hang, and no repeated or doubled alert.                                                                                   |
| Long use              | Leave it running for a day.                                                                                                                                       | Memory and wakes stay where they were.                                                                                       |
| Compared with 0.9.0   | Expand, dismiss, move across monitors, and leave idle.                                                                                                            | The same placement, timing, and click areas, apart from the changelog.                                                       |

## Code

Do these one at a time, alongside work on the same files, and compare motion and screenshots after each. The [performance notes](plans/performance.md) say what was measured, and how to measure again.

- **Lyrics and player.** Use one check for whether the lyrics belong to the song in the events, menu, sync and drawing. Move the timeline out of `src/media/view.cpp`, then the buttons, cover, titles and volume.
- **Loop.** Move building the scene, scheduling and deciding what a hover or click does out of `src/island/loop.cpp`. It stays the one place that sets their order.
- **Forms.** Split `src/tools/forms.cpp` into number fields, the reminder form, the date picker and keys. Move the clipboard to `src/platform/`.
- **Requests.** Give requests to Windows and players the same handling of refusals, timeouts and newer requests.
- **Menus.** Separate the commands, layout, navigation and drawing. Give rows that come and go stable IDs.
- **Settings.** Read a setting's value, default and choices in one place, before starting the settings page.
- **Cleanup.** Replace integer hit IDs with typed ones, use `std::chrono` at the boundaries, name recurring timings and look through the empty exception handlers.

### To look into

Found while reading the code, and not seen to go wrong.

- Hiding for a Store app goes by its window's title, so it misses names under four letters and those that aren't in the title.
- The media events could stay registered if Windows fails halfway through registering them.
- The calendar keeps its day names until the next day when the regional settings change.
- A reminder that comes due while the graphics can't start at all waits for them.
- The System tab doesn't try again if its counters weren't there at first.
- A reminder that comes due during a timer's alarm makes no sound of its own.

### Left as it is

- A notification whose app has no window with its ID brings up the window of the same name, and stays in Windows. Starting the app by its ID instead could open a second copy.
- A player that accepts a jump and never reports it keeps the new position. Going back after a while would be wrong for those that did jump and only report rarely.

## Phase 3 - Prototype navigation and redesign tools

### Prototypes

Use the existing concept variants as a starting point. Review the following interactions at island size.

- **Navigation.** Turn the Weather and System headings into pill buttons with a dropdown icon. Try a context menu with a leading icon per page. Highlight the back button and title together on hover.
- **Weather.** Put both arrows in a top-right pill with an Hourly / 3 days segmented control to its left. Find space for the city name and test long names. Use Sun alternate A for the graph. While the weather can't be reached, try a retry button, the place asked for and the last update. Tell an unknown place from a lost connection where the service does.
- **Graphs and readings.** Keep gradients, small accent-coloured labels such as “Air temperature 25°” and readings on hover. Keep System cards and the current CPU and GPU titles. Start a graph at its first reading instead of at 0. Show upload beside download, since the network percentage counts both. Name the busiest drive, which the total for all drives can hide.
- **Tools.** Use the overview without currency. Try rounded-square screenshot and calculator buttons in a four-tool layout. Make the cards behave alike, also while a tool is running, and show the next reminder.
- **Timer.** Explore New timer, Timer alternate B and Time since completion. Use separate buttons and let the mouse wheel adjust hours, minutes and seconds independently. Separate editing from starting, make clear what the checkmark does, and offer recent durations. Keep a half-typed time when something interrupts, and say when the limit is reached.
- **Reminders.** Show just “Nothing scheduled” and a top-right + button in the empty state. Use New reminder alternate A for creation. Try asking before a new reminder with text in it is closed and lost. Tell editing from creating, confirm a save, and say when the limit of 50 is reached. Allow undoing a reminder that was ticked off. Give the three under the calendar date more room, and test times around daylight saving changes.

### Appearance and controls

Implement the selected navigation, tools and timer designs. Give the finished timer a grey X and orange restart button. Decide whether the expiry alert needs a countdown alongside elapsed time. Add middle-click play or pause on the collapsed island without opening the player.

In the player, show LIVE for a stream and no times when the length isn't known. Hide seeking when the player can't seek.

### Tools after a restart

Keep a running or paused timer and stopwatch when the mod or the PC restarts. Decide first what happens to a timer that ran out meanwhile.

## Phase 4 - Expand weather and calendar

### Weather

- Add hourly and three-day views with daily highs and lows. The forecast from wttr.in comes in steps of three hours. Fade only changed text when units or forecasts change.
- Use the same forecast for moon phase, illumination, moonrise and moonset. Add thunder and frost chances beside the collapsed rain note.
- Show the sun's position. Extend `src/weather/sun.cpp` for golden hour using roughly −4° and 6°. Handle days without a crossing at high latitudes.
- Consider hourly dew point alongside the calculated Humidity note. Use hourly heat index where available.

### Calendar and privacy

Follow the [calendar and privacy plan](plans/calendar-and-privacy.md) for optional public holiday dots and names on hover or keyboard focus. Verify regional coverage, document the service in both readmes and enforce **Block network access**.

## Phase 5 - Add alerts and device indicators

### Alerts

Follow the [alerts plan](plans/alerts.md) to announce Windows Focus sessions and indicate microphone and camera use. Verify each signal independently in Windhawk before showing app names.

Show more of a long notification on a deliberate hover. Make it visible that a notification can be dismissed, and that dismissing a group dismisses all of it. Consider hiding the text or the whole alert while the screen is shared.

### Phone Link

Support Phone Link, primarily for notifications from the phone. Start with what its Windows notifications already say: the phone's app, the sender and the text. Check whether they can be told apart by phone app, and whether dismissing one on the island also clears it on the phone. Show each one once, also if the same app runs on the PC, and tell the phone's from the PC's.

### Device battery

Windows documents Bluetooth LE and classic headset battery reporting. Individual devices and drivers still need testing. Start with Windows device properties, then try direct LE reads and controller reports. XInput supplies four levels only. Keep undocumented headset properties and AirPods component readings experimental.

Follow the [device battery plan](plans/device-battery.md) to validate hardware, add charge to the existing connection alert without delaying it and prevent duplicate low-battery warnings.

## Phase 6 - Extend appearance and settings

### Appearance

Start with [solid light and dark themes](plans/light-mode.md) and check accent contrast. The island currently fades as one solid picture. Prototype [acrylic while dimmed](plans/acrylic-while-dimmed.md) before offering [acrylic while awake](plans/light-mode.md#acrylic) or experimenting with a blurred border.

### Settings page

Add a settings page on the island that replaces most of the right-click menu. Keep quick actions for the open page in the menu, such as starting a timer. Prototype the layout first and decide which settings stay in Windhawk only. The [settings page plan](plans/settings-page.md) has a first outline.

### Controls

Add a sound mixer menu with a volume slider and mute for each app that is playing sound. Open it from the Sound card.

In the quick toggles:

- Tell the icon's click from the row's, and show a long device name in full on hover.
- Dim the volume slider without an output, with a dash for its level, as the brightness slider already is.
- Make a muted microphone unmistakable, and a muted output that still shows 100%.
- Show that a change is on its way, and say when Windows refuses it.

Redesign the full quick toggles and control centre layouts before considering Lock, Sleep and a shortcut to Windows Night light settings.

### Windhawk 2.0

Once stable, add sliders and numeric limits, font and shortcut pickers, and conditional settings such as hiding Weather options when disabled. Evaluate [backward-compatible annotations](https://github.com/ramensoftware/windhawk/wiki/Creating-a-new-mod#settings-compatibility-with-windhawk-173) for earlier adoption.
