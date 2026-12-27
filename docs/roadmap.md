# Roadmap

Ideas for future versions.

## Planned

- **Hover only what is under the mouse**: a fix for the collapsed pill also gaining its hover effect while the mouse is only over an alert or a notification. They should be separate objects.
- **Separate battery alerts from other status alerts**: comes before the new alerts below, which would otherwise look and act like battery alerts.
- **Faint border**: off, 1 px, or 2 px, so the island stands out on dark backgrounds.
- **Num Lock alert**: like the one for Caps Lock, with its own setting.
- **Microphone and camera in use**: a small dot while an app uses either one, and which app it is.
- **Focus session alert**: when a focus session starts or ends.
- **Device battery**: the charge of Bluetooth devices and game controllers when they connect, and an alert when it's low. Not every device reports it.
- **Clear from Windows**: dismissing a notification on the island also removes it from Windows.
- **Choose the apps** whose notifications show.
- **Acrylic while dimmed**: Windows' blurred background behind the island while it is dimmed. [The plan](#plan-acrylic-while-dimmed) is below.
- **Keyboard shortcut to expand the island**, so it can be used without the mouse.
- **Light mode**: a light version of the island. If it uses acrylic, Windows' light menus have a `#FCFCFC` tint at 0% with 85% luminosity (`#F9F9F9` without transparency), and its larger light surfaces `#F3F3F3` at 0% with 90% (`#EEEEEE`).
- **Weather texts that change on their own**: when the units change or a new forecast arrives, only the texts that differ fade, such as "km/h", instead of the whole page. It should look the same, but nothing is drawn twice.

## Ideas

### Quick toggles and shortcuts

These need a new layout first, since quick toggles and the control center are both full.

- **Night light**: a button that opens its page in Windows' settings, since Windows has no supported way for apps to switch it.
- **Lock and sleep** buttons.

## Code cleanup

One at a time, with nothing that looks or works differently.

- **Split up `src/island/loop.cpp`**: move the monitor and position code into a class of its own, give each way of being hidden in `Hidden()` its own function, and build the facts for `DecideShowing` in one place.
- **Split up `src/tools/forms.cpp`**: move the click handling, menus, and global hotkeys out, and leave the forms and the date picker.
- **Split up `tests/clicks_test.cpp`** by theme, still compiled as one program.
- **Share the counting big number** between the weather and system tabs, which each have their own copy.
- **Look up a label's text layout once**: it is looked up to measure it, and again to draw it. Too quick to notice, but simpler.
- **Ask for the first day of the week once** in the date picker, and pass it on, instead of asking for each day. Also for simplicity.

## Plan: acrylic while dimmed

Not started. Nothing here has been tried in the mod yet, only in the prototype, `prototypes/dim-acrylic.html`. That folder isn't in git, so the numbers below stand on their own.

### The look

"Dim when idle" now fades the whole island, so an app's text shows through the island's own. Instead, the black gives way to the acrylic of Windows' dark menus, and what is on the island fades a little.

| | Awake | Dimmed |
|---|---|---|
| Black fill | 100% | 0% |
| Acrylic | not there | 100%, uncovered as the black fades |
| Text, icons, and covers | 100% | 65% in the prototype |
| Shadow | as now | as now, but only outside the island |

