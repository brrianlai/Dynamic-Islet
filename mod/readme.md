# Dynamic Islet

A small island at the edge of your screen that shows the time, the weather, and what's playing. Hover over it for music controls, your calendar, the forecast, timers, and more.

![A message, a song with its lyrics, and the weather](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/island.webp)

Based on [Dynamic Island for Windows](https://windhawk.net/mods/dynamic-island-for-windows), Dynamic Islet has a redesigned interface, new animations, and a largely rewritten codebase. It also adds quick toggles, a control center, and keyboard navigation.

Requires Windows 11.

## Features

### Collapsed

- **Music**: album art, a live waveform, and the song title or current lyric.
- **Weather**: the temperature beside the clock, and a note when rain or snow is on the way.
- **Date and battery**: shown beside the clock. Both are off by default.
- **Timers**: a running timer or stopwatch gets its own small pill beside the island. Hover to open it.

![The date, the weather, a rain note, and the battery appearing beside the clock one by one](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/closed-everything.webp)

|                                                                     Clock, weather, and battery                                                                      |                                                                   Rain on the way                                                                   |
| :------------------------------------------------------------------------------------------------------------------------------------------------------------------: | :-------------------------------------------------------------------------------------------------------------------------------------------------: |
| ![The collapsed island with the time, the temperature, and the battery](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/closed-clock.png) | ![The collapsed island with a note that rain is coming](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/closed-rain.png) |

![The collapsed island with lyrics, and a timer appearing and disappearing beside it](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/closed-music.webp)

### Expanded

- **Hover or click** to expand the island.
- **Scroll or swipe** on a touchpad to switch tabs.
- **Scroll over a slider** to change the volume or brightness.
- **Right-click** a tab, timer, or reminder for more options, such as the player's sleep timer.

### Keyboard navigation

Click the expanded island first, or set a shortcut in the settings to expand it, then use these keys:

| Key                   | What it does                                        |
| :-------------------- | :-------------------------------------------------- |
| Tab and Shift + Tab   | Move to the next or previous button                 |
| Arrow keys            | Adjust the selected slider, or move between buttons |
| Space or Enter        | Press the selected button                           |
| Page Up and Page Down | Switch tabs                                         |
| Esc                   | Go back                                             |

![Going through the player with the Tab key, the arrow keys, and Space](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/keyboard.webp)

## Tabs

![Switching between the tabs](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/tabs.webp)

### Clock

The time and date, along with up to three other time zones.

![The clock tab with the time in Tokyo and London](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/clock.png)

### Media

Play, pause, skip, and seek, turn on shuffle or repeat, change the volume, and switch audio outputs.

- Click the album art to open the app that's playing.
- Hover over the app icon on the album art to switch to another app.
- If the song has lyrics, open them with the button in the player. If they're synced, click a line to jump to it.

![The player, with its lyrics opening and closing](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/media.webp)

### Calendar

A monthly calendar alongside your upcoming reminders.

![The calendar with reminders](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/calendar.png)

### Weather

Current conditions, the forecast for the next few hours, precipitation, wind, UV, humidity, visibility, pressure, and the sun.

![Going through the weather pages](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/weather-pages.webp)

### Quick toggles

Turn Wi-Fi, Bluetooth, your microphone, and sound on or off, and adjust brightness and volume. These changes stay in place after the mod is disabled.

![Turning off Wi-Fi, muting the sound, and changing the brightness](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/quick-toggles.webp)

### Control center

Run a timer or the stopwatch, and set reminders. Includes shortcuts for screenshots and Calculator.

|                                                              Control center                                                               |                                                                    Timer                                                                    |
| :---------------------------------------------------------------------------------------------------------------------------------------: | :-----------------------------------------------------------------------------------------------------------------------------------------: |
| ![The control center with a running timer](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/control-center.png) | ![Setting, starting, pausing, and canceling a timer](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/timer.webp) |

|                                                              Stopwatch                                                              |                                                     Reminders                                                      |
| :---------------------------------------------------------------------------------------------------------------------------------: | :----------------------------------------------------------------------------------------------------------------: |
| ![Running the stopwatch and adding laps](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/stopwatch.webp) | ![The list of reminders](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/reminders.png) |

### System

Monitor CPU, GPU, memory, disk, network, and battery usage.

![Going through the system pages](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/system-pages.webp)

## Alerts

- **Windows notifications**
- **Reminders and timers**: these stay on screen until answered.
- **Battery**: low, charging, fully charged, and low power mode.
- **Devices**: a new audio output, or a Bluetooth or USB device connecting.
- **Caps Lock, Num Lock, Do Not Disturb, and airplane mode alerts**

![Alerts arriving one after another](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/alerts.webp)

Drag an alert to the edge of the screen to dismiss it. A dismissed notification leaves Windows too. Alerts (except reminders and timers) can be turned off, and alert duration can be changed.

**To see Windows notifications**, go to **Settings > Privacy & security > Notifications** in Windows and turn on **Let apps access your notifications**.

**In Do Not Disturb**, notifications are hidden, and reminders and timers are silent.

## Customization

These can be changed in the mod's settings:

- **Position and size**: top or bottom of the screen, centered or in a corner, on any monitor.
- **Tabs**: reorder them or turn off unused ones. Reminders don't go off while the control center is off.
- **Collapsed island**: show or hide the date, weather, battery, seconds, lyrics, and song title.
- **Music and lyrics**: ignore certain apps and sites, and expand the player when the song changes.
- **Weather**: set your city and choose actual or "feels like" temperatures.
- **Timers and reminders**: choose their sounds, volume, alarm length, and snooze duration.
- **Formats**: 12- or 24-hour time, date formats, the first day of the week, and metric or imperial units.
- **Appearance**: font, border, animation speed, and frame rate. Animations fade instead of moving when Windows' animation effects are off.
- **Hiding**: hide the island in full screen, in certain apps, or with a keyboard shortcut.
- **When idle**: dim the island, hide it, or both, after a period of inactivity.

![The island dimming and then hiding while music plays, and coming back](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/idle.webp)

## Privacy

Dynamic Islet doesn't collect telemetry. The island connects to two online services, which can see your IP address:

| Service    | What's sent                                                                               | When                            | How to turn it off                                                                               |
| :--------- | :---------------------------------------------------------------------------------------- | :------------------------------ | :----------------------------------------------------------------------------------------------- |
| wttr.in    | Your city, if one is set. Otherwise, it estimates your location from your IP address. | About every 15 minutes          | Turn off **Show weather**                                                                        |
| lrclib.net | The song's title, artist, album, and length                                               | When it needs lyrics for a song | Under **Lyrics**, turn off **Show on collapsed island** and **Show lyrics button in the player** |

To block both connections, turn on **Block network access** under **Privacy**.

## License

Dynamic Islet is available under the [MIT license](https://github.com/brrianlai/Dynamic-Islet/blob/main/license). Based on [Dynamic Island for Windows](https://windhawk.net/mods/dynamic-island-for-windows) (MIT, Himanshu). Icons are from [Fluent UI System Icons](https://github.com/microsoft/fluentui-system-icons) (MIT, Microsoft). Weather is from [wttr.in](https://wttr.in), and lyrics are from [LRCLIB](https://lrclib.net).
