### 0.9.1

Changes since the version submitted to the Windhawk mod store ([ramensoftware/windhawk-mods#9283](https://github.com/ramensoftware/windhawk-mods/pull/9283)).

#### Added

- **Num Lock alert:** like the one for Caps Lock, with its own setting.
- **Faint border:** off, 1 px, or 2 px, so the island stands out on dark backgrounds.
- **More in the right-click menu:** size, position, faint border, time format, seconds, units, and which weather and system pages show.
- **Timers and stopwatches:** can be started by right-clicking their cards.
- **New reminder:** added to the reminders' right-click menu.
- **Menu icons:** on each page's own actions.

#### Changed

- Lyric timing has one adjustment in the right-click menu, instead of separate ones for speakers and Bluetooth.
- Back, Esc, and the mouse's back button return to the tab that a page was opened from.
- Dismissing a notification on the island also removes it from Windows.
- Weather pages are chosen from the right-click menu instead of the settings. System pages can now be hidden too.
- New icons for the lyrics button, menu separators, and a finished timer.

#### Fixed

- **Hovering:** an alert no longer lifts the timer beside it.
- **Quick toggles:** stay up to date while open.
- **Alarms:** sounds load off the drawing thread, so nothing holds them up.
- **Screenshots:** Do Not Disturb alerts are skipped while the Snipping Tool is open.
- **System graph:** the time lines no longer flicker.
- **Resting position:** the island can no longer stop a pixel out of place after a slow frame.
- **Sound menu:** sized to the device in use, and a long name fades out.
- **Ignored sites:** media keys are no longer listened for when the player is on one.

#### Animations

- The right-click menu opens and closes more softly, and its rows fade or roll as they change.
- The island and its contents grow and shrink together when the size changes.
- On the timer and stopwatch cards, "Ready", "Running", and "Paused" roll over, as does "Paused" on the timer page.
- The countdown on a checked-off reminder fades out.

#### Performance

- The system graph is cheaper to draw.
- Text layouts and the first day of the week are looked up less often.

#### Code, tests, and docs

- The weather and system tabs share one counting large number.
- The click tests are split by theme, and the loop tests run after the others.
- The roadmap is grouped, with larger plans in their own files.
