## 0.9.2

### Added

- Highs, lows, and the chance of rain for three days on the weather tab
- Pointing along a weather or system graph shows the reading there
- Button to try again when the weather can't be reached, which also tells when the city isn't known
- LIVE badge in the player for live streams
- A finished timer shows how long ago it ended, and can be started again
- Clicking a timer or reminder alert opens its page
- Arrows to change months on the calendar
- Reminders without a time or a date
- Sun page on the weather tab, with the next sunrise or sunset and its path through the day
- Upload speed on the network page
- Timers and stopwatches carry on after a restart

### Changed

- Weather and system pages open from the name at the top, with arrows to the next one
- Larger weather graphs
- System graphs begin at the first reading
- The disk page shows the busiest drive and its name
- More room for reminders beside the calendar
- Cards on the system tab, with numbers that count up as they load
- Bluetooth, USB, and audio output alerts show what happened under the device's name
- The player has no timeline for what has no length
- Riot Client no longer shows in the player
- New control center, with the next reminder along the bottom
- Reminders reworked
- New timer page, with hours, minutes, and seconds to drag, scroll, or type
- Icons for the buttons on reminder alerts

## 0.9.1

### Added

- Keyboard shortcut to expand and collapse the island
- Num Lock alert
- Option for a border around the island
- Option to show notifications from chosen apps only
- Option for how long a timer's alarm plays, 1 minute by default
- Size, position, border, time format, seconds, and units in the right-click menu, which now has icons
- Right-click menus to start timers and stopwatches, add reminders, and snooze, dismiss, or add time when one is due

### Changed

- Dismissing a notification on the island also removes it from Windows
- The sleep timer pauses everything that plays, except ignored apps
- Lyric timing and the weather and system pages are now set in the right-click menu
- Back, Esc, and the mouse's back button return to the tab that a page was opened from

### Fixed

**Media and lyrics**

- The position no longer jumps when pausing, resuming, or dragging the timeline as a song changes
- A long-paused player no longer comes back when another one closes
- Lyrics no longer show as not available before they are looked up
- Another version of the same song gets its own lyrics

**Alerts and notifications**

- Notifications from different apps with the same name stay separate, each with its own icon
- Notifications whose text arrives late are no longer lost
- A clicked notification opens the right app, and stays in Windows if that can't be done
- Bluetooth headphones are announced only once
- Battery alerts also show over full-screen apps, and go once they no longer apply
- Do Not Disturb alerts no longer show for full-screen apps or the Snipping Tool

**Timers and reminders**

- The timer and reminder sounds picked in the settings are played
- A reminder time typed without AM or PM is read correctly
- Reminders are saved again later when they couldn't be at first

**Sound and brightness**

- Volume and mute changes no longer reach the wrong output after switching
- Volume controls reconnect when the audio output stops responding
- The brightness slider changes the screen the island is on, and follows the brightness keys

**Weather and clock**

- Sunrise, sunset, day, and night are right for each day and place
- Fahrenheit temperatures are rounded the same everywhere
- Other time zones only match whole words, so EST is no longer Budapest

**Island**

- Moving text stays sharp and no longer wobbles
- A pinned island can be scrolled and hidden over a full-screen app
- Apps from the Microsoft Store can be hidden for by name
- Menus taller than the screen can be scrolled

### Performance

- Less work while idle and when drawing the system graph
