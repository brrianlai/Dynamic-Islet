# Architecture

The mod is one file when Windhawk compiles it and many files when you work on it. This page says how the many are arranged and why.

## Building

`build/build.py` stitches `src/` together in the order of `build/manifest.txt` and writes `dist/`. There are no headers: each file uses only what comes before it.

| Command | What it does |
|---|---|
| `python build/build.py` | writes `dist/` |
| `python build/build.py --check` | compiles and links it for x86, x64, and ARM64, and checks the rules below |
| `python build/build.py --install` | installs it in Windhawk over the version there, without optimization: much quicker to compile, but slower to run. With `--testing`, it installs the test build |
| `python build/build.py --test` | runs the tests in `tests/`. With `--quick`, only those that need no screen, with `--x86` as 32-bit programs, with `--times` a list of the slowest parts at the end, and with names after it (`--test clicks loop`) only those |
| `python build/build.py --shots` | draws the pictures in `tests/shots`: once on a new PC, before changing anything. After that, it lists the ones that look different, with before and after, and keeps none; `--shots NAME` keeps those named, `"alert_*"` too |
| `python build/build.py --readmes` | draws the pictures in `docs/images` again, for the readmes. The animations need ffmpeg. With names, such as `--readmes tabs weather-pages`, only those |
| `python build/build.py --fuzz 60` | feeds the lyrics and weather parsers made-up input, 60 seconds each |

`mod/settings.yaml` is the only list of the settings. A note at the end of each line (`#> toolVolume 0..100`) says which field it becomes, and `build/settings.py` makes the struct, its defaults, and the code that reads it. The build stops if a setting has no note. The few that need more, such as the other time zones, are marked `by hand` and read in `src/core/settings_load.cpp`. The right-click menu can pick over a few of them, such as the screen, the size, and the units. `PickedOver` there keeps such a pick until its setting is changed, and `Settings::own` has what Windhawk itself says. Which weather and system pages show is only in that menu (`PickPages`).

Indent `src/` with tabs at four columns, and changed blocks in `tests/` too. Keep alignment spaces. The build recognizes test-only markers indented with tabs or spaces. Check and test runs verify that every source and both generated settings fragments occur once in the manifest. Compilation checks dependency order.

A malformed saved menu value leaves the Windhawk setting in place. Weather, System, and Calendar share their hits: the pages come first, and a `PageHit` is a button of their heading or a place on a graph, which is only pointed at. System converts hits to pages before changing selection. Its overview is page zero and each detail page is one above its statistic index. Menu rows carry callbacks. Windows hotkey IDs use the scoped `Shortcut` type at dispatch.

## One state

`AppState` (`src/core/model.cpp`) holds everything the mod knows about the world: what is playing, the weather, the alerts, the timer. Each feature owns a part of it.

1. Something happens. A background task calls `PostEvent`, from any thread. A click calls `Send`, on the window thread, which applies the event at once.
2. `Reducer::Apply` changes the state. It is the only code that does. It calls nothing in Windows and gets the time as an argument, so tests run it as it is.
3. The window thread publishes an immutable copy. Everyone else reads that copy from `CurrentState()`, so nobody sees half a change. Only the parts that were edited are copied.
4. What has to happen outside the state (skip a song, play a sound, save the reminders) comes back from `Apply` as an `Effect`. `RunEffect` in `src/core/effects.cpp` does it.

Only the store accesses mutable `StateStore::app` directly. Window-thread readers may borrow a const reference from `StateStore::OnWindowThread()` until the next event. Workers retain a snapshot from `CurrentState()`. The build flags direct references to the mutable object outside the store. In reducer and event files it flags direct event dispatch, effect execution, task launches, work queue posts and Windhawk writes. Review helpers for indirect side effects.

`Pending` (`src/core/pending.cpp`) is for a value the island asks Windows to change. It shows what was asked for at once, and goes back to what Windows says if nothing comes of it.

`g_store` holds how the island is shown rather than what is true: expanded or not, the open tab, what the pointer is on, what can be clicked. A feature's own part of that is its `g_ui`. It belongs to the window thread. A `Drawn` field asks for a frame when it changes; the few that other threads read as well are `Watched`. In the test build, using a `Drawn` one from another thread is counted, and the loop tests fail on it.

What the island shows is decided once in each pass of the loop, in its own `Scene`. Once a frame of it is on the screen, `Renderer::PublishFrame` publishes the pills (`g_onIsland` in `src/core/activities.cpp`), their place, the open page, and the click areas together. A frame that couldn't be shown changes none of them, and `ForgetFrame` clears them when the window is hidden. Clicks, the cursor, and the menus go by these, so they are about what is on the screen. The sound's waveform changes with every audio packet, so it stays outside the state, in `g_bands`.

