## 0.9.1

### Added

- Num Lock alert
- Option for a border around the island
- Size, position, border, time format, seconds, and units in the right-click menu
- Icons in the right-click menu
- Start timers and stopwatches by right-clicking their cards
- New reminder option in the reminders' right-click menu
- Snooze, dismiss, and add time in the right-click menu of a finished timer and a due reminder
- Option to show notifications from chosen apps only
- Keyboard shortcut to expand and collapse the island
- Option for how long a timer's alarm plays, 1 minute by default

### Changed

- Dismissing a notification on the island also removes it from Windows
- Lyric timing is now set in the right-click menu
- Weather and system pages are enabled or disabled in the right-click menu instead of the settings
- Clearer names in the settings and the right-click menu
- Back, Esc, and the mouse's back button return to the tab that a page was opened from
- A reminder clicked beside the calendar lights up on the reminders page

### Fixed

- Connecting Bluetooth headphones is announced once, also after a quick reconnect or with two devices of one name
- A page picked while the settings reload is kept
- A reminder time typed or pasted without AM or PM keeps the half that was picked, or takes whichever comes first
- Moving text stays sharp and no longer wobbles
- Moving labels keep their alignment when their available width changes
- The keyboard highlight stays with its button as the island closes
- Notifications from different apps with the same name stay separate
- A notification without a logo no longer borrows another app's icon
- Volume and mute changes reach only the output that was showing, also right after switching
- Hovering an alert no longer lifts the timer beside it
- Quick toggles stay up to date while open
- Alarm sounds are no longer held up by drawing
- The timer and reminder sounds picked in the settings are played, instead of always Windows' own
- Do Not Disturb alerts are skipped while the Snipping Tool is open
- The system graph's time lines no longer flicker
- The island no longer stops a pixel out of place after a slow frame
- The clock no longer stays a minute behind after a slow frame
- On ignored sites, media keys are no longer listened for
- A long-paused player no longer comes back when the one that was playing closes
- Dismiss alert acts only on the alert the menu opened on
- The weather and system page menus keep their settings while Windhawk reloads them
- Swapping the hide and expand shortcuts no longer leaves one unregistered
- Volume and mute controls reconnect when the audio output stops responding
- The quick alert duration setting mentions Num Lock
- The expand shortcut opens and collapses the revealed island over a full-screen app and remains usable if keyboard focus changes
- The shortcut-opened island collapses when another app comes to the front
- The expand shortcut and the mouse wheel work on a pinned island over a full-screen app
- The hide/show shortcut hides a pinned island over a full-screen app
- The revealed island stays visible when it collapses over a full-screen browser
- Do Not Disturb alerts are skipped when Windows turns it on and off for a full-screen app, also with Hide in full screen off
- Do Not Disturb alerts for a full-screen app are also skipped right after another alert
- Clicking the shortcut-opened island right after pointing at it no longer closes it
- The battery page rolls its status when charging starts or stops
- Do Not Disturb and airplane mode replace earlier lock-key and output alerts
- A low battery warning waits under other alerts instead of being lost
- Pause and resume in the right-click menu no longer restart a timer that has just ended
- Ticks and arrows in menus are still there after the graphics driver restarts
- A new lap moves into place also when going back right away
- The right-click menu fits what is on the screen while the island opens, closes, or changes size
- System figures no longer change weight as a page closes
- A page that is turned back halfway no longer changes its brightness at once
- A clicked notification stays in Windows if its app can't be opened
- Dismissing a notification no longer removes a newer one that replaced it
- Notifications that are shown or waiting go when their app is excluded
- A low power warning goes once the energy saver is off or the PC is plugged in
- Dismissing an alert no longer cuts short the one under it
- Playback controls reach the player that was showing
- Another version of the same song gets its own lyrics
- Snooze and dismiss only answer the alert they were pressed on
- Clicking a reminder reaches the one that was showing, also if the list has just changed
- Timers and reminders ring while the graphics driver restarts
- Battery alerts also show while a full-screen app is in front or nobody is at the PC
- Caps Lock and other small alerts beside a finished timer or due reminder stay while pointed at
- A charging alert goes once the PC is unplugged
- Dragging the timeline as the next song begins no longer jumps ahead in that song
- Pausing or resuming no longer moves the position in players that rarely report it
- Apple Music always has previous and next buttons instead of 10-second skips
- Lyrics no longer show as not available before they are looked up
- Notifications whose text arrives late are no longer lost
- Apps from the Microsoft Store can be hidden for by name
- Other time zones only match whole words, so EST is no longer Budapest
- The forecast shows day and night correctly where the sun stays up, stays down, or sets after midnight
- Fahrenheit highs, lows, and hourly temperatures match the current temperature's rounding
- A reminder's name no longer ends in half an emoji at the length limit
- Switching outputs while dragging the volume no longer changes or unmutes the new one
- The timeline goes back to where it was when a player refuses to jump
- Cutting text in a timer or reminder keeps it if the clipboard is in use by another app
- The lyrics cache can be cleared with its size limit at 0
- Clicking a player in the source switcher or a line of the lyrics reaches the one that was showing, also if it has just changed
- The brightness slider changes the screen the island is on, follows the brightness keys, and says when a screen can't be changed
- Turning lyrics off also ends a search that is under way
- A network's sign-in page is no longer taken for a song without lyrics
- A clicked notification prefers the app with its ID over one of the same name, and stays in Windows if it isn't sure
- An app that sends many notifications no longer keeps those of other apps waiting
- Notifications that are up go when the island starts to follow Do Not Disturb while it is on
- A quick toggle clicked twice no longer jumps back when only the first click was refused
- The volume shows also when Windows couldn't tell it at first
- Reminders are saved again later when they couldn't be at first
- Letting go of the timeline no longer jumps in a song that has just begun again
- Sunrise and sunset in the forecast are those of each day
- The sleep timer pauses everything that plays, also players that aren't showing, but not ignored apps or what is started after it ends
- A menu with more rows than the screen has room for can be scrolled
- An open menu no longer keeps the island busy

### Performance

- At rest, the island looks for the pointer less than half as often while that is far away
- The system graph is cheaper to draw by reusing its gradient and finding points on its curve in fewer steps
- Each label looks up its text layout once, and the date picker asks for the first day of the week once, instead of over and over
- Grouped banners keep the latest 64 notification IDs, leaving older messages in Windows

### Code, tests, and docs

- Ignore malformed settings and invalid saved menu choices
- Tie Bluetooth and USB subscriptions to their tasks and release worker handles after shutdown
- Check the source manifest, state access and reducer boundaries during builds and tests
- The weather and system tabs share one counting large number
- The click tests are split by theme, and the loop tests run after the others
- The loop tests have a clock of their own, so that none fails because a minute ends meanwhile
- The loop tests also count how often the island's loop wakes
- Monitor placement and visibility checks are separate from the main steps of the island loop
- Full-screen apps, hidden apps, and the auto-hide setting are tracked separately, and one place decides whether the island shows
- Tool forms, clicks, menus and shortcuts have their own files
- Timer and reminder tests read the rolling text without accessing the page internals
- Drawing helpers for click areas, rounded shapes, bitmaps and text measurements live beside what uses them
- Do Not Disturb and notification events have separate watchers with automatic cleanup
- The player reads the locked and temporary source choices together
- Sun calculations and time zone conversions are separate from weather descriptions and time formatting
- Battery warnings and charging alerts have their own events and drawing code
- Windows notification subscriptions start and stop together
- The island tracks shortcut expansion separately from keyboard focus
- Click areas and pills are published together, once their frame is on the screen
- One object owns the watched audio output, and each menu is built from one copy of the settings
