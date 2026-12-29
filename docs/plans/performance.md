# Performance plan

[Roadmap](../roadmap.md#performance) · [Architecture plan](architecture.md)

**On hold.** The architecture work can still record before-and-after behaviour. Defer profiling experiments and optimization decisions until this work resumes.

## Establish the baseline

Measure before setting budgets or changing the loop. Record the revision, compiler and optimization level, machine, display refresh rate, DPI, power state, settings, animation mode and workload. Compare like builds on the same machine. Separate cold starts from warmed runs and repeat each scenario to estimate normal variation.

Use `python build/measure.py --seconds 20` for a first thread-cost sample. Pair it with frame and wake counters, allocation traces and a Windows GPU trace as appropriate. Keep instrumentation out of the production path. This plan contains no benchmark results.

| Scenario | Repeatable exercise | Record |
| --- | --- | --- |
| Idle | Leave the clock visible, then a paused player. Include a clock tick. | CPU time, wakes and frames between expected updates |
| Playback | Replay the same local segment with and without lyrics. | CPU and GPU time, frame intervals and missed frames |
| Alert swaps | Alternate lock keys and device alerts, interrupt a swap and let the island settle at 100%, 125% and 150% effective scale. | First allocation and warmed reuse of text surfaces, retained size, frame time and idle frames |
| Scrolling lists | Scroll long lyrics and reminders, insert a lap and remove the first visible row. | Alignment records, layout churn and frame time as rows enter and leave |
| System | Open overview and details, change readings, connect power, interrupt a transition. | Allocations per frame, description rebuilds, median and p95 frame time |
| Menus | Open cold and warm, cross submenus rapidly, toggle check marks and use a long device list. | Input to first visible frame, graphics resource creation and reuse |
| Long sessions | Cycle tabs and menus in identical batches, return to idle, then run a longer session. | Private bytes, handles, live cache entries and retained allocations after each batch |

Record sample counts and ranges. Investigate growth that continues after warm-up by tracing retained owners. A single peak cannot establish a leak. Compare repeated batches at the same scale and maximum label size. Separate the renderer’s reusable surface pool from resources that survive renderer destruction. Count completed, cancelled and still-queued work at shutdown.

Keep measurement conditions separate. Use `text_motion` for visual correctness on WARP. Use the same hardware renderer, refresh rate and frame cap for both sides of a performance comparison. Record attempted draws, successful presents and wakeups separately.

## Experiment 1 - System descriptions

1. Count `Describe` and layout calls in `src/system/view.cpp`. Separate stable formatting from per-frame interpolation, graph sampling and drawing.
2. Reuse descriptions while their inputs match. Include readings, validity, layout, units, selected pages and battery availability. Invalidate target-dependent resources separately. Measure the cost of checking the key.
3. Retain outgoing values through first readings, charging changes and battery removal. Release them when transitions finish. Exercise rapid reversals and motion off.
4. Compare allocations and frame times against the same trace. Check labels, titles, graphs and hit targets.

## Experiment 2 - Small collections

Profile `ChooseActivities`, `PagesShown`, `StatsThere` and `ViewsOf` individually during animation. Count calls, allocations and maximum sizes. First eliminate proven duplicate work within the same inputs. Preserve any recomputation after state changes.

For a measured hotspot with a guaranteed bound, try fixed storage plus a count. Document the bound and test empty, full, reordered and unavailable-page inputs. Preserve order, fallback selection and activity priority. Drop the change if copies, complexity or stack use outweigh the gain.

## Experiment 3 - Settings snapshots

Trace repeated settings reads per operation. Treat each menu rebuild as a fresh operation while retaining the original action target. Take one owning snapshot at the entry point and pass `const Settings&` through synchronous helpers. Capture ownership in deferred work. Test reload during menu interaction and between queued operations. Confirm the next operation sees new settings and old snapshots are released.

## Decide what to retain

For each experiment, report baseline, candidate, variation, correctness checks and a keep or revert decision. Isolate one change per comparison. Keep improvements that exceed observed noise without a material regression in idle cost, latency, memory or visual behaviour. Set budgets only after collecting representative results.