## Modules

A feature lives in one folder and one namespace:

| Module | What it is |
|---|---|
| `alerts` | notifications, battery, Bluetooth, USB, Caps Lock, Num Lock, Do Not Disturb, airplane mode, output changes, and pausing all of these |
| `clock` | the clock and calendar tabs. The calendar asks the renderer for the next reminders, which `tools` draws |
| `devices` | the quick toggles and the brightness |
| `lyrics` | looking them up, keeping them, and timing and drawing them |
| `media` | the player, its pill, and the choice of source |
| `system` | CPU, GPU, memory, disk, network, and battery usage |
| `tools` | the timer, stopwatch, and reminders |
| `weather` | the forecast and its tab |

Most have the same files:

- `state.cpp`: its part of `AppState`, its events, and its effects.
- `events.cpp`: an `Apply` for each event. Its `Event` is joined into `StateEvent` in `src/core/reducer.cpp`.
- `view.cpp`: the drawing. `tools` has a file for each page instead, over the shared controls in `tool_kit.cpp`. In `media`, the timeline is on its own in `timeline.cpp`, and `player_parts.cpp` has what the parts of the player share.
- `module.cpp`: its activities and tabs, and `Start` if it has a task.

A module reads another one through the state (`state.weather->temperature`) and never says its namespace. `--check` and `--test` stop on a line that does. One may, one way only: the player draws the lyrics (`USES` in `build/build.py`).

The other folders are shared: `core`, `ui`, `render`, `island`, `window`, `input`, `menus`, `audio`, `platform`, `net`, and `util`. `activities` has the idle strip, which is the clock and the weather together. Code that two modules need belongs in one of these, such as the dates in `src/util/dates.cpp`, which the calendar and the reminders share.

### Adding something

An activity is what the collapsed island can be, and a tab is a page of the expanded one. `src/core/providers.cpp` has the two interfaces. An `ActivityProvider` says when it is active, how pressing it is, how big its pill is, and how to draw it, and can answer a click. A `TabProvider` has a name, whether it is enabled, how to draw it, and its part of the right-click menu. Creating the object registers it.

- An activity: the object in its module, its name in `IslandKind`.
- A tab: the same with `Tab` and `kTabCount`.
- A module: the folder, its files in `build/manifest.txt`, its name in `MODULES` in `build/build.py`, its part in `AppState`.

### Where to make changes

- `src/tools/forms.cpp` holds what is typed in. The numbers and the name of a new timer are the timer's own: `KeepTimer` hands on what is typed or turned at once, and `FollowTimer` shows what changes it from elsewhere. A reminder is written in `g_editor`, which stays while another page shows. `reminder_editor.cpp` opens and saves it, and has its pull-downs and what its Date & time page does, and `form_keys.cpp` has the keys for all of these. `editor_card.cpp` draws the row it is written in and `when_view.cpp` that page. `reminder_times.cpp` puts reminders in order and their times in words. In the same folder, `field_view.cpp` draws a line of text that is typed in, `length_wheels.cpp` the numbers of a new timer, `play_pause.cpp` the arrow that turns into pause, `tool_at.cpp` says which tool or alert is at a point, for clicks, hovering, and the right-click menu, `clicks.cpp` handles button actions, `menu.cpp` builds the menus and `shortcut_keys.cpp` manages keyboard shortcuts.
- In `src/alerts`, `battery.cpp` follows power changes and `battery_view.cpp` draws battery warnings and charging alerts. Battery and status events have separate state and providers. `TakePlace` in `events.cpp` says which alert a new one replaces. A low battery warning is never replaced by the others: it waits under them, and while the island is open.
- `NotificationSubscriptions` in `src/alerts/notifications.cpp` owns the three Windows subscriptions for the lifetime of the app. `wnf.cpp` releases each handle automatically. `do_not_disturb.cpp` reads the initial profile and watches for changes. The notification reader polls more often when neither the listener nor Windows reports arrivals reliably.
- The timer and the stopwatch outlive a restart. `Reducer::Apply` for the tools asks for `SaveClocks` whenever they change, and `LoadClocks` in `src/tools/tools.cpp` reads them back. Their own clock begins anew with Windows, so `BothClocks` in `events.cpp` turns its times into Unix ones and back.
- `Sampler` in `src/system/stats.cpp` reads the busiest drive only. `BusiestDrive` keeps the one that shows until another is clearly busier.
- `src/core/time_zones.cpp` resolves zones and converts times. `src/ui/time_format.cpp` formats the dates and times that appear on the island.
- `src/weather/sun.cpp` works out the sun's position and the time of day. `conditions.cpp` describes the weather. `card.cpp` has what a page shows, as `View::BuildCard` prepares it (`SunView` for the sun's, which has a whole day and not the next hours), and the parts that move: `BigFigure`, `BendingGraph`, and the arrow that asks again.

