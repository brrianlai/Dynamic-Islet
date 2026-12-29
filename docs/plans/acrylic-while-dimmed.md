# Acrylic while dimmed

## The look

[Roadmap](../roadmap.md#phase-6---extend-appearance-and-settings) · [Light mode and acrylic](light-mode.md#acrylic)

Today `DrawPillSurface` in `src/render/canvas.cpp` paints an opaque black surface. `IslandLoop::Dim` calls `Compose::stage.FadeTo`, which animates the opacity of `picture` in `src/render/compositor.cpp`. The entire island fades, so text behind it can show through. No backdrop is sampled or blurred.

The proposed idle effect starts from a solid island. Place a theme-matched backdrop behind the opaque surface before fading the fill away. Fade the content independently. The table describes the dark prototype.

| | Awake | Dimmed |
|---|---|---|
| Black fill | 100% | 0% |
| Acrylic | not there | 100%, uncovered as the black fades |
| Text, icons, and covers | 100% | 65% in the prototype |
| Shadow | as now | as now, but only outside the island |

- The times and the curve stay: `Fades::kIdle` (1.2 s) and `Fades::kBack` (0.2 s), along `SmoothStep01`. A fade that is interrupted goes on from where it is.
- As now, alerts bring the island back to full, and it dims again after them.
- Use these dark prototype targets from back to front. Compare against [WinUI's theme resources](https://github.com/microsoft/microsoft-ui-xaml/blob/main/controls/dev/Materials/Acrylic/AcrylicBrush_themeresources.xaml) and [brush implementation](https://github.com/microsoft/microsoft-ui-xaml/blob/main/controls/dev/Materials/Acrylic/AcrylicBrush.cpp) before tuning. Use the [light material](light-mode.md#acrylic) for light mode.
  1. What is behind the island, with a Gaussian blur of 30.
  2. `#2C2C2C` at 96%, blended by luminosity.
  3. `#2C2C2C` at 15%, blended by color.
  4. Noise at 2%.
- To check it by: about `#353535` over white, and `#2C2C2C` over `#1E1E1E`.

## Surface and dimming policy

Proposed behaviour for the prototype. Compare the first two rows before deciding the idle default and whether to expose a separate idle option. Keep the existing appearance until that decision.

| Condition | Awake | Dimmed | On return |
| --- | --- | --- | --- |
| Current behaviour | Solid | Whole picture fades | Restore picture opacity |
| Idle acrylic only | Solid | Reveal backdrop as the fill fades and dim the content | Restore the fill before releasing the backdrop |
| Future persistent acrylic for this theme | Acrylic | Keep one backdrop and dim only the content | Restore content without changing the backdrop |
| Effect unavailable or failed | Solid | Existing whole-picture fade if transparency is permitted | Restore picture opacity |
| Transparency disabled or contrast theme active | Opaque | Keep the surface opaque. Limit content dimming to preserve legibility or skip dimming. | Restore full content |

`DimOpacity` currently defaults to 0.5 with a 0.2–0.8 range in `mod/settings.yaml`. In the proposed acrylic paths it controls content strength only. Compare 50% with the prototype's 65% and test both extremes before changing any default. Avoid applying both picture opacity and content opacity. The menu follows the awake theme setting and never inherits idle dimming.

## Step 1: a test outside the mod

A small program, not in `src/`, with a window like the island's: the styles from `RenderThreadProc` (`src/render/render_thread.cpp`), a `DesktopWindowTarget`, and a swap chain on top. The plan stands or falls with these:

- On Windows 11 enable [`DWMWA_USE_HOSTBACKDROPBRUSH`](https://learn.microsoft.com/en-us/windows/win32/api/dwmapi/ne-dwmapi-dwmwindowattribute) and try [`CreateHostBackdropBrush`](https://learn.microsoft.com/en-us/uwp/api/windows.ui.composition.compositor.createhostbackdropbrush). It samples before the window is drawn. Use `CreateBackdropBrush` as a comparison because it samples immediately behind the visual. Confirm that another app actually blurs through the layered, click-through window without a redirection bitmap. Check mouse passthrough and hit areas separately.
- Test the menu's own window styles and composition path independently. On Windows 10 keep the solid path unless an equivalent supported solution is verified.
- Whether it still works after the island is hidden and shown, moved to another monitor, and after sleep.
- What it costs over a playing video and over a still window, for DWM too, next to today's fade.

Treat the island and menu as separate decisions. Record a pass only when the correct background appears, input still passes through outside the pill, both pill edges track motion and returning to solid releases the effect. Compare frame counts at rest and DWM cost with the same workload. If the host test fails, keep the solid path for that window. Solid light mode can proceed independently. Record Windows build, GPU, driver, power state and any edge or input failures.

## Step 2: the acrylic

- **The effect**: Composition takes effects as `IGraphicsEffect` with `IGraphicsEffectD2D1Interop`. Windhawk's compiler has the first, in `winrt/Windows.Graphics.Effects.h`, but not the second, so declare it in `src/prelude/composition_interop.cpp` like the others there. One small class can describe the blur, flood, blend, and noise effects.
- **Blend modes**: WinUI's source says that the names of its Color and Luminosity modes are swapped. Go by the two colors above, not by the names.
- **Where it goes.** Put the backdrop under `picture` in `Compose::Stage` (`src/render/compositor.cpp`). In idle-only mode attach it before exposing any transparency and remove it once the solid fill returns. Persistent mode retains the same visual while awake. Never stack two materials.
- **Its shape**: the main pill and the small one beside it, each frame, from the same boxes and radius as `DrawPillSurface`. A pinned island can also dim while it is open, and its corners are continuous ones (`CreateContinuousShape`), not plain round ones.
- **In step**: the visual and the swap chain reach the screen separately, so an edge may be a frame off while the island resizes. Look at this in slow motion, over white.

### Resource lifetime

`Compose::Stage` survives renderer recreation. Keep the host visual with the stage and identify which brushes, surfaces and clips depend on the current graphics device. On target loss, retire those resources and keep the replacement surface opaque until a complete backdrop is ready. A delayed completion from the retired device must not attach to the new stage.

Test loss during dimming, while fully dimmed and on wake. Repeat hide, show and monitor changes. Count attached visuals and live device resources after each cycle. A return to solid must leave no backdrop, and persistent mode must keep exactly one material per surface.

## Step 3: the fade

- **Drawn, not animated by DWM**: the black and the content now fade by different amounts, so the renderer draws the fade. That means frames for 1.2 s and 0.2 s, and none at rest. `Stage::FadeTo` stays for the case without acrylic.
- **Who decides**: `IslandLoop::Dim` (`src/island/loop.cpp`), as now. It hands the renderer where to go, 0 (awake) or 1 (dimmed), and asks for the first frame (`RequestFrame()`). The renderer moves a value there and calls `KeepAnimating()` until it arrives.
- **Fill and content.** For idle progress `p` from 0 to 1, use fill alpha `1 - p` in idle-only mode and zero in persistent mode. Use content alpha `1 - p × (1 - idleOpacity)` in both. Keep `picture` at full opacity. On interruption start from the current visible values. `Stage::opacity` stores the destination, so it cannot supply the visible value halfway through a fade. Track progress through the handoff and check continuity when an alert interrupts dimming.
- **The shadow**: it lies under the black as well, and would darken the acrylic. Leave the island's shape out of it.
- **The content**: a `Fade` around what `DrawPill` (`src/render/island_pill.cpp`) draws after the surface, and around the two things that are drawn over both pills in `DrawPills` (`src/render/renderer.cpp`): `DrawTravelingTime` and `DrawKeyLight`. `Fade` makes no layer at full strength, so compare awake frame cost with the solid baseline to check for other overhead.
- **The small pill**: it slides out from behind the main one, which no longer hides it. Cut it off at the main pill's edge. It also fades as it slides (`alpha` in `DrawPills`), and its acrylic has to fade with it.
- **Back from hidden.** Reset idle progress and picture opacity together. Recreate only the backdrop required by the awake policy. On a theme or capability change mid-fade, establish the replacement surface before removing the old one.

## Step 4: when there is no acrylic

- Check `UISettings.AdvancedEffectsEnabled`, contrast themes, composition capabilities and power policy. Test Battery Saver separately rather than assuming one flag covers every policy.
- Re-evaluate on settings changes, device loss, display changes and resume, including while dimmed. Apply the [surface policy](#surface-and-dimming-policy) and release unavailable effects.
- If effect creation fails, restore an opaque fill first and log once. Retry on a relevant capability change, never every frame.

## Checks

- `loop_test.cpp` currently checks `Compose::stage.opacity`. Keep that check for the existing fade. For acrylic assert progress, fill and content alpha, no extra frames at rest, reversal halfway through, and correct backdrop lifetime in each mode.
- Test transparency and contrast changes separately and together while idle. Check both themes, fallback on effect failure, hidden-to-awake reset and repeated alert interruptions. Verify no unblurred flash and no extra backdrop after returning to solid.
- `shots_test.cpp` fades the whole picture for the readme's `idle` film. A picture has nothing behind it to blur, so decide what that film shows.
- Compare solid awake pictures with the existing references. Evaluate backdrop appearance on the live desktop. A transparent capture alone cannot verify blur.
- By eye, over a light app, a dark app, and a video: text edges without solid black behind them, covers and their dark parts, a song that changes, an alert, the timer's pill coming and going, dimming while open and pinned, and "Animation effects" off (it still fades).
- Update `docs/architecture.md`, which says that DWM fades the island as it dims, and the settings text if "Dim opacity" changes.
