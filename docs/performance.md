# What the island costs

Measured with `python build/measure.py`, which reads the running mod and lists each thread that used time. 100% is one core.

## Before round 1 (2026-12-21)

20 seconds each, with another app's window maximized. The unnamed column is Windows' own threads in the process, such as its thread pool and the compositor.

| On screen | Draw | Input | Audio | Unnamed | In all | Switches a second | Memory |
|---|---|---|---|---|---|---|---|
| Resting clock | 0.0 | 0.0 | 0.0 | 1.0 | 1.0 | 502 | 92 MB |
| Music, pill closed | 17.5 | 0.0 | 0.2 | 5.7 | 23.1 | 1668 | 92 MB |
| Music, player open | 15.3 | 0.0 | 0.4 | 8.0 | 23.7 | 1629 | 93 MB |
| Paused, player open | 11.3 | 0.0 | 0.0 | 5.1 | 16.4 | 1248 | 92 MB |
| Full-screen app in front | | | | | not measured | | |
| System tab open | 9.1 | 0.0 | 0.0 | 7.3 | 16.4 | 1365 | 93 MB |

## After round 2 (2026-12-21)

Measured the same way. A build was running on the PC during the two music cases, so those may be slightly off.

| On screen | Draw | Input | Audio | Unnamed | In all | Switches a second | Memory |
|---|---|---|---|---|---|---|---|
| Resting clock | 0.0 | 0.0 | 0.0 | 0.1 | 0.1 | 115 | 69 MB |
| Music, pill closed | 12.8 | 0.0 | 0.0 | 5.4 | 18.2 | 1094 | 71 MB |
| Music, player open | 12.5 | 0.0 | 0.1 | 9.3 | 21.9 | 1182 | 76 MB |
| Paused, player open | 0.2 | 0.0 | 0.0 | 0.1 | 0.3 | 172 | 76 MB |
| Full-screen app in front | | | | | not measured | | |
| System tab open | 5.3 | 0.0 | 0.0 | 4.8 | 10.1 | 800 | 84 MB |

## Single parts (2026-12-22)

Timed in a test, without the rest of the mod. The running mod hasn't been measured again since round 2.

| | Before | After |
|---|---|---|
| The lit edge of a word-timed lyric line, each frame | 36 µs | 0.14 µs |
| The bars from one packet of sound | 8.6 µs | 8.8 µs |
