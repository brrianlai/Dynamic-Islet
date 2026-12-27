# Plan: light mode and acrylic

## The colors

A starting point, to be settled in a prototype.

| | Dark | Light |
|---|---|---|
| Island, solid | black | white or near white |
| Island, acrylic | dark acrylic | light acrylic |
| Text, icons, and fills (`IslandUI::White`) | white at some strength | black at some strength |
| Color on orange or yellow (`Black`, `Ink::kOnTint`) | black | stays black |
| The system hues | as now | darker yellow, cyan, green, and orange, which are weak on white |
| Shadow | black at 34% | lighter, perhaps with a hairline edge |

- The strengths in `Fill`, `Ink`, and `Tint` (`src/ui/tokens.cpp`), and the bare numbers in the views, need retuning, since the same strength reads differently in black on white.

## Acrylic

A setting, "Use acrylic": "Off", "In dark mode", "In light mode", or "Both". It blurs what is behind the island, whether it is expanded or collapsed.

- **Dark**: the values of Windows' dark menus, as in [acrylic while dimmed](acrylic-while-dimmed.md#the-look): `#2C2C2C` at 96% by luminosity, then at 15% by color.
- **Light**: Windows' light menus have a `#FCFCFC` tint at 0% with 85% luminosity (`#F9F9F9` without transparency), and its larger light surfaces `#F3F3F3` at 0% with 90% (`#EEEEEE`).
- Both have a Gaussian blur of 30 and noise at 2%.

## Decided

- **The setting**: "Follow Windows", "Dark", or "Light".
- **Which mode it follows**: Windows' own, as the taskbar does, not the one for apps.
- **Acrylic menus**: "Use acrylic" covers the right-click menu as well as the island.
- **What flips**: everything, with the right-click menu and the timer's small pill. The exceptions are two small dark tiles under white content: the square that stands in for a missing cover, and the disc with an app's letter, shown when the app has no icon (`src/render/cover_art.cpp`).

## To decide

- **Dimming with acrylic on**: the island is acrylic already, so suggested is that only what is on it fades.
- **Without acrylic** (Windows 10, "Transparency effects" off, Battery Saver, or effects not supported): suggested is the solid island.

## Step 1: a prototype

The collapsed island, the player, the weather, the system graph, the quick toggles, a timer, an alert, and a right-click menu, light beside dark, each solid and with acrylic. Also the two dark tiles on a light island: the stand-in for a missing cover, and the app's letter on a cover's corner.

## Step 2: a palette, with nothing that looks different

- `SystemColor` (`src/ui/island_ui.cpp`) is `const`. Make it a palette that can change while running.
- `IslandUI::White` is used for both text and fills on about 145 lines. Rename it for what it means, and pick out the places that really mean white.
- Move the literal colors into the palette: the menu's (`src/menus/menu_window.cpp`), the paused waveform's (`src/render/wave_bars.cpp`), the weather graph's (`src/weather/card.cpp`), and the default cover accents (`src/core/pixels.cpp`).
- The pictures from `--test shots`, taken before and after, must match.

## Step 3: switching

- Add the setting to `mod/settings.yaml`.
- Read Windows' mode, and read it again on `WM_SETTINGCHANGE` (`src/window/window_proc.cpp`), as `ReduceMotion` is read. Redraw when it changes.
- Cover colors are made readable once, when a cover is decoded. Work them out again after a switch.
- An open menu is painted once, so close it on a switch.
- Decide whether the switch crossfades or happens at once.

## Step 4: acrylic

- It shares [the test outside the mod](acrylic-while-dimmed.md#step-1-a-test-outside-the-mod) and [the effect](acrylic-while-dimmed.md#step-2-the-acrylic) with acrylic while dimmed, so those come first. If the test fails, neither can be done.
- Add "Use acrylic" to `mod/settings.yaml`.
- With acrylic on, `DrawPillSurface` (`src/render/canvas.cpp`) leaves out the solid fill, the blur shows underneath, and the shadow is only outside the island.
- Cover colors and text have to read over any background, not just black or white.

## Step 5: what a new palette doesn't cover

- **Cover colors**: `ReadableOn` (`src/util/color.cpp`) only lightens. It needs to darken on a light island, and so does the second color's lighter shade (`src/platform/cover_colors.cpp`).
- **Weather symbols**: clouds, the moon, and snow are white, and would vanish. They need a gray.
- **Sliders** (`src/devices/view.cpp`): the white fill and the black icon on it flip together.
- **Brighter for emphasis**: hover, the sung lyric line, and the alerts that mix toward white go toward black instead.
- **Glows**: the keyboard light and the low battery's red glow need another look on white.
- **App icons**: a white one could vanish.
- **Date color**: its "White" option needs to mean the strong text color.
- **Acrylic while dimmed**: on a light island it takes the light values.

## Checks

- Dark pictures don't change.
- A test that switches the mode while the island is open, and one for `ReadableOn` on a light background.
- By eye, over light and dark apps: every tab, alerts, menus, lyrics, the date picker, and a switch in the middle of an animation.
- Update `docs/architecture.md` and the readmes, whose pictures are all dark.