- The times and the curve stay: `Fades::kIdle` (1.2 s) and `Fades::kBack` (0.2 s), along `SmoothStep01`. A fade that is interrupted goes on from where it is.
- As now, alerts bring the island back to full, and it dims again after them.
- The acrylic, from the back to the front, with the values of [WinUI's `AcrylicBackgroundFillColorDefaultBrush`](https://github.com/microsoft/microsoft-ui-xaml/blob/main/controls/dev/Materials/Acrylic/AcrylicBrush_themeresources.xaml) and the order of [`AcrylicBrush.cpp`](https://github.com/microsoft/microsoft-ui-xaml/blob/main/controls/dev/Materials/Acrylic/AcrylicBrush.cpp):
  1. What is behind the island, with a Gaussian blur of 30.
  2. `#2C2C2C` at 96%, blended by luminosity.
  3. `#2C2C2C` at 15%, blended by color.
  4. Noise at 2%.
- To check it by: about `#353535` over white, and `#2C2C2C` over `#1E1E1E`.

### To decide first

- **What "Dim opacity" means**: suggested is the strength of the text and icons, with the black always going. Its default is 50%, and the prototype's text is at 65%.
- **Without acrylic** (Windows 10, "Transparency effects" off, Battery Saver, or effects not supported): suggested is today's fade. Windows itself uses solid `#2C2C2C`.
- **A setting to keep today's fade**: suggested is none.

### Step 1: a test outside the mod

A small program, not in `src/`, with a window like the island's: the styles from `RenderThreadProc` (`src/render/render_thread.cpp`), a `DesktopWindowTarget`, and a swap chain on top. The plan stands or falls with these:

- Whether a backdrop brush shows what is behind a window that is layered, click-through, and without a redirection bitmap. Try `CreateBackdropBrush` first, then `CreateHostBackdropBrush` with `DWMWA_USE_HOSTBACKDROPBRUSH` (Windows 11).
- Whether it still works after the island is hidden and shown, moved to another monitor, and after sleep.
- What it costs over a playing video and over a still window, for DWM too, next to today's fade.

If neither brush works, stop and report back.

### Step 2: the acrylic

- **The effect**: Composition takes effects as `IGraphicsEffect` with `IGraphicsEffectD2D1Interop`. Windhawk's compiler has the first, in `winrt/Windows.Graphics.Effects.h`, but not the second, so declare it in `src/prelude/composition_interop.cpp` like the others there. One small class can describe the blur, flood, blend, and noise effects.
- **Blend modes**: WinUI's source says that the names of its Color and Luminosity modes are swapped. Go by the two colors above, not by the names.
- **Where it goes**: in `Compose::Stage` (`src/render/compositor.cpp`), a visual under `picture`. It is there only while the island is dimmed or on its way, and is removed once the island is back to full.
- **Its shape**: the main pill and the small one beside it, each frame, from the same boxes and radius as `DrawPillSurface`. A pinned island can also dim while it is open, and its corners are continuous ones (`CreateContinuousShape`), not plain round ones.
- **In step**: the visual and the swap chain reach the screen separately, so an edge may be a frame off while the island resizes. Look at this in slow motion, over white.

### Step 3: the fade

- **Drawn, not animated by DWM**: the black and the content now fade by different amounts, so the renderer draws the fade. That means frames for 1.2 s and 0.2 s, and none at rest. `Stage::FadeTo` stays for the case without acrylic.
- **Who decides**: `IslandLoop::Dim` (`src/island/loop.cpp`), as now. It hands the renderer where to go, 0 (awake) or 1 (dimmed), and asks for the first frame (`RequestFrame()`). The renderer moves a value there and calls `KeepAnimating()` until it arrives.
- **The black**: only `DrawPillSurface` (`src/render/canvas.cpp`) draws it. Its alpha is 1 minus that value.
- **The shadow**: it lies under the black as well, and would darken the acrylic. Leave the island's shape out of it.
- **The content**: a `Fade` around what `DrawPill` (`src/render/island_pill.cpp`) draws after the surface, and around the two things that are drawn over both pills in `DrawPills` (`src/render/renderer.cpp`): `DrawTravelingTime` and `DrawKeyLight`. `Fade` makes no layer at full strength, so the awake island costs nothing more.
- **The small pill**: it slides out from behind the main one, which no longer hides it. Cut it off at the main pill's edge. It also fades as it slides (`alpha` in `DrawPills`), and its acrylic has to fade with it.
- **Back from hidden**: the loop puts the opacity back to full at once (`FadeTo(1.0f, {})`). The new value and the acrylic must follow.

### Step 4: when there is no acrylic

- `UISettings.AdvancedEffectsEnabled` follows "Transparency effects", and `CompositionCapabilities` says whether effects are supported and fast. Check whether Battery Saver shows in either.
- Listen for changes, also while the island is dimmed.
- If making the effect fails, log it once and use today's fade.

### Checks

- `loop_test.cpp` reads the dimming from `Compose::stage.opacity` (`Opacity()`). It needs the new value, and new cases: no frames once dimmed, a fade interrupted halfway, and the acrylic gone when awake.
- `shots_test.cpp` fades the whole picture for the readme's `idle` film. A picture has nothing behind it to blur, so decide what that film shows.
- Pictures of the island at full strength must not change.
- By eye, over a light app, a dark app, and a video: text edges without solid black behind them, covers and their dark parts, a song that changes, an alert, the timer's pill coming and going, dimming while open and pinned, and "Animation effects" off (it still fades).
- Update `docs/architecture.md`, which says that DWM fades the island as it dims, and the settings text if "Dim opacity" changes.

## Once Windhawk 2.0 is stable

- Sliders and minimum and maximum values for number settings.
- A font picker, and a box to press a shortcut in.
- Hiding settings that don't apply, such as the weather settings while weather is off.

These can also be added earlier with [2.0 annotations that 1.7.3 ignores](https://github.com/ramensoftware/windhawk/wiki/Creating-a-new-mod#settings-compatibility-with-windhawk-173).
