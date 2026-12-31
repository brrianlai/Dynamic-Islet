# Architecture plan

[Roadmap](../roadmap.md#architecture) · [Current design](../architecture.md) · [Performance plan](performance.md)

The [bugs](fixes.md#found-while-planning-phase-2) come first. The steps below only move and join code, so nothing should look or behave differently. Anything that should gets its own commit.

## Before changing the loop

`python build/build.py --wakes` counts how often the loop wakes and draws while nothing happens. Compare both with these after each step, along with the pictures. These are from 30 December 2026. On the same PC, runs were about 1 wake a second apart at most.

| | Frames a second | Wakes a second |
| --- | --- | --- |
| Clock | 0 | 22 |
| Clock, open under the pointer | 0 | 33 |
| Paused player, closed or open | 0 | 22 |
| Running timer | 1 | 22 |
| Open menu | 0 | 23 |
| Hidden by hand | 0 | 0 |
| Behind a full-screen app | 0 | 0.2 at most |

## 1. Full screen

Done. `FrontFacts` and `DecideShowing` in `src/island/visibility.cpp` have the facts and the answer ([current design](../architecture.md#doing-nothing)).

## 2. Clicks and the frame on the screen

Done. `Renderer::PublishFrame` publishes the click areas, pills, split, and place together, and `ForgetFrame` clears them ([current design](../architecture.md#one-state)).

## 3. The tool under the pointer

Done. `ToolAt` in `src/tools/tool_at.cpp` answers for clicks, hovering, and the menu ([current design](../architecture.md#where-to-make-changes)).

## 4. Ownership

- **Audio.** `src/audio/output_device.cpp` keeps the interface and its callback in separate globals, and doesn't look at whether registering worked. Let one object own the interface, the callback, and the registration, and try again if registering fails.
- **Menus.** Building a menu reads the settings many times. Read them once per build and pass them along, so a menu can't mix two versions. Actions still read the newest settings when they run.
- **Check.** Switch outputs, and disable and enable one. Reload the settings while a submenu is open.

## Left out

- **Hover, expansion, and pacing.** `DecideExpansion` and `DecidePace` are already separate and have no Windows calls. Look at the loop again after step 3, and only take more out if something is still hard to follow.
- **Shutdown.** Queues already register before their first item, reject late work, and release what was canceled outside the lock, with tests.
- **Text rows.** Labels are already recognized by their words and font, with row keys where words repeat.

## When it is done

- `python build/build.py --test` passes, and `--shots` lists no differences.
- Frames and wakes are the same as before, or the difference is explained.
- [Current design](../architecture.md) describes what changed.
