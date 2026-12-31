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

`isFullscreen` is true for an app that covers the screen while auto-hide is on, and for any app on the hidden list. Code that reads it can't tell which one it is.

- Keep three facts: an app covers the screen, the app in front is on the hidden list, and auto-hide is on.
- Decide once whether the island may show, from those facts, the reveal, the pin, the display, and hiding by hand. `DecideShowing` in `src/island/visibility.cpp` is the place to extend.
- Move every other combination over to it: `BehindFullScreen`, `OpenOrCloseWithKeys`, `HideOrShow`, `TakeInput`, `TellIfBlocked`, and `WindowsOwn` in `src/alerts/module.cpp`. Some ask a different question, such as whether updates can wait. Give those a name of their own.
- `IsWindowFullscreen` allows a pixel less for an app that was already full screen. It goes by `suppressionWindow`, which a hidden app sets too, so tie it to an app that really covered the screen.
- **Check.** Each combination of the three facts, with the island revealed, pinned, and neither. Also a borderless app on the hidden list, a full-screen app with auto-hide off, and Do Not Disturb turned on by Windows.

## 2. Clicks and the frame on the screen

`ChooseScene` writes what the pills are before drawing. `EndPicture` publishes the click areas before `Present`, which then publishes the split and the pill's place. When a draw or `Present` fails, these belong to different frames. That is rare, so this stays a small change.

- Publish the click areas, pills, split, and place together, after `Present` succeeds. The loop keeps what it is about to draw in its own `Scene`.
- Correct the comment in `src/render/canvas_hits.cpp`, which already says that this happens.
- Clear them when the island's window is hidden.
- **Check.** A failed `EndDraw` and a failed `Present` while the pill changes. A click still means what is on the screen, and the next good frame changes everything at once.

## 3. The tool under the pointer

Left clicks, hovering, and the right-click menu each work out the tool in their own way. The menu goes by the height of the pill to tell whether the island is open.

- Write one function that says which tool or alert is at a point, from what was published in step 2. Use it for all three, and for the menu's idle tools.
- **Check.** Right-click and click while the island opens, closes, and changes size, and on the small pill beside the music.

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
