# Dynamic Islet

A small island at the top or bottom of your screen that shows the time, the weather, and what's playing. Hover over it for music controls, your calendar, the forecast, timers, and more.

![A message, a song with its lyrics, and the weather](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/island.webp)

This is a fork of [Dynamic Island for Windows](https://windhawk.net/mods/dynamic-island-for-windows) by Himanshu and contributors, rewritten around everyday tools. It adds reminders, a stopwatch, other time zones, and Wi-Fi and Bluetooth switches, and leaves out the file tray, clipboard history, transfers, song recognition, and themes.

## Features

### Collapsed

- **Music**: album art, a live waveform, and the song title or current lyric.
- **Weather**: the temperature next to the clock, and a note when rain or snow is on the way.
- **Date and battery**: both are off by default.
- **Timers**: a running timer or stopwatch gets its own small pill next to the island. Hover to open it.

The island grows to fit whatever you turn on:

![The date, the weather, a rain note, and the battery appearing beside the clock one by one](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/closed-everything.webp)

| Clock, weather, and battery | Rain on the way |
| :---: | :---: |
| ![The collapsed island with the time, the temperature, and the battery](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/closed-clock.png) | ![The collapsed island with a note that rain is coming](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/closed-rain.png) |

| Lyrics | Music and a timer |
| :---: | :---: |
| ![The collapsed island with a line of the lyrics](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/closed-lyrics.webp) | ![The collapsed island with music and a timer beside it](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/closed-timer.webp) |

### Expanded

- **Hover or click** to expand the island.
- **Scroll or swipe** on a touchpad to switch tabs.
- **Scroll over a slider** to change the volume or brightness.
- **Right-click** a tab, timer, or reminder for more options, such as the player's sleep timer.

### Keyboard navigation

Click the expanded island first, then use these keys:

| Key | What it does |
| :--- | :--- |
| Tab and Shift + Tab | Move to the next or previous button |
| Arrow keys | Adjust the selected slider, or move between buttons |
| Space or Enter | Press the selected button |
| Page Up and Page Down | Switch tabs |
| Esc | Go back |

![Going through the player with the Tab key, the arrow keys, and Space](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/keyboard.webp)

## Tabs

![Switching between the tabs](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/tabs.webp)

### Clock

The time and date, with up to three other time zones.

![The clock tab with the time in Tokyo and London](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/clock.png)

### Media

Play, pause, skip, seek, shuffle, repeat, change the volume, or switch sound outputs.

- Click the album art to open the app that's playing.
- Hover over the app icon on the album art to switch to another app.
- If the song has lyrics, open them with the button in the player. If they're synced, click a line to jump to it.

![The player, with its lyrics opening and closing](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/media.webp)

### Calendar

The current month, with your upcoming reminders next to it.

![The calendar with reminders](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/calendar.png)

### Weather

Current conditions and the forecast for the next few hours. Separate pages cover precipitation, wind, UV, humidity, visibility, and pressure.

![Going through the weather pages](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/weather-pages.webp)

### Quick toggles

Wi-Fi, Bluetooth, microphone, and sound, with sliders for brightness and volume.

![Turning off Wi-Fi, muting the sound, and changing the brightness](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/quick-toggles.webp)

### Control centre

A timer, a stopwatch, and reminders, plus shortcuts for screenshots and Calculator.

| Control centre | Timer |
| :---: | :---: |
| ![The control centre with a running timer](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/control-centre.png) | ![Setting, starting, pausing, and cancelling a timer](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/timer.webp) |

| Stopwatch | Reminders |
| :---: | :---: |
| ![Running the stopwatch and adding laps](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/stopwatch.webp) | ![The list of reminders](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/reminders.png) |

### System

CPU, GPU, memory, disk, and network usage, and battery.

![Going through the system pages](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/system-pages.webp)

## Alerts

- **Windows notifications**: click one to open its app.
- **Reminders and timers**: these stay on screen until you respond.
- **Battery**: low, charging, fully charged, and low power mode.
- **Devices**: a new sound output, or a Bluetooth or USB device connecting.
- **Caps Lock, Do Not Disturb, and airplane mode**: when one turns on or off.

![Alerts arriving one after another](https://raw.githubusercontent.com/brrianlai/Dynamic-Islet/main/docs/images/alerts.webp)

To dismiss an alert, drag it to the edge of the screen. You can turn off any type except reminders and timers, and choose how long the rest stay on screen.

**To see Windows notifications**, go to **Settings > Privacy & security > Notifications** in Windows and turn on **Let apps access your notifications**.

**In Do Not Disturb**, notifications are hidden, and reminders and timers are silent.

## Customization

You can change these in the mod's settings:

- **Position and size**: top or bottom of the screen, centred or in a corner, on any monitor.
- **Tabs**: reorder them, or turn off the ones you don't use. Reminders don't go off while the control centre is off.
- **Collapsed island**: show or hide the date, weather, battery, seconds, lyrics, and song title.
- **Music and lyrics**: ignore certain apps, expand the player when the song changes, or adjust the lyrics' timing.
- **Weather**: set your city, choose actual or "feels like" temperatures, and pick which pages to show.
- **Timers and reminders**: choose their sounds, volume, and snooze length.
- **Formats**: 12 or 24-hour time, the date formats, the first day of the week, and metric or imperial units.
- **Appearance**: font, animation speed, and frame rate.
- **Hiding**: hide the island in full screen, in certain apps, or with a keyboard shortcut.

## Privacy

There's no telemetry. The island connects to two online services, which can see your IP address:

| Service | What's sent | When | How to turn it off |
| :--- | :--- | :--- | :--- |
| wttr.in | Your city, if you've set one. Otherwise, it estimates your location from your IP address. | About every 15 minutes | Turn off **Show weather** |
| lrclib.net | The song's title, artist, album, and length | When it needs lyrics for a song | Under **Lyrics**, turn off **Show on collapsed island** and **Show lyrics button in the player** |

## Credits

- The original mod is by Himanshu ([devcode90](https://github.com/devcode90)), MIT licence, plus other contributors.
- Icons are from [Fluent UI System Icons](https://github.com/microsoft/fluentui-system-icons), MIT licence, copyright (c) Microsoft Corporation.
- Weather is from [wttr.in](https://wttr.in), and lyrics are from [LRCLIB](https://lrclib.net).
