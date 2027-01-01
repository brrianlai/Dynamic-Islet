# Performance plan

[Roadmap](../roadmap.md#performance)

**For 0.9.1.**

## How to measure

- Use an optimized build. `--install` builds without optimization, so its numbers don't count.
- Compare on the same PC with the same screen, refresh rate, scale, settings, and power state. Repeat each run a few times to see how much it varies by itself.
- `python build/measure.py --seconds 20` shows processor time, thread switches, and memory of the running island. `python build/build.py --wakes` counts the loop's frames and wakes, on the tests' own desktop.
- Keep counters and timers between `// @testing` markers.
- Change one thing at a time. Keep a change only if it helps by more than the usual variation and makes nothing else worse.

## 1. Idle

At rest, the loop still wakes about 22 times a second to see where the pointer is, since a click-through window isn't told. With the pointer on it, it is about 33. It asks for 33 and 16 ms, and Windows' timer makes them longer, so it can be up to 30 and 60 where that is finer. This goes on all day, so it matters more than the cost of a frame.

`python build/build.py --wakes` gave these on 30 December 2026. On the same PC, runs were about 1 wake a second apart at most.

| | Frames a second | Wakes a second |
| --- | --- | --- |
| Clock | 0 | 22 |
| Clock, open under the pointer | 0 | 33 |
| Paused player, closed or open | 0 | 22 |
| Running timer | 1 | 22 |
| Open menu | 0 | 23 |
| Hidden by hand | 0 | 0 |
| Behind a full-screen app | 0 | 0.2 at most |

1. Record processor time for the same moments as the wakes.
2. Try waiting longer while the pointer is far away or hasn't moved, and mouse input from Windows (raw input) instead of looking. Raw input also wakes the thread for every movement anywhere, so compare both while the mouse is in use.
3. Hovering must feel the same. Compare the time from reaching the pill to the first frame.

## 2. System descriptions

`Describe` runs one to three times per frame while the System tab is drawn, and makes many strings each time. The readings only change once a second.

1. Measure frame time on the overview, on a page, and on the way between them.
2. If it shows, keep the descriptions until the readings, the units, the layout, or the battery change.
3. Check first readings, plugging in, a battery that goes away, and turning back halfway.

## 3. Text lookups

`TextCache::Get` copies the text and the font's name into a key for every label in every frame, also when the layout is already there. Measure it along with System descriptions, since it is part of every number there. If it shows, look up without copying.

## 4. Menus

Sizes are worked out when a menu or submenu opens, not in every frame, but the same rows are measured several times. Measure the time to the first picture with a long device list. If it shows, measure each list once per build.

## Small enough to just do

`MediaExpandBlocked` joins the titles before it looks at whether the list of ignored apps is empty. Look at the list first, when that file is changed anyway.

## Left out

- **Lap history.** Each frame copies and goes through all laps, but 1,000 laps are about 8 KB. Look again if a long list ever stutters.
- **Reminder rows.** There are never more than 50.
- **Small lists**, such as `ChooseActivities` and `PagesShown`. They have fewer than 10 entries.
- **Settings.** Reading them is a short lock and doesn't copy them. Each menu is built from one copy, so it can't mix two versions.
