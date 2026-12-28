# Roadmap

The phases describe implementation order. Prototype work can run alongside the fixes. The four detailed plans are local links into the ignored `prototypes/` folder and are only available in the working copy that contains them.

## Phase 1 - Fix current behaviour and verify the release

### Opus to-do

1. Review the [release checks](#release-verification) and [test coverage](#test-coverage). Automate settings reload first. Consider a developer menu command that queues a notification five seconds later and can be triggered repeatedly to test stacking.
2. Build the [interactive prototypes](#prototypes) from the local `prototypes/islet-concepts.html` and review them before changing the live UI.

### Fixes

[Local fixes plan](../prototypes/fixes.md)

- Group notifications only by reliable app identity. Dismissing one banner must leave other apps' notifications intact.
- Trace Bluetooth and default-output events on real headphones. Announce a connection once and report ordinary output switches immediately.
- Prevent queued volume and mute writes from reaching the previous default output, even when it remains connected.
- Make the keyboard highlight shrink with the island through interrupted transitions.
- Offer appropriate right-click actions on timers, stopwatches and reminders, including snooze and dismiss where applicable.

### Test coverage

Find redundant or unnecessary tests. Map each candidate to the failure it detects, check what other coverage would remain and document whether to keep, merge or remove it. Preserve distinct event orders, platform checks and regression cases. See the [local review procedure](../prototypes/code-conventions.md#review-the-test-suite).

### Release verification

Only outstanding checks are listed. Run desktop checks in Windows and repeat affected cases after changes. Compare layout, motion, hit areas and idle frames with animation effects on and off.

| Check | Exercise | Expected result |
| --- | --- | --- |
| Settings reload (manual check blocked) | Automate a Windhawk settings change with Weather or System's Show pages submenu open. Focusing Windhawk manually closes it. | No crash, damaged menu or unintended page change. |
| Bluetooth (known issue) | Connect headphones with and without automatic selection. Switch away and back, disable Bluetooth alerts and try unrelated outputs. | One connection announcement. Ordinary switches appear immediately. |
| Notification identity | Send from different apps with identical names and from unknown senders. Dismiss one banner. | Unrelated notifications remain in Windows. |
| Covered notification | Cover a notification with a low-battery or low-power warning and dismiss the warning by right-clicking. | The original notification remains in Windows. |
| Stale menu | Leave a notification menu open until the banner changes. Choose Dismiss alert. Repeat with the same app. | The replacement survives. |
| Subscriptions | Toggle Do Not Disturb, receive and dismiss notifications, disable and re-enable the mod, then repeat. | Prompt updates, no duplicates or callbacks after shutdown. |
| Audio reconnection | Disconnect and reconnect the default output during adjustment. Also switch between two connected outputs. | Volume and mute recover and affect only the current output. |
| Battery roll | Plug and unplug on the Battery page, interrupt a transition and repeat with motion off. | Old status and icon roll down, new ones rise. Remaining time aligns. With motion off, text fades in place. |
| Mode priority | Trigger Caps Lock, Num Lock or an output change, then toggle Do Not Disturb or airplane mode. | The mode alert replaces the earlier alert immediately and the earlier alert stays gone. |
| Interaction parity | Expand, dismiss, move across monitors and leave idle. | Placement, timing, click areas and idle frame counts match the baseline. |

## Phase 2 - Simplify ownership and measure performance

### Architecture

[Local architecture plan](../prototypes/architecture.md) · [Current architecture](architecture.md)

Separate visibility and suppression, input handling and scheduling in the island loop. Give audio subscriptions, menus and render caches explicit owners. Keep app data in the reducer and interaction state on the window thread. Compare frames and pictures after each extraction.

### Performance

[Local performance plan](../prototypes/performance.md)

Capture baselines before refactoring. Measure idle, playback, lyrics, menus, System and long sessions. Reuse System descriptions, evaluate bounded collections and share settings snapshots where measurements justify the change.

### Code conventions

[Local code conventions plan](../prototypes/code-conventions.md)

Use tabs, explicit state changes, descriptive names, distinct types for easily confused values and RAII for resource lifetimes. Preserve the manifest and single-file build. Apply conventions as code changes and extend boundary checks.

## Phase 3 - Prototype navigation and redesign tools

### Prototypes

Use the existing concept variants as a starting point. Review the following interactions at island size.

- **Navigation.** Turn the Weather and System headings into pill buttons with a dropdown icon. Try a context menu with a leading icon per page. Highlight the back button and title together on hover.
- **Weather.** Put both arrows in a top-right pill with an Hourly / 3 days segmented control to its left. Find space for the city name and test long names. Use Sun alternate A for the graph.
- **Graphs and readings.** Keep gradients, small accent-coloured labels such as “Air temperature 25°” and readings on hover. Keep System cards and the current CPU and GPU titles.
- **Tools.** Use the overview without currency. Try rounded-square screenshot and calculator buttons in a four-tool layout.
- **Timer.** Explore New timer, Timer alternate B and Time since completion. Use separate buttons and let the mouse wheel adjust hours, minutes and seconds independently.
- **Reminders.** Show just “Nothing scheduled” and a top-right + button in the empty state. Use New reminder alternate A for creation.

### Appearance and controls

Implement the selected navigation, tools and timer designs. Give the finished timer a grey X and orange restart button. Decide whether the expiry alert needs a countdown alongside elapsed time. Add middle-click play or pause on the collapsed island without opening the player.

## Phase 4 - Expand weather and calendar

### Weather

- Add hourly and three-day views with daily highs and lows. Fade only changed text when units or forecasts change.
- Use the existing wttr.in forecast for moon phase, illumination, moonrise and moonset. Add thunder and frost chances beside the collapsed rain note.
- Show sunrise, sunset and sun position. Extend `src/weather/sun.cpp` for golden hour using roughly −4° and 6°. Handle days without a crossing at high latitudes.
- Consider hourly dew point alongside the calculated Humidity note. Use hourly heat index where available.

### Calendar and privacy

Show public holidays with a coloured dot and a name on hover using [Nager.Date](https://date.nager.at). Document each new service in both readmes' privacy tables and respect **Block network access**.

## Phase 5 - Add alerts and device indicators

### Alerts

Announce focus session start and end. Show a microphone or camera indicator with the app using it. For supported Bluetooth devices and controllers, show charge on connection and warn when low. Omit unavailable readings.

### Device battery research

Validate these candidates on real hardware before committing to support.

- Bluetooth LE [Battery Service](https://learn.microsoft.com/en-us/uwp/api/windows.devices.bluetooth.genericattributeprofile.gattserviceuuids.battery) for percentages.
- Controller [TryGetBatteryReport](https://learn.microsoft.com/en-us/uwp/api/windows.gaming.input.gamepad.trygetbatteryreport) or [XInput](https://learn.microsoft.com/en-us/windows/win32/api/xinput/nf-xinput-xinputgetbatteryinformation) for four levels.
- [System.Devices.BatteryLife](https://learn.microsoft.com/en-us/windows/win32/properties/props-system-devices-batterylife) may be [empty for classic audio](https://github.com/Favisya/battery-tray). Investigate the [undocumented headset property](https://github.com/fredle/battery-tray) `{104EA319-6EE2-4701-BD47-8DDBF425BBE5} 2` separately.
- [AirPods and Beats advertisements](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor/pull/130) may provide left, right and case readings in roughly 10% steps. Require reliable pairing identification. Signal strength alone can select a stranger's device.

## Phase 6 - Extend appearance and settings

### Appearance

Follow the [light mode and acrylic plan](plans/light-mode.md) for both themes and the [dimmed acrylic plan](plans/acrylic-while-dimmed.md). After [acrylic](plans/light-mode.md#acrylic), experiment with a faint blurred border.

### Controls

Redesign the full quick toggles and control centre layouts before considering Lock, Sleep and a shortcut to Windows Night light settings.

### Windhawk 2.0

Once stable, add sliders and numeric limits, font and shortcut pickers, and conditional settings such as hiding Weather options when disabled. Evaluate [backward-compatible annotations](https://github.com/ramensoftware/windhawk/wiki/Creating-a-new-mod#settings-compatibility-with-windhawk-173) for earlier adoption.