## Drawing

- A button is filled with `FillButton` in `canvas.cpp`, which adds its border, also where the fill only comes with the pointer. Cards and rows use `FillRound`.
- Views take their colors, sizes, and springs from the kit: `src/ui/tokens.cpp`, `src/ui/island_ui.cpp`. `--check` and `--test` stop on a color made in a view.
- Icons and weather symbols are path data, which `src/ui/svg_path.cpp` turns into shapes.
- `Transformed` moves or scales what is drawn while it is alive, and `Fade` makes it fainter. `FadeOver` is for what takes the place of something that fades out: what both of them show doesn't dim on the way. `CutOut` leaves a gap in what is drawn, such as the one around a badge, and `SoftEnds` fades out the ends of a list or a long line. Nothing is hidden by painting black over it. They all put things back by themselves.
- `src/ui/layout.cpp` has `Box`, which strips can be cut from, and `Columns`, `Rows`, and `Cell`. The tabs lay themselves out on a card of 380 by 184, which `CardSpace` stretches over the island.
- `Animated` (`src/core/motion.cpp`) is a value that glides to where it is told. A view keeps its own as members and says where each should be. One that was off screen jumps into place.
- A button draws itself and adds its click area from the same box, so the two can't drift apart.
- `TextCache` (`src/ui/text_cache.cpp`) draws the island's text, and puts it on whole pixels once it rests. Windows fits letters to pixels anew at every size, so whatever scales text says how with `Zoomed`: words keep their size in a small zoom, as in alerts and turning tabs, and are outlines on their way to another size, as on the system pages. At every size they rest at, they are the usual letters.
- `GlidingTexts` (`src/ui/gliding_texts.cpp`) moves the words of a page that a setting rearranges, as on the clock and the calendar. A view says where each belongs, and whether a setting has changed.
- `RollingText` (`src/ui/rolling_text.cpp`) rolls a time over when a setting writes it in another way, such as 3 PM and 15:00. Any other change, such as the next minute, is there at once. For a status label, it can roll on every text change. A view that leaves out the shift only crossfades it, as the weather's texts do.
- `LargeNumber` (`src/ui/figures.cpp`) is the large number on the weather and system pages: it counts to the next one, and moves its decimals and unit.
- `PageHeading` (`src/render/page_heading.cpp`) is the heading of the weather and system tabs: the button beside the name, the grid of pages that it opens, and the arrows. `g_store.tabs.choosing` says that the grid is open. `HasPageGrid` says whether the tab has one now, and the loop closes it once it doesn't.
- A page that moves as it gives way to another is drawn inside `OnPage` (`src/render/canvas_hits.cpp`), as `TabStrip` and `PageTurn` do. The light on the button that Tab has reached is drawn last, and goes by that to move and fade with its page.
- `ReduceMotion()` follows Windows' "Animation effects". With those off, things fade but don't travel.

The renderer is a few layers, each in its own file in `src/render`:

- `gpu_surface.cpp` has the graphics device and the swap chain, `fonts.cpp` the fonts and how wide their texts are.
- `canvas.cpp` keeps brushes and layers between frames and draws the island's surface and shadow. `rounded_shapes.cpp` builds and caches the rounded paths. `canvas_hits.cpp` records click areas and keyboard outlines in the same coordinate system as the drawing. The area of a reminder or an alert's button carries its ID, so a click reaches the one that was showing.
- `bitmap_drawing.cpp` draws shared images. `cover_art.cpp` handles album art, its colors and the source badge.
- On that stand the parts that several views use: `glyphs.cpp` (icons), `scrolling_text.cpp` (long titles, and one song giving way to the next), `cover_art.cpp`, `wave_bars.cpp`, and `pill_slot.cpp` (how something comes and goes on the collapsed pill, and how one text there fades into another). `RenderCore` holds them, and the views reach them through it (`core_.cover_`).
- `renderer.cpp` sets a frame up and shows it. What is on the pills is in `island_pill.cpp`, `idle_strip.cpp`, `music_island.cpp` and `tab_strip.cpp`. When the whole island goes away or comes back, `Vanish` (`view_state.cpp`) fades and shrinks what is on it, whatever that is, so the views do nothing for it themselves.

