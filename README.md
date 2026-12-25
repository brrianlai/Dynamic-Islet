# Dynamic Islet

Dynamic Islet is a [Windhawk](https://windhawk.net) mod that adds a small island to the top or bottom of your Windows screen, with music, lyrics, weather, reminders, timers, and alerts.

![A message, a song with its lyrics, and the weather](docs/images/island.webp)

It's a fork of [Dynamic Island for Windows](https://github.com/devcode90/Dynamic-Island-for-Windows) by Himanshu and contributors (MIT).

## Features

- Hover over the island to expand it, then scroll or swipe to switch tabs
- See the current song, its lyrics, the weather, or a running timer while it's collapsed
- Scroll to change the volume or brightness
- Drag alerts to the edge of the screen to dismiss them
- Right-click a tab, timer, or reminder for more options

## Tabs

There are seven tabs: clock, media, calendar, weather, quick toggles, control centre, and system. The control centre has a timer, a stopwatch, reminders, and shortcuts for screenshots and Calculator.

| | |
| --- | --- |
| ![The player, with its lyrics opening and closing](docs/images/media.webp) | ![Going through the weather pages](docs/images/weather-pages.webp) |
| ![Starting and pausing the timer and the stopwatch](docs/images/control-centre.webp) | ![Going through the system pages](docs/images/system-pages.webp) |

## Customization

You can change the island's position, size, and animation speed, reorder its tabs, choose what it shows while collapsed, and decide when it hides. There are also settings for time and date formats, units, and sounds.

## Alerts

The island shows Windows notifications, reminders, timers, battery changes, new sound outputs, Bluetooth and USB connections, Caps Lock, Do Not Disturb, and airplane mode. You can turn off any of them except reminders and timers.

## Privacy

There's no telemetry. Weather comes from wttr.in and lyrics come from lrclib.net, and you can turn off both.

For the full details, see the [mod's readme](mod/readme.md).

## Install

You'll need [Windhawk](https://windhawk.net) installed first.

<!-- Once the mod is in Windhawk's store, show this part by removing the comment marks around it.

1. In Windhawk, search for **Dynamic Islet**.
2. Open it and choose **Install**.

### Install from this repo

To try a version that isn't in the store yet:

-->

1. In Windhawk, choose **Create a new mod**.
2. Replace everything in the editor with the contents of [`dist/dynamic-islet.wh.cpp`](dist/dynamic-islet.wh.cpp).
3. Choose **Compile mod**, then enable the mod.

To see Windows notifications on the island, go to **Settings > Privacy & security > Notifications** in Windows and turn on **Let apps access your notifications**.

## Tech stack

| Part | Built with |
| --- | --- |
| Language | C++23 with coroutines, compiled with the version of Clang that comes with Windhawk |
| Graphics | Direct2D and DirectWrite on Direct3D 11, displayed through Windows.UI.Composition |
| Windows integration | C++/WinRT, WASAPI for audio, WinHTTP for requests, WMI and DDC/CI for brightness, and WIL for resource handling |
| Build scripts | Python, using only the standard library |
| Tests | Unit, screenshot, click, and frame-count tests, plus libFuzzer for the parsers |

## Development

Windhawk loads each mod from a single source file. To keep the code manageable, it's split across many files here, and a build script combines them.

| Path | Contents |
| --- | --- |
| `mod/` | The mod's metadata, settings, and Windhawk readme |
| `src/` | The source code |
| `build/` | The build scripts, and `manifest.txt`, which sets the order the files are combined in |
| `tests/` | The tests |
| `docs/` | The architecture guide and the images used in the readmes |
| `dist/` | The built mod, ready to download |

You'll need Python and Windhawk installed, since the checks and tests use Windhawk's compiler.

| Command | What it does |
| --- | --- |
| `python build/build.py` | Builds the mod into `dist/` |
| `python build/build.py --check` | Builds the mod and compiles it for x86, x64, and ARM64 |
| `python build/build.py --shots` | Draws the reference screenshots the tests compare with. Run it once before your first change, and again after a change that is meant to show |
| `python build/build.py --test` | Runs the tests |
| `python build/build.py --readmes` | Regenerates the images in the readmes (animations need ffmpeg) |
| `python build/build.py --testing` | Also builds `dist/dynamic-islet-testing.wh.cpp`, a version for testing alerts and animations |

The testing version adds **Test alerts**, **Pretend battery**, and **Animation speed** to the right-click menu. **Pretend battery** simulates a battery charging or draining, which is handy on a desktop PC. **Animation speed** slows everything down to as little as a tenth, so you can look at a transition closely.

If you change the code, rebuild the mod and commit the updated `dist/dynamic-islet.wh.cpp` too. CI fails if it's out of date.

Inside `src/`:

- **Features** each have their own folder: `alerts`, `clock`, `devices`, `lyrics`, `media`, `system`, `tools`, and `weather`.
- **Shared code** is in `core` (state, settings, tasks, and springs), `ui` and `render` (drawing), `island` (the main loop), `window`, `input`, `menus`, `audio`, `platform`, `net`, and `util`.

For how it all fits together, see the [architecture guide](docs/architecture.md).

## Licence

Dynamic Islet is available under the [MIT licence](LICENSE). Icons are from [Fluent UI System Icons](https://github.com/microsoft/fluentui-system-icons) (MIT, Microsoft).
