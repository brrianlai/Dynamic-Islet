# Roadmap

The phases describe implementation order. Prototype work can run alongside the fixes. All plans are in [docs/plans](plans/).

## Phase 1 - Fix current behaviour and verify the release

### Remaining fixes in priority order

1. **Audio output.** Discard a volume or mute request if the default output changes during binding. Test a change after the version is sampled and before the new endpoint is returned.
2. **Keyboard highlight.** Apply the Control Center page fade once. Check brightness halfway through a page change and when reversing it.
3. **Reminder time.** Treat a pasted `00:30` as half past midnight in either clock format. Keep the next-occurrence rule for ambiguous hours.
4. **Notification icons.** If Windows supplies no logo, avoid attaching another app's icon based on its display name alone.

Use the [fixes plan](plans/fixes.md) for reproductions and regression tests, then run the [release checks](#release-verification).

### Release verification

Only outstanding checks are listed. Run desktop checks in Windows and repeat affected cases after changes. Compare layout, motion, hit areas and idle frames with animation effects on and off.

| Check | Exercise | Expected result |
| --- | --- | --- |
| Bluetooth | Connect real headphones with and without automatic selection. Check classic and LE, reconnects, two same-name devices, unrelated switches and Bluetooth alerts off. | One announcement per connection when enabled. Ordinary switches appear immediately. Check container IDs if a repeat remains. |
| Notification identity | Send from different apps with identical names and from unknown senders. Dismiss one banner. | Unrelated notifications remain in Windows, and each banner has its own app's icon. |
| Full-screen shortcut | Over a full-screen browser, reveal with Ctrl+Alt+D, expand and collapse with Ctrl+Alt+I twice, then repeat after focus changes. | The revealed island stays visible after collapse. |
| Subscriptions | Toggle Do Not Disturb, receive and dismiss notifications, disable and re-enable the mod, then repeat. | Prompt updates, no duplicates or callbacks after shutdown. |
| Audio reconnection | Disconnect and reconnect the default output during adjustment. Also switch between two connected outputs. | Volume and mute recover and affect only the current output. |
| Battery roll | Plug and unplug on the Battery page, interrupt a transition and repeat with motion off. | Old status and icon roll down, new ones rise. Remaining time aligns. With motion off, text fades in place. |
| Mode priority | Trigger Caps Lock, Num Lock or an output change, then toggle Do Not Disturb or airplane mode. | The mode alert replaces the earlier alert immediately and the earlier alert stays gone. |
| Interaction parity | Compare with 0.9.0: expand, dismiss, move across monitors, and leave idle. | Placement, timing, click areas, and idle frame counts match 0.9.0, apart from the changes in the changelog. |

## Phase 2 - Simplify ownership and measure performance

### Architecture

[Architecture plan](plans/architecture.md) · [Current architecture](architecture.md)

Separate visibility and suppression, input handling and scheduling in the island loop. Give audio subscriptions, menus and render caches explicit owners. Keep app data in the reducer and interaction state on the window thread. Compare frames and pictures after each extraction.

### Performance

[Performance plan](plans/performance.md)

*Put on hold for now.*

Capture baselines before refactoring. Measure idle, playback, lyrics, menus, System and long sessions. Reuse System descriptions, evaluate bounded collections and share settings snapshots where measurements justify the change.

### Code conventions

[Code conventions plan](plans/code-conventions.md)

Use tabs, explicit state changes, descriptive names, distinct types for easily confused values and RAII for resource lifetimes. Preserve the manifest and single-file build. Apply conventions as code changes and extend boundary checks.

### Test coverage

Find redundant or unnecessary tests. Map each candidate to the failure it detects, check what other coverage would remain and document whether to keep, merge or remove it. Preserve distinct event orders, platform checks and regression cases. See the [review procedure](plans/code-conventions.md#review-the-test-suite).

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