`src/render/compositor.cpp` puts both windows on `Windows.UI.Composition`. What only moves, scales, or fades as a whole is animated by DWM itself, at the screen's rate: the menus, and the island as it dims while nobody is there (`Stage::FadeTo`). A finished picture between two pixels is a little soft, so what has text on it and is meant to be read meanwhile is drawn instead: the push when something arrives is one of the island's own springs. `Compose::Spring` takes the same numbers as the springs in `motion.cpp`; Windows' `Period` is one radian of the swing, so the response is divided by 2π (measured).

The island's size stays with the window thread. Its contents are laid out anew for every size, so an edge moved by DWM would run ahead of what is inside it. When the Size setting changes, `IslandSprings::Scale` takes the contents along, and the window stays as large as the larger of the two sizes until they arrive.

### Menus

`src/menus/menu.cpp` is the menu without any window: the items, where the panels go, the hover delays, and the keys. `menu_window.cpp` shows it. `OpenMenu(at, settings, build)` opens one; `build` returns the items, and is asked again after an item marked `stays`, such as everything with a tick (`MenuChoice`). It gets one copy of the settings each time and passes it along, so a menu never mixes two. What an item does reads the newest ones when it runs. No rows come or go while a menu is open. The words, the value, and the tick of a row are pictures of their own, so what changes can fade or roll by itself. The right-click menu has the open page's own items first, then the ones that are always there (`popups_and_context_menu.cpp`). Only a page's own actions have icons; lists of choices and submenus have none.

## Threads

