# Device battery plan

[Roadmap](../roadmap.md#device-battery) · Phase 5

Show charge in the existing connection alert when a device supplies it. Warn once when the charge becomes low. Keep the computer's own battery and power alerts separate.

## What is confirmed

These findings establish API capabilities. No hardware has been verified in Dynamic Islet yet.

| Source | What it provides | Limit |
| --- | --- | --- |
| [System.Devices.BatteryLife](https://learn.microsoft.com/en-us/windows/win32/properties/props-system-devices-batterylife) | Windows defines a byte percentage, property `{49CD1F76-5626-4B17-A4E8-18B4AA1A2213} 10`. | A particular device node or association endpoint may omit it. Check availability and freshness independently. |
| [Bluetooth LE Battery Service](https://www.bluetooth.com/specifications/specs/battery-service/) | Battery Level gives a percentage. A device may expose multiple batteries. | Resolution varies. Only label components when the device identifies them. |
| [Classic Bluetooth audio](https://learn.microsoft.com/en-us/windows-hardware/design/accessory-guidelines/bluetooth-accessory-guidelines-battery-profiles-services) | Hands-Free Profile indicators can report battery level to Windows. Dual-mode devices may also expose LE readings. | The headset reporting to Windows does not guarantee a readable public property for the mod. |
| [Gamepad.TryGetBatteryReport](https://learn.microsoft.com/en-us/uwp/api/windows.gaming.input.gamepad.trygetbatteryreport) | [BatteryReport](https://learn.microsoft.com/en-us/uwp/api/windows.devices.power.batteryreport) can supply capacity and status. | Calculate a percentage only with valid remaining and full-charge capacities. Hardware precision varies. |
| [XInput](https://learn.microsoft.com/en-us/windows/win32/api/xinput/ns-xinput-xinput_battery_information) | Empty, low, medium or full for a known wireless battery type. | Skip wired, disconnected and unknown types. Never convert a level to a guessed percentage. |

### Experimental sources

- A [community implementation](https://github.com/dvalfrid/rigstats/blob/main/docs/control-architecture.md) reads `{104EA319-6EE2-4701-BD47-8DDBF425BBE5} 2` from Bluetooth device nodes. This is a different key from the documented property above. Compare it with Windows Settings on classic headsets in a diagnostic build. Keep it out of the default path until validated.
- [AirPods utilities](https://github.com/hammad20120/PodBattery) interpret nearby BLE advertisements for left, right and case readings. Treat these as model-specific and possibly coarse. Defer advertisement scanning for AirPods and Beats until a reading can be tied reliably to the connected pair. Proximity and display name are insufficient. An ordinary verified Windows reading can still be shown.

## 1. Establish what the host can read

1. Add an opt-in diagnostic to the paired-device watchers in `src/alerts/bluetooth.cpp`. Sample the documented property at enumeration, connection and property change. Handle battery-only updates even when `IsConnected` is absent. Compare association endpoints and corresponding device nodes by container ID.
2. Record Windows build, device model, transport, source, value, update timing and the corresponding Settings reading. Use session-local IDs in traces. Check whether a cached value survives disconnection or changes after charging. A matching initial reading alone cannot prove freshness.
3. Where the public property is missing, test the [Windows GATT client](https://learn.microsoft.com/en-us/windows/apps/develop/devices-sensors/gatt-client) from the actual Windhawk host. Check access, supported operations and read status for Battery Service `0x180F` and Battery Level `0x2A19`. Stop on access denial. Avoid prompting, pairing or reconnecting devices in the background.
4. Test controllers separately. Prefer a valid gamepad report. Compute `100 × remaining / full` only for positive full capacity and remaining in range. If only XInput is viable, track slot lifetimes and use level labels. Avoid combining controller sources without a reliable mapping.

## 2. Establish connection identity before adding charge

`BluetoothWatch::Changed` currently returns when a property update omits the connection flag. It also suppresses equal names for five seconds. `Apply(OutputChanged)` can discard an active output with the same name before checking its device. Resolve those cases in separate identity tests before attaching battery readings.

1. Apply container, battery and connection deltas independently. A missing connection flag means unchanged. A battery-only update must never raise a connection alert.
2. Track classic and LE endpoints separately under a verified container. Disconnecting one transport must not retire the other. When no verified mapping exists, keep readings separate and omit ambiguous charge information.
3. Simulate both callback orders for a connection and automatic output switch. Repeat with two identically named devices, a missing container, a quick reconnect and a late reading from the previous connection.

### Attach the reading

- Keep watcher and device handles in the platform code. Post a typed reading with device identity, connection generation, source, observation time and either a percentage or a level. Treat missing and invalid data as unknown. Preserve a valid 0%.
- Use a verified container ID to reconcile classic, LE and output events. Fall back to an endpoint-local identity when unavailable. Never merge two same-name devices. Ignore late results after disconnect, reconnect, disable or shutdown.
- Let `src/alerts/events.cpp` attach a fresh reading to the matching visible connection. Show the connection immediately. If the result arrives late, update in place without restarting the timeout or reviving a dismissed banner. Preserve the existing automatic-output suppression and manual switching behaviour.
- Listen for changes only while needed. Prefer property updates or supported GATT notifications. For read-only devices, measure a bounded refresh interval while connected before enabling ongoing warnings. Release subscriptions and pending work on disconnect or unload. Never poll from the render loop.

## 3. Warn once per low-charge episode

Proposed starting values for evaluation are 20% to warn and above 25% to rearm. For coarse levels, warn on low or empty and rearm on medium or full. Keep the latch per verified device across transport changes. Use a separate generation for each connection so stale readings cannot affect the latch. Unknown samples, charging alone and repeated low reports do not rearm it. Suppress warnings while known to be charging.

If the first reading is low, fold the warning into the connection alert. Seed already-connected devices silently at startup. Test the sequence 21%, 20%, unknown, 19%, 25%, 26%, 20%. With charging off, only the first and last 20% readings should warn. Respect alert pause and device settings. [Windows 11 24H2 supports accessory-initiated BAS 1.1 warnings](https://learn.microsoft.com/en-us/windows-hardware/design/accessory-guidelines/bluetooth-accessory-guidelines-battery-profiles-services). Check for competing Windows notifications and prefer one warning source for affected devices.

## 4. Verification and release

| Test | Required outcome |
| --- | --- |
| Reducer and watcher fixtures | Cover missing, 0, 100, invalid bytes, zero capacity, coarse levels, threshold jitter, charging, stale callbacks and battery-only updates. |
| BLE mouse or keyboard | Compare two readings at different charges. No forced reconnection or extra idle frames. |
| Classic and dual-mode headphones | One connection alert, including when the output switches automatically. A manual switch remains immediate. |
| Wireless and wired controllers | Check missing reports, two controllers, slot reuse and cable changes. No invented precision. |
| Two same-name devices, sleep, reload and shutdown | No crossed readings, duplicate alerts, lingering callbacks or growth in active subscriptions. |

Record results by model, Windows build and source. Enable each path only for behaviour demonstrated in the host. If a source is unreliable, retain the ordinary connection alert without a charge reading.
