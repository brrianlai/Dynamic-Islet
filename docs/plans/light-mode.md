# Light mode and acrylic

[Roadmap](../roadmap.md#phase-6---extend-appearance-and-settings) · [Acrylic while dimmed](acrylic-while-dimmed.md)

Today the island is solid black. `DrawPillSurface` paints an opaque fill and `Stage::FadeTo` changes the opacity of the entire picture when idle. There is no acrylic layer. Ship solid themes independently of the backdrop experiment.

## The colours

A starting point, to be settled in a prototype.

| | Dark | Light |
|---|---|---|
| Island, solid | black | white or near white |
| Island, acrylic | dark acrylic | light acrylic |
| Text, icons, and fills (`IslandUI::White`) | white at some strength | black at some strength |
| Color on orange or yellow (`Black`, `Ink::kOnTint`) | black | stays black |
| Accent fills | existing dark palette | light swatches below, with separate foreground colours |
| Shadow | black at 34% | lighter, perhaps with a hairline edge |

Tune `Fill`, `Ink` and `Tint` in `src/ui/tokens.cpp` by role. Check card, hover, selected and pressed layers together. A black overlay on white can have a very different visual weight from a white overlay on black.

### Faint text and visual hierarchy

Use contrast ratios to flag items for visual review. A low reading alone should never trigger a palette change or fail a screenshot check.

- Keep the current dark palette, pastel graph colours and opacities unchanged. In particular, preserve `kFaintLabel` (`#636366`) for empty-field hints and past dates in `src/tools/field_view.cpp` and `src/tools/when_view.cpp`. Give light mode its own faint equivalent.
- Keep optional hints visibly quieter than entered values, active dates and secondary labels. Compare an empty field with the same field filled in, and past dates with selectable dates, at actual island size.
- If a hint is the only way to understand an action, required format or error, give that information a readable label or message. Avoid raising the brightness of every hint to solve one case.
- Check Windows contrast themes separately. Keep any stronger overrides scoped to that mode.

### Accent colours

Apple's [Dark Mode guidance](https://developer.apple.com/design/human-interface-guidelines/dark-mode) recommends adaptive semantic colours, separate appearance variants and testing increased contrast and reduced transparency together. It recommends at least 4.5:1 contrast and a 7:1 goal for custom foregrounds, particularly small text. Keep the same meaning for each hue while adapting its brightness to its role.

All seven main `SystemColor` accents in `src/ui/island_ui.cpp` match Apple's [default dark specifications](https://developer.apple.com/design/human-interface-guidelines/color#Specifications). `kSoftRed` (`#FF6165`) matches increased-contrast dark red. The light columns below use Apple's corresponding default and increased-contrast swatches as prototype candidates.

| Accent | Current dark | Light fill | On white | Light foreground | On white |
| --- | --- | --- | ---: | --- | ---: |
| Red | `#FF4245` | `#FF383C` | 3.57:1 | `#E9152D` | 4.56:1 |
| Orange | `#FF9230` | `#FF8D28` | 2.31:1 | `#C55300` | 4.55:1 |
| Yellow | `#FFD600` | `#FFCC00` | 1.51:1 | `#A16A00` | 4.59:1 |
| Green | `#30D158` | `#34C759` | 2.22:1 | `#008932` | 4.54:1 |
| Cyan | `#3CD3FE` | `#00C0E8` | 2.16:1 | `#007EAE` | 4.57:1 |
| Blue | `#0091FF` | `#0088FF` | 3.52:1 | `#1E6EF4` | 4.57:1 |
| Purple | `#DB34F2` | `#CB30E0` | 4.17:1 | `#B02FC2` | 5.21:1 |

Ratios use full-opacity sRGB against `#FFFFFF` and the relative luminance formula in `src/util/color.cpp`. None of the default light swatches reaches 4.5:1 on white. All seven stronger variants do, but most have little margin on a grey card or acrylic. These are reference measurements, not a pass for the rendered UI.

- **Timer and tools.** Split orange into fill, foreground and selection roles. Try `#FF8D28` with dark ink on the submit button and `#C55300` for timer digits on white. Check the caret and highlighted fields separately in `src/tools/field_view.cpp`.
- **Destructive actions and alerts.** Pair `kSoftRed` with `#E9152D` for small red glyphs on white. Use an icon or text as well as colour for warnings, selection and charge state.
- **System and Weather.** The twelve `Accent` graph colours are custom. Preserve their identities and keep gradient fills separate from lines and value labels. Derive darker light-mode variants for CPU, GPU, memory, disk, network, battery, precipitation, wind, UV, humidity, visibility and pressure. Test the actual card and tooltip backgrounds. If an essential reading is hard to distinguish, try primary ink with a coloured marker.
- **Contrast checks.** Composite the actual token opacities over the surface before measuring. Test bright and dark backdrops, hover, selection and idle. Apply the [visual hierarchy guidance](#faint-text-and-visual-hierarchy) before adjusting any foreground or surface.

## Acrylic

The proposed “Use acrylic” setting controls the awake island and its menu in either layout. Choices are Off, In dark mode, In light mode and Both. Start with Off to preserve today's awake appearance. Treat [idle acrylic](acrylic-while-dimmed.md#surface-and-dimming-policy) as a separate choice. The following are prototype targets.

- **Dark**: the values of Windows' dark menus, as in [acrylic while dimmed](acrylic-while-dimmed.md#the-look): `#2C2C2C` at 96% by luminosity, then at 15% by color.
- **Light**: Windows' light menus have a `#FCFCFC` tint at 0% with 85% luminosity (`#F9F9F9` without transparency), and its larger light surfaces `#F3F3F3` at 0% with 90% (`#EEEEEE`).
- Compare both with a blur target of 30 and noise at 2%. Check how much blur the host brush supplies before adding an effect.

## Decided

- **The setting**: "Follow Windows", "Dark", or "Light".
- **Which mode it follows**: Windows' own, as the taskbar does, not the one for apps.
- **Acrylic menus**: "Use acrylic" covers the right-click menu as well as the island.
- **What flips**: everything, with the right-click menu and the timer's small pill. The exceptions are two small dark tiles under white content: the square that stands in for a missing cover, and the disc with an app's letter, shown when the app has no icon (`src/render/cover_art.cpp`).

## To decide

- **Idle behaviour.** Prototype the transition from solid to acrylic separately from persistent acrylic. Only the proposed persistent mode would keep a backdrop through both states while fading content. Compare against today's whole-picture fade before deciding the idle default.
- **Fallback.** Keep the awake island opaque whenever the backdrop is unavailable. Use the [shared fallback rules](acrylic-while-dimmed.md#surface-and-dimming-policy) for idle, including accessibility overrides.

## Step 1. Prototype solid themes

Compare solid light and dark versions of the collapsed island, player, weather, System graph, quick toggles, timer, alert and right-click menu. Include the missing-cover tile and an app initial on a light island. Evaluate acrylic separately after the host experiment succeeds.

Keep the existing dark appearance as the migration baseline. Confirm the default for installations without a saved choice before shipping. Exercise explicit Dark and Light on both Windows themes. Only Follow Windows should respond to a system theme change.

## Step 2. Introduce the palette and preserve dark rendering

- Define immutable dark and light palettes for semantic roles. Select one snapshot per frame and menu. Keep worker-side cover extraction independent of mutable global colours.
- `IslandUI::White` is used for both text and fills on about 145 lines. Rename it for what it means, and pick out the places that really mean white.
- Move the literal colors into the palette: the menu's (`src/menus/menu_window.cpp`), the paused waveform's (`src/render/wave_bars.cpp`), the weather graph's (`src/weather/card.cpp`), and the default cover accents (`src/core/pixels.cpp`).
- The pictures from `--test shots`, taken before and after, must match.

## Step 3. Switch themes

- Add the setting to `mod/settings.yaml`.
- Read Windows' mode, and read it again on `WM_SETTINGCHANGE` (`src/window/window_proc.cpp`), as `ReduceMotion` is read. Redraw when it changes.
- Keep original cover samples so a switch can recompute readable accents without downloading or decoding art again. Invalidate cached themed brushes and derived colours together.
- Menus rebuild after some selections. Close an open menu on a theme switch, release its old brushes and restore focus. Reopen it to verify the new palette and current check marks.
- Start with one coherent switch at a frame boundary. Keep the palette stable for both pills and their overlays throughout that frame. Evaluate a crossfade separately if needed.

## Step 4. Prototype awake acrylic

- Reuse [the host-window experiment](acrylic-while-dimmed.md#step-1-a-test-outside-the-mod) and [the shared effect](acrylic-while-dimmed.md#step-2-the-acrylic). Check the menu window separately. Keep solid rendering wherever the test fails.
- Add "Use acrylic" to `mod/settings.yaml`.
- With acrylic on, `DrawPillSurface` (`src/render/canvas.cpp`) leaves out the solid fill, the blur shows underneath, and the shadow is only outside the island.
- Cover colors and text have to read over any background, not just black or white.

## Step 5. Check special cases

- **Cover colours.** `ReadableOn` (`src/util/color.cpp`) only lightens and currently targets 3:1 for graphics. Add a role-specific contrast target and a darkening path for light surfaces, including the second shade in `src/platform/cover_colors.cpp`. Test both extremes and a neutral fallback.
- **Weather symbols**: clouds, the moon, and snow are white, and would vanish. They need a gray.
- **Sliders** (`src/devices/view.cpp`): the white fill and the black icon on it flip together.
- **Brighter for emphasis**: hover, the sung lyric line, and the alerts that mix toward white go toward black instead.
- **Glows**: the keyboard light and the low battery's red glow need another look on white.
- **App icons**: a white one could vanish.
- **Date color**: its "White" option needs to mean the strong text color.
- **Acrylic while dimmed**: on a light island it takes the light values.

## Checks

- Compare dark screenshots against the pre-palette baseline before updating any reference images. Keep pastel graph lines, hint hierarchy and opacities intact.
- Switch themes during an alert zoom, while a menu is open and during renderer recreation. Check for a single coherent palette, sharp resting text and no stale colour on the first frame after recovery.
- A test that switches the mode while the island is open, and one for `ReadableOn` on a light background.
- By eye, over light and dark apps: every tab, alerts, menus, lyrics, the date picker, and a switch in the middle of an animation.
- Update `docs/architecture.md` and the readmes, whose pictures are all dark.
