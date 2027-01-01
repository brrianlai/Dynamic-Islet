# Roadmap

All plans are in [docs/plans](plans/).

## Phase 1 - Fixes

The [fixes plan](plans/fixes.md) has the cause, the fix, and the checks for each. They go in this order.

### Before the fixes

- [x] Indent all of `src/` with tabs, in a commit of its own that changes nothing else. `dist/` has to come out the same.

### Broken by the last round

- [x] [Test events](plans/fixes.md#test-events). 38 click checks fail because the tests' own events are dropped. This comes first, since the other fixes rely on these tests.
- [x] [Alert text](plans/fixes.md#alert-text). Alerts are blurry until they land, and text on turning tabs and System pages warbles as it changes size.
- [x] [Text that jumps as it settles](plans/fixes.md#text-that-jumps-as-it-settles). A System figure jumps when its page closes.

### Fixes that hid the symptom

- [x] [Volume on the wrong output](plans/fixes.md#volume-on-the-wrong-output). Requests should name their output. This replaces five earlier fixes.
- [x] [Reminder time](plans/fixes.md#reminder-time). Picking PM and pasting `3:30` gives 3:30 AM.
- [x] [Alerts that erase each other](plans/fixes.md#alerts-that-erase-each-other). A Do Not Disturb alert that never shows removes a low battery warning.
- [x] [Bluetooth announced by name](plans/fixes.md#bluetooth-announced-by-name). A quick reconnect or a second device with the same name isn't announced.

### Other bugs

- [x] [Timer menu](plans/fixes.md#timer-menu). "Pause timer" restarts a timer that has just ended.
- [x] [Menus after a graphics reset](plans/fixes.md#menus-after-a-graphics-reset). Rows with a tick or an arrow would stay blank.
- [x] [New lap while going back](plans/fixes.md#new-lap-while-going-back). If both land in the same frame, the lap is there at once instead of moving into place.
- [x] [Clicked notifications](plans/fixes.md#clicked-notifications). Remove one from Windows only when its app opens.
- [x] [Open menu](plans/fixes.md#open-menu). It keeps the loop awake, and on a 59 Hz screen the loop never sleeps.
- [x] [Replaced notifications](plans/fixes.md#replaced-notifications). Dismissing an old one can remove the new one from Windows.
- [x] [Smaller fixes](plans/fixes.md#smaller-fixes) for the notification filter, lyrics of another version, and alarms while the graphics are down.

### Found in review

Left over from the fixes above.

- [x] [Volume while the output changes](plans/fixes.md#volume-while-the-output-changes). The wheel can give a new output the old one's level.
- [x] [Excluding the app that is showing](plans/fixes.md#excluding-the-app-that-is-showing). Its notification comes back after the island was open.
- [x] [Low power warning that is out of date](plans/fixes.md#low-power-warning-that-is-out-of-date). It can still show once the energy saver is off.
- [x] [Weather pages after an update](plans/fixes.md#weather-pages-after-an-update). Pages left out in 0.9.0 come back.
- [x] [Smaller ones](plans/fixes.md#smaller-ones) for clicked notifications, alerts under a dismissed one, and player commands.

### Release verification

To try in Windows once the fixes are in.

| Check | Exercise | Expected result |
| --- | --- | --- |
| Audio outputs | Change the volume while switching quickly between outputs. Then disable one in Windows' sound settings and enable it again. | Each output keeps its own volume, and the controls work after it is back. |
| Notification identity | Send from apps with the same name and from unknown senders. Dismiss one. | The others stay in Windows, and each has its own app's icon. |
| Clicked notifications | Click one whose app opens and one whose app can't be opened. | The banner goes at once, but only the first one leaves Windows. |
| Replaced notifications | Dismiss one that its app has replaced while the new one waits. | The new one stays in Windows. |
| Restart | Turn the mod off during an output change or a USB connection, and turn it on again twice. | No hang, and no repeated or doubled alert. |
| Compared with 0.9.0 | Expand, dismiss, move across monitors, and leave idle. | The same placement, timing, and click areas, apart from the changelog. |

## Phase 2 - Simplify ownership and measure performance

The parts go in this order. Each bug gets a commit of its own, before the code around it moves.

### Bugs to fix first

The [fixes plan](plans/fixes.md#found-while-planning-phase-2) has the cause, the fix, and the checks for each.

- [x] [Expand shortcut without the keyboard](plans/fixes.md#expand-shortcut-without-the-keyboard). The island can stay open when Windows doesn't hand over the keyboard.
- [x] [Pinned over a full-screen app](plans/fixes.md#pinned-over-a-full-screen-app). The pinned island shows, but the expand shortcut does nothing.
- [x] [Alert buttons](plans/fixes.md#alert-buttons). A long press on Snooze or Dismiss can answer an alert that has just taken the first one's place.
- [x] [Reminder rows](plans/fixes.md#reminder-rows). A click goes by the row's number, so it can reach another reminder when the list changes.

### Architecture

[Architecture plan](plans/architecture.md) · [Current architecture](architecture.md)

- [x] **Wake counter.** Count the loop's wakes in the test build, next to its frames, and record both before changing the loop.
- [x] **Full screen.** One flag stands for a full-screen app, a hidden app, and the auto-hide setting, and each place combines it with others in its own way. Keep these facts apart, and decide once whether the island may show.
- [x] **Clicks.** Publish the click areas, the pills, and their place together, once the frame is on the screen. Use one rule for which tool is under the pointer.
- [x] **Ownership.** Let one object own the watched audio output, and build each menu from one copy of the settings.

### Performance

[Performance plan](plans/performance.md)

*On hold, apart from the wake counter.*

Measure before changing anything. Idle wakes come first, then System descriptions and text lookups.

### Code conventions

Apply the [code conventions](plans/code-conventions.md#conventions-for-ongoing-changes) as files change.

- [x] Remove the checks for page numbers and lock keys that can't occur from `692ba35`, with their tests. Keep the `default` for shortcuts, since that number comes with a Windows message.
- [x] Put `EndRollingFrom` and `WaitRollingFrom`, which only the tests use, between `// @testing` markers.

### Test coverage

Optional, and nothing else waits for it. Find redundant tests with the [review procedure](plans/code-conventions.md#review-the-test-suite).

## Phase 3 - Prototype navigation and redesign tools

### Prototypes

Use the existing concept variants as a starting point. Review the following interactions at island size.

- **Navigation.** Turn the Weather and System headings into pill buttons with a dropdown icon. Try a context menu with a leading icon per page. Highlight the back button and title together on hover.
- **Weather.** Put both arrows in a top-right pill with an Hourly / 3 days segmented control to its left. Find space for the city name and test long names. Use Sun alternate A for the graph.
- **Graphs and readings.** Keep gradients, small accent-coloured labels such as “Air temperature 25°” and readings on hover. Keep System cards and the current CPU and GPU titles.
- **Tools.** Use the overview without currency. Try rounded-square screenshot and calculator buttons in a four-tool layout.
- **Timer.** Explore New timer, Timer alternate B and Time since completion. Use separate buttons and let the mouse wheel adjust hours, minutes and seconds independently.
- **Reminders.** Show just “Nothing scheduled” and a top-right + button in the empty state. Use New reminder alternate A for creation. Try asking before a new reminder with text in it is closed and lost.

### Appearance and controls

Implement the selected navigation, tools and timer designs. Give the finished timer a grey X and orange restart button. Decide whether the expiry alert needs a countdown alongside elapsed time. Add middle-click play or pause on the collapsed island without opening the player.

## Phase 4 - Expand weather and calendar

### Weather

- Add hourly and three-day views with daily highs and lows. The forecast from wttr.in comes in steps of three hours. Fade only changed text when units or forecasts change.
- Use the same forecast for moon phase, illumination, moonrise and moonset. Add thunder and frost chances beside the collapsed rain note.
- Show sunrise, sunset and sun position. Extend `src/weather/sun.cpp` for golden hour using roughly −4° and 6°. Handle days without a crossing at high latitudes.
- Consider hourly dew point alongside the calculated Humidity note. Use hourly heat index where available.

### Calendar and privacy

Follow the [calendar and privacy plan](plans/calendar-and-privacy.md) for optional public holiday dots and names on hover or keyboard focus. Verify regional coverage, document the service in both readmes and enforce **Block network access**.

## Phase 5 - Add alerts and device indicators

### Alerts

Follow the [alerts plan](plans/alerts.md) to announce Windows Focus sessions and indicate microphone and camera use. Verify each signal independently in Windhawk before showing app names.

### Device battery

Windows documents Bluetooth LE and classic headset battery reporting. Individual devices and drivers still need testing. Start with Windows device properties, then try direct LE reads and controller reports. XInput supplies four levels only. Keep undocumented headset properties and AirPods component readings experimental.

Follow the [device battery plan](plans/device-battery.md) to validate hardware, add charge to the existing connection alert without delaying it and prevent duplicate low-battery warnings.

## Phase 6 - Extend appearance and settings

### Appearance

Start with [solid light and dark themes](plans/light-mode.md) and check accent contrast. The island currently fades as one solid picture. Prototype [acrylic while dimmed](plans/acrylic-while-dimmed.md) before offering [acrylic while awake](plans/light-mode.md#acrylic) or experimenting with a blurred border.

### Controls

Redesign the full quick toggles and control centre layouts before considering Lock, Sleep and a shortcut to Windows Night light settings.

### Windhawk 2.0

Once stable, add sliders and numeric limits, font and shortcut pickers, and conditional settings such as hiding Weather options when disabled. Evaluate [backward-compatible annotations](https://github.com/ramensoftware/windhawk/wiki/Creating-a-new-mod#settings-compatibility-with-windhawk-173) for earlier adoption.