There are three: drawing (which is also the window's), input, and audio capture. While the pointer is on the open island, every turn of the wheel on the PC passes through a hook there, so it can't share a thread with anything slow.

Everything else is a coroutine on Windows' thread pool (`src/core/tasks.cpp`) and holds no thread while it waits:

- `Task<T>` is a coroutine you `co_await`; `Tasks::Run` starts one that runs by itself.
- `Pause(ms)` waits, and says whether the mod is being unloaded.
- `Signal` wakes a waiting task: another song, another city, a new notification.
- `WorkQueue` does things in order. `g_slowWork` has whatever asks Windows or another program for something, and `g_playerWork` what asks a player. `g_audioWork` has the sound output, so that a player which doesn't answer never holds up the volume. Volume and mute requests, and Windows' reports about them, name their output by its ID. `AudioState::levelOf` is the output that the shown level is of, and a request meant for another one is dropped. A drag belongs to the output it began on, and ends when another one shows. `WatchedOutput` in `src/audio/output_device.cpp` owns the output that is followed, with its callback and registration. If Windows refuses to register it or to say what the volume is, the loop tries again. A command to a player names it the same way, by its app ID. A seek shows at once and is numbered: if the player refuses it, `SeekRefused` takes it out of the clock again, unless the player has said since where it is. `Tools::g_soundWork` plays the timer's and reminders' sounds, so that nothing holds up an alarm. A timer's alarm plays its sound again until the Timer alarm length setting is over, or until `Silence`. While it is on, a reminder makes no sound.

A task may continue on another thread after each `co_await`, so tasks keep nothing in thread-local storage and hold no lock across one. Unloading sets every signal, ends the web requests that are still out, and waits up to three seconds.

The lifecycle thread owns the worker handles and the stop event. Workers borrow the event until all threads have joined. Each Bluetooth transport and the USB watcher own their event revokers inside their tasks. Shutdown wakes those tasks so they revoke handlers and stop watching before the COM apartment is released. Callbacks capture no task locals. Once shutdown begins the queues reject late work. On timeout the tool process exits with busy resources still held.

Every web request goes through `HttpGet` (`src/net/http.cpp`), which asks for nothing while "Block network access" is on. Turning it on ends the requests that are still out. The setting also turns the weather and the lyrics off as it is read (`ApplyNetworkBlock`), so nothing else needs to know about it.

## Doing nothing

At rest, the mod draws nothing.

- `DecideExpansion` in `src/island/hover.cpp` combines hover, click, shortcut and pin state. Keyboard focus can move to a menu while the shortcut keeps the island open. Losing focus to another app ends shortcut expansion (if Windows never handed it over, another app coming to the front does) while leaving other opening reasons and visibility alone. Visibility still determines whether the island can appear.
- `FrontFacts` in `src/island/visibility.cpp` keeps three things about the app in front apart: it covers the screen, it is on the list of apps to hide for, and the setting to hide for full-screen apps is on. `MakesWay` puts them together. `DecideShowing` says whether the island may show there. Over such an app, the hide/show shortcut brings the island up or sets its pin aside, until another window is in front. `OutOfSight` is for what any thread may ask: whether nobody would see it, over such an app or with the screen off. `UpdatesCanWait` goes by that too.
- `src/island/placement.cpp` handles monitor selection, position, offsets and display scaling.
- `src/island/loop.cpp` is the window thread's loop, and the only place that decides what shows and whether the island goes in front of other windows. Only when there is a message, an event, a moving pointer, or a deadline does it work out what to show, and it draws only if that looks different. At rest it only looks where the pointer is, less often the further away that is (`PointerWaitMs`).
- What it decides sits next to it in small pieces without Windows calls: whether the pointer means it (`hover.cpp`), whether the island shows over a full-screen app, while nobody is there, or once it is hidden by hand (`visibility.cpp`), its size (`springs.cpp`), and when to draw (`frame_clock.cpp`).
- Publishing the state and writing a `Watched` field ask for a frame by themselves. Draw code says what it needs next: `KeepAnimating()` while something moves, `KeepAnimatingGently()` for small, slow things such as the waveform, `KeepAnimatingSlowly()` for that on the collapsed island (`Animated::Drift()` is a spring at the gentle pace), and `DrawAgainAt(when)` for a picture that changes at a known time, such as a clock.
- What ends by itself, such as an alert or a click that nobody answers, is over at a known time. `Reducer::NextExpiry` says when, and the loop wakes for it.
- Nobody has used the mouse or keyboard for as long as the settings say: the island dims, or its window is gone as for a full-screen app, and only an alert brings it up. While something is typed on it, it only dims, and with the pointer on the open island, it does neither. The loop then looks ten times a second whether somebody is back (`src/platform/last_input.cpp`).
- With the display off, the loop sleeps until it is back on, or until a timer or reminder is due.
- Windows says when to look at something again (`LookAgain`, `src/platform/watchers.cpp`): the window in front, the monitors, a device, the battery. A slow check stands behind each one, in case it doesn't.

## Tests

- The pure parts have unit tests: the reducer, the timer and reminders, whose music is shown, which window the cover opens, the island's size, and when it shows.
- `tests/shots_test.cpp` draws the pills, tabs, and tools with Windows' software renderer at a fixed date and compares them with `tests/shots`. They depend on Windows' fonts and language, so they aren't in git: each PC draws its own with `--shots`.
- `tests/motion_test.cpp` plays each transition picture by picture, also with another pick half way, and stops on one that changes far more than those around it (`MovesEvenly`). With `ISLAND_FRAMES` set to a folder, it leaves the pictures there. What it shares with the pictures is in `tests/scene.cpp`.
- `tests/daylight_test.cpp` has reminders around a daylight saving change, in a zone and at times of its own (`tests/pacific_zone.cpp`).
- `tests/clicks_test.cpp`, with the files in `tests/clicks/`, draws the island on a desktop of its own and clicks through it. The clock stands still there, as in the pictures (`tests/fixed_clock.cpp`). What the menu picks is kept for the run (`tests/fake_storage.cpp`), as Windhawk would. Its first part draws with the graphics card, the others with Windows' software renderer, so they don't wait for each other.
- `tests/loop_test.cpp` runs the loop on a desktop nobody sees and counts its frames: none at rest or with a paused player open, one a second for a running timer. Its clock begins every test with a whole minute, so that none sees one end. It counts how often the loop wakes too, and `--wakes` shows both. It also starts itself once more as another app, to see which window is in front.
- `tests/random_test.cpp` clicks, drags, types, opens menus, and sends alerts, songs, and settings in an order drawn by lot, with the compiler's checks for bad indexes and arithmetic on. Afterward, the island has to be collapsed and at rest. `--seed=` and `--seconds=` go to the program itself.
- `--test --quick` leaves out the last five. They need a desktop, a graphics device, or this PC's fonts, which a build server may not have. The display has to be on for them. The loop tests run once the others are done, as they count frames.
- What the compiler makes of a test is kept in `%TEMP%\island-built` for three days, so a test whose sources are still the same starts at once. The sources most tests share are compiled ahead there too, in the steps `STAGES` in `build/build.py` lists. Tests with a clock of their own set `GpuSurface::refreshes` to 0, and then no frame waits for the screen.
- The fuzzers run with libc++ checking every index and clang the arithmetic. AddressSanitizer doesn't start in this toolchain on current Windows. `tests/fuzz/seeds` has the examples they start from.
