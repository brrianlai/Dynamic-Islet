# Remaining fixes

[Roadmap](../roadmap.md#phase-1---fix-current-behaviour-and-verify-the-release) · Phase 1

Start with a failing regression test for each case. Keep the live checks in the [release table](../roadmap.md#release-verification).

## 1. Output changes during a bind

In `src/audio/output_device.cpp`, `BindOutputDevice` samples the version before looking up the default device. If the output changes during lookup, the replacement can carry the old version. The retry in `WriteOutputVolume` then accepts it.

- In `tests/island_test.cpp`, make the fake bind capture A's version, advance the global version, then return B's interface. Exercise both a missing interface and a failed write. Neither may write to B. Repeat with a later request for A to catch a wrongly cached binding.
- Publish the endpoint and its version together only after confirming the lookup stayed current. Discard an unstable binding and recheck the request against the live version before retrying. If notification delivery can lag lookup, compare endpoint identities as well. A counter alone cannot detect an unreported switch.
- Verify recovery on a fresh request and the cached path during continuous dragging. Repeat with mute and A to B to A.

## 2. Control Center highlight brightness

`src/render/page_turn.cpp` wraps each page in both `DrawFaded` and `OnPage` with the same alpha. The button inherits the first through `Canvas::Fade`. The renderer multiplies it by the second.

- Give each fade one owner. Keep the page transform and the fade for a departing highlight after its button disappears. Tab transitions in `src/render/tab_strip.cpp` use a separate layer, so removing the page factor everywhere would break them.
- Extend `TheLightGoesWithItsPage` in `tests/clicks/tabs.cpp`. With other factors held constant, a half-visible page should yield half the highlight contribution. Compare lit and unlit frames inside the button. Check entering, leaving, reversal, nested tab movement, hide/show/hide and reduced motion.

## 3. Midnight in pasted reminders

At 09:00 on a 12-hour clock, paste `00:30` into a fresh reminder. In `src/tools/forms.cpp`, `PasteTime` leaves hour zero ambiguous and `SoonerHalf` picks this afternoon. Recognize zero as an explicit 24-hour value. In `tests/tools_test.cpp`, assert tomorrow at 00:30, today at 00:30 when still ahead, explicit noon and midnight, 13:30, an ambiguous 3:30 and a manually picked day. Use a controlled clock.

## 4. Missing notification logos

In `src/alerts/notifications.cpp`, make the logo lookup fail for two senders with the same name and different AppUserModelIds. `FindAppIconByName` in `src/platform/app_icons.cpp` can match either window. Resolve by verified identity or use a generic icon. Check the displayed banner, queue and cache after a delayed result. Preserve sender filtering and dismissal. For live checks, extend `prototypes/test-notifications.ps1` with a second identity.
