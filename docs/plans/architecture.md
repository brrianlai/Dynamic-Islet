# Architecture plan

[Roadmap](../roadmap.md#architecture) · [Current design](../architecture.md) · [Performance baselines](performance.md)

## Protect existing behaviour

Keep the single-file build, reducer and feature boundaries intact. Capture idle frame counts, representative pictures and input sequences before extraction. Use a fixed clock where possible. Keep behavioural fixes in separate commits. The [performance experiments](performance.md) remain on hold.

Trace one pass through `src/island/loop.cpp`. Record which decisions see the original snapshot and which see changes made during the pass.

1. `Run` drains messages, applies events, samples the change counter, settings, state and time, then checks hidden and resting paths. Trace early returns as well as active frames.
2. `Pass` polls timers and the environment. `Decide` chooses activities, resolves hover, keyboard and expansion, then sizes the scene. Preserve the second activity selection when a fresh foreground check discovers a full-screen app.
3. Trace spring updates, alert holds, input routing and drawing. Record changes arriving after the initial sample so the next pass still sees them.
4. After drawing, trace the menu frame, parking decision, deadlines and wait. Include the render failure retry delay.

## Keep input tied to the presented frame

`ChooseScene` writes the activity kinds, item and dismissal target to `g_onIsland` before drawing. `EndPicture` publishes hits after `EndDraw`. Only a successful `Present` updates the split and pill rectangle. A skipped draw or failed presentation can therefore leave input using parts of different frames.

- Classify readers by purpose. Use the candidate scene for same-pass layout and expansion. Route clicks, cursor, menu actions and dismissal through the last successfully presented activity and its matching hit regions, split and bounds.
- Stage these values together and publish them on the window thread after successful presentation. If there is no valid visible frame, clear stale targets. Check window movement and target recreation before reusing old geometry.
- Test A visible, B selected, then a skipped draw, failed `EndDraw` or failed `Present1`. Input must never activate B early. Verify the next successful frame switches every target together, including when the side pill appears or disappears. Keep any correction separate from loop extraction.

## Extract one responsibility at a time

| Order | Change | Regression cases |
| --- | --- | --- |
| 1. Visibility | Extend `DecideShowing`, `AwayAfterWake` and `AwayAfterShrink` in `src/island/visibility.cpp`. Keep display checks, window operations and transition effects in the loop. | Display off and on, idle and manual hide together, held alert during shrink, full-screen reveal then collapse, automatic Do Not Disturb. |
| 2. Interaction | Write a precedence table for hover, click, shortcut, keyboard, pin, menu ownership, hold-closed and full-screen override. Track focus, expansion and visibility separately. | Transfer focus to an owned menu and then another app. Release one of two expansion reasons. Reveal, expand and collapse over a full-screen app without losing the reveal. |
| 3. Scheduling | Keep both `DecidePace` evaluations. The first decides whether to draw. The second uses animation requests and deadlines updated by drawing and the menu. Keep Windows waits in the loop. | Idle clock, paused player, interrupted animation, newly scheduled tick, failed draw, shutdown while waiting. |

For each extraction, cover entry and exit in the decision table. Replace the old branch in the same commit. Compare pictures, input targets, frame counts and wake timing against the baseline before continuing.

## Clarify lifetime and thread ownership

- **App data.** Keep state changes in reducers. Workers retain immutable snapshots from `CurrentState()`. A window-thread reference from `StateStore::OnWindowThread()` lasts only until the next event. Identify shared `Watched` fields separately from window-only interaction state.
- **Audio.** Keep endpoint IDs tied to versions in `DefaultOutput`. Give each binding ownership of its interface, callback and registration. Reject late volume reports from a retired binding. Test A to B to C before B binds, delayed notifications, missing IDs, same-device retry and partial setup.
- **Shutdown.** Preserve drain registration before accepting the first item. Cancel pending work and release captures outside queue locks before signalling idle. Verify reentrant destructors, late posts, restart, partial initialization and bounded shutdown. Join workers before closing borrowed handles.
- **Menus.** Retain the original target while open. Take one settings snapshot per build or refresh so accepted changes can update check marks. Revalidate the target before dispatch. Reload settings while each Show pages submenu is open and check selection, closure and focus restoration.
- **Rendering.** Keep GPU surfaces with their creating renderer. Document invalidation on scale, settings, layout and device changes. Keep row identity independent of layout addresses and visible order. Test row removal, insertion, reordering and interrupted pill swaps. Release outgoing data when its transition ends.

## Completion

- Run `python build/build.py --test island menu state_store tasks exit text_motion`. Check alert frames at 100%, 125% and 150% effective scale and compare resting pixels.
- On a desktop run `python build/build.py --test loop clicks motion shots` against the baseline. Exercise motion on and off. Record skipped tests and any unexplained differences.
- Update `build/manifest.txt` when files move and the [architecture guide](../architecture.md) when ownership changes. Add positive and negative cases for enforceable build rules. Run `python build/build.py --check` and `python build/build.py --verify`.
