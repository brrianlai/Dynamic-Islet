# Performance plan

[Roadmap](../roadmap.md#performance)

**Done for 0.9.1.** What was measured is below, for when it comes up again.

## How to measure

- Use an optimized build. `--install` builds without optimization, so its numbers don't count.
- Compare on the same PC with the same screen, refresh rate, scale, settings, and power state. Repeat each run a few times to see how much it varies by itself.
- `python build/measure.py --seconds 20` shows processor time, thread switches, and memory of the running island. `python build/build.py --wakes` counts the loop's frames and wakes, on the tests' own desktop.
- Keep counters and timers between `// @testing` markers.
- Change one thing at a time. Keep a change only if it helps by more than the usual variation and makes nothing else worse.

## Idle

A click-through window isn't told where the pointer is, so the loop looks. It used to do that about 22 times a second at rest. Now it waits for as long as a fast hand needs to reach the pill, up to 100 ms (`PointerWaitMs`), so it never notices the pointer much later than before. An open menu and an island that follows the pointer still look as often as they did.

`python build/build.py --wakes`, on 1 January 2027, with the pointer far away:

| | Wakes a second before | After |
| --- | --- | --- |
| Clock | 22 | 9.5 |
| Clock, open under the pointer | 33 | 33 |
| Paused player, closed or open | 22 | 9.5 |
| Running timer | 22 | 9 |
| Open menu | 22 | 22 |
| Hidden, or behind a full-screen app | 0 | 0 |

Raw input from Windows wasn't tried. It would wake the thread for every movement anywhere.

## Measured and left as it is

An optimized build on the tests' desktop, best of five runs. None of these would show.

| | Time | Share |
| --- | --- | --- |
| A frame of the System tab | 470 µs | |
| `Describe`, each time | 6 µs | 1 to 4% of that frame |
| `TextCache::Get` for a layout that is there | 0.3 µs | about 3% of that frame, with 38 labels |
| Opening a menu with four lists of 25 rows | 0.6 ms | once |
| Finding the row under the pointer, of 100 | 3 µs | once for each movement |

The watchers for devices, notifications, and players wait for Windows to say something, so they cost nothing between two events.

## Left out

- **Lap history.** Each frame copies and goes through all laps, but 1,000 laps are about 8 KB. Look again if a long list ever stutters.
- **Reminder rows.** There are never more than 50.
- **Small lists**, such as `ChooseActivities` and `PagesShown`. They have fewer than 10 entries.
- **Settings.** Reading them is a short lock and doesn't copy them. Each menu is built from one copy, so it can't mix two versions.
