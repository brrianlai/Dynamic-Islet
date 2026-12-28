# Architecture plan

[Roadmap](../roadmap.md#architecture) · [Current design](../architecture.md) · [Performance baselines](performance.md)

## Protect existing behaviour

Keep the single-file build, reducer and feature boundaries intact. Start with a map of one pass through `src/island/loop.cpp`. Record when messages are drained, state and settings are sampled, activities are chosen, input is resolved, the frame is drawn and the next wake is scheduled. Identify which steps can change a later decision in the same pass.

Before extracting anything, capture idle frame counts, representative pictures and input sequences. Use a fixed clock where possible. Separate behaviour fixes from structural changes so a regression has a small search area.

## Extract one responsibility at a time

| Order | Owner | Inputs and outputs | Regression cases |
| --- | --- | --- | --- |
| 1 | Visibility | Read display, idle, parking, manual hide, full-screen override and alert state. Return visibility, suppression reason and required transition. | Display off and on, manual reveal then collapse, full-screen alert, automatic Do Not Disturb change. |
| 2 | Interaction | Resolve pointer, keyboard, menu and shortcut opening reasons on the window thread. Emit explicit changes to focus and expansion. | Focus moves to another app, owned menu opens, pointer enters just before a click, another reason still holds expansion. |
| 3 | Scheduling | Combine dirty state, animation progress, pending events and deadlines. Return whether to draw and when to wake. Keep the Windows wait in the loop. | Idle clock, paused player, active animation, interrupted transition, shutdown while waiting. |

1. Write decision tables from existing branches, including precedence when conditions coincide. Cover transitions into and out of each state.
2. Extract decisions behind small functions. Keep the loop responsible for ordering and applying effects. Remove the old branch in the same change.
3. Preserve the displayed activity snapshot in `g_onIsland` for clicks, cursor and menus. Check why full-screen selection can be recomputed before consolidating calls.
4. Run the relevant tests and compare pictures, frame counts and wake timing after each extraction. Resolve any unexplained difference before proceeding.

## Clarify lifetime and thread ownership

- **App data.** Keep `Reducer::Apply` as the sole writer of `AppState`. Workers post events and read immutable snapshots. Keep Windows calls in effects or platform code. Keep `g_store` and feature interaction state on the window thread.
- **Audio.** Inventory endpoint interfaces, registration tokens, queued commands and shutdown order. Give a binding one owner. Mark the previous binding stale on default change, detach listeners and reject late callbacks. Test partial setup, rebind, disable and re-enable.
- **Menus.** Own the displayed target and settings snapshot for the menu lifetime. Validate the target before dispatch. Automate a settings reload while each Show pages submenu is open. Check closure, selection and focus restoration.
- **Rendering.** Scope cached resources to the renderer or target that created them. List invalidation triggers for scale, settings, layout and target recreation. Release obsolete resources and retain outgoing data only while a transition needs it.

## Completion

Run `python build/build.py --test loop island clicks menu` and relevant state, task and exit tests. Verify the build with `python build/build.py --check`. Compare the baseline scenarios, including animations off. Update `build/manifest.txt` when files move and [the architecture guide](../architecture.md) when ownership changes. Add checks for new boundaries to the existing build checks.
