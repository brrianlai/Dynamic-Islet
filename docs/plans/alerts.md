# Focus and device-use alerts

[Roadmap](../roadmap.md#alerts) · Phase 5 · [Device battery](device-battery.md)

A Focus session starts or ends once. A microphone or camera can stay active through many other alerts. Give Focus a short announcement and give each device a live indicator that reflects its current state. Keep battery readings on the separate device battery plan.

## 1. Verify the signals in Windhawk

Start with a local diagnostic build. For each source, record the Windows build, SDK, host architecture, whether activation and subscriptions work, and the sequence of state changes. Compare against Windows and a known test app. Use anonymous test labels. Do not record paths, titles, media or a history of app use. These are API candidates until tested in the host.

| Source | How to observe it | What the signal means |
| --- | --- | --- |
| Windows Focus | Check for [FocusSessionManager](https://learn.microsoft.com/en-us/uwp/api/windows.ui.shell.focussessionmanager) and `IsSupported` at runtime. Use `GetDefault`, subscribe to `IsFocusActiveChanged` and read `IsFocusActive`. | The session is active. Do Not Disturb can change independently. Never start or stop Focus. Check SDK availability on every build target and skip the feature on unsupported systems. |
| Microphone | On an MTA worker, enumerate active capture endpoints, including non-default devices. For each, [register for session creation](https://learn.microsoft.com/en-us/windows/win32/api/audiopolicy/nf-audiopolicy-iaudiosessionmanager2-registersessionnotification), enumerate sessions, call `GetCount`, subscribe to state changes and reconcile the initial snapshot. | [An active session](https://learn.microsoft.com/en-us/windows/win32/api/audiosessiontypes/ne-audiosessiontypes-audiosessionstate) has a running stream. Mute and silence do not prove it stopped. Exclude render loopback and unclassified inputs from microphone claims. |
| Camera | Use Media Foundation's [sensor activity monitor](https://learn.microsoft.com/en-us/windows/win32/api/mfidl/nn-mfidl-imfsensoractivitymonitor) and its report callback. Match camera devices by symbolic link. Inspect [per-process streaming state and PID](https://learn.microsoft.com/en-us/windows/win32/api/mfidl/nn-mfidl-imfsensorprocessactivity). | Count streaming clients only. Verify built-in, USB, shared and virtual cameras separately. Check whether already-running streams are reported at startup. Treat missing coverage as unknown. |

Do not open a capture stream, request sensor permissions, read audio samples or acquire frames. Check that enabling the feature alone never activates a camera LED or the Windows recording indicator. If a source fails, leave just that feature unavailable.

## 2. Identify the app conservatively

- Track a microphone session by endpoint and session instance. Track camera use by device and reported client. Merge duplicate reports and keep the indicator until the last relevant client stops.
- For audio, check the exact result of [GetProcessId](https://learn.microsoft.com/en-us/windows/win32/api/audiopolicy/nf-audiopolicy-iaudiosessioncontrol2-getprocessid). `AUDCLNT_S_NO_SINGLE_PROCESS` is a success code with an ambiguous owner. Never attribute the session solely to the returned PID in that case.
- Resolve a verified process to a local app label off the UI thread. Recheck the client lifetime before publishing it. A broker, inaccessible process or reused PID gets a generic label. A browser name is sufficient. Never infer the site or tab.
- Show one verified name or a count for several known apps. If identity is uncertain, show only “Microphone in use” or “Camera in use”. Never imply that an absent indicator proves privacy.

## 3. Integrate with the island

1. Prototype at actual size with simulated events. Compare two small glyphs with a combined badge that expands on hover or keyboard focus. Try both devices together, long names, music, an active timer, a notification and reduced motion. Choose the layout before changing rendering.
2. Propose separate opt-in settings for Focus, microphone and camera in `mod/settings.yaml`. Keep app names hidden until requested. Stop disabled watchers, clear their state and avoid exposing names over a full-screen app or lock screen.
3. Use the event pattern in `src/alerts/do_not_disturb.cpp`. Replace the DND-or-airplane branch in `ShowMode` with explicit settings and labels for each supported mode. Keep Focus observation independent of DND banner suppression. Seed Focus silently, ignore duplicate readings and post transitions through `src/alerts/events.cpp`. Extend mode handling in `state.cpp`, `module.cpp` and `view.cpp` explicitly. The current two-way DND/airplane label selection cannot represent Focus.
4. For a Focus change accompanied by DND, prefer one Focus announcement when both transitions are confirmed together. Preserve the underlying DND notification policy and independent manual DND alerts. Test both callback orders. Define what counts as a confirmed pair in fixtures before combining events. Timing alone cannot establish that Focus caused a manual DND change. When attribution is ambiguous, preserve both independent transitions. Respect alert pause and full-screen suppression without replaying missed events.
5. Store device activity separately from the expiring status alert. Post typed changes to the reducer. Expose a read-only snapshot to the renderer. Other alerts may cover a badge. Restore it only if still active, without waking a hidden island or scheduling continuous frames.
6. On resume or device changes, reconcile subscriptions and reseed. Reject late events from retired watchers. Revoke callbacks, stop monitors and release resources on their owning workers before unload. Document local-only processing in both readmes.

## Handle watcher changes

Give each subscription a generation. Subscribe before reading the baseline where the source allows it. Reconcile callbacks received during enumeration before publishing the first snapshot. Mark the source unknown when observation fails and discard unverified app names. Reseed silently after recovery. Keep activity independent of name resolution.

| Event order | Expected result |
| --- | --- |
| A stream ends before its app lookup returns | Discard the name and keep the indicator off unless another stream remains. |
| An old endpoint reports a stop after reconnect | Only the current subscription can remove the new stream. |
| App names are hidden during a lookup | Clear visible names immediately and reject the late label. |
| An alert covers the indicator and the last stream stops | The indicator stays gone when the alert leaves. |

## Release checks

- Start and end Focus manually and by timeout. Repeat with DND already on, automatic DND disabled and a session already active at launch. Expect one announcement per observed transition and no false Focus alert.
- Start a call on a non-default mic, mute, share the camera with another app, close one client, then unplug the device. Compare every transition against actual streams. Test device switch, virtual inputs, protected clients and app crashes.
- Disable and re-enable each watcher during use. Test sleep, lock, user switch and unload. No stale names, doubled subscriptions or phantom activity should remain.
- Add reducer fixtures for duplicate, reordered and late events, clicks and motion tests for covered indicators, and loop checks for idle frames. Record live coverage per source before enabling it. Keep unsupported sources off.
