// What the closed island shows, and how it comes and goes.
// What the battery page says, and the color of it.
void TheBatteryPageSaysWhatItIsDoing() {
    const auto page = [](System::Readings r) {
        r.valid = true;
        return System::View::Describe(r)[System::kBattery];
    };
    const auto same = [](const D2D1_COLOR_F& a, const D2D1_COLOR_F& b) { return a.r == b.r && a.g == b.g && a.b == b.b; };
    const auto use = page({.battery = 76, .batterySecondsLeft = 3 * 3600 + 1200});
    CHECK(use.above == L"On battery" && use.note == L"3h 20m left" && same(use.color, SystemColor::kGreen));
    CHECK(page({.battery = 76, .batterySecondsLeft = 7200}).note == L"2h left");
    CHECK(page({.battery = 76}).note == L"On battery" && page({.battery = 76}).above.empty());   // Windows doesn't know yet
    const auto saver = page({.battery = 18, .saver = true, .batterySecondsLeft = 2400});
    CHECK(saver.above == L"Low power mode" && saver.note == L"40m left" && same(saver.color, SystemColor::kYellow));
    CHECK(same(page({.battery = 18}).color, SystemColor::kRed));
    CHECK(page({.battery = 18, .plugged = true, .charging = true}).note == L"Charging" && same(page({.battery = 18, .plugged = true}).color, SystemColor::kGreen));
    CHECK(page({.battery = 80, .plugged = true}).note == L"Plugged in");   // held at a limit
    CHECK(page({.battery = 100, .plugged = true}).note == L"Charged");
}

void TheBatteryShowsOnTheClosedIsland() {
    AppState state;
    Settings& settings = g_testSettings;   // what Draw uses
    const Settings usual = settings;
    float before = 0.0f, room = 0.0f, step = 0.0f;   // the most that the room for the battery changes by in a tenth of a second
    const auto width = [&] {
        for (int i = 0; i < 40; ++i) {
            g_testNow += 1.0 / 60.0;
            Draw(state, ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}), std::nullopt);
            const IdleStripMetrics now = g_testRenderer->idle_.Measure(state, settings, g_testNow);
            before = now.totalWidth;
            step = std::max(step, std::fabs(now.batteryShown - std::exchange(room, now.batteryShown)));
        }
        return before;
    };
    const float without = width();
    settings.batteryInPill = PillBattery::On;
    CHECK(width() == without);   // there is none
    state.alerts.Edit().battery.percent = 100;
    CHECK(width() > without + 40.0f);
    settings.batteryInPill = PillBattery::Charging;
    CHECK(width() == without && !g_testRenderer->idle_.battery_);
    step = 0.0f;
    state.alerts.Edit().battery.plugged = true;
    const float with = width();
    CHECK(with > without + 40.0f && g_testRenderer->idle_.battery_);
    state.alerts.Edit().battery.plugged = false;
    const float after = width();
    CHECK(after == without && step > 0.0f && step < 0.8f);   // the clock makes room, and takes it back, without a jump
    settings = usual;
}

// Turned on, the pill widens first, and then the battery fades in over several frames. Turned off, it is gone before the pill
// closes over it.
void TheBatteryFadesInOnTheClosedIsland() {
    AppState state;
    state.alerts.Edit().battery.percent = 76;
    Settings& settings = g_testSettings;
    const Settings usual = settings;
    settings.batteryInPill = PillBattery::Off;
    IslandSprings springs;
    IdleStrip& idle = g_testRenderer->idle_;
    const auto step = [&] {
        g_testNow += 1.0 / 60.0;
        const Activity pill = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow});
        springs.Aim({pill.width, pill.height}, std::nullopt, SizeScale(settings));
        springs.Step(1.0f / 60.0f);
        g_testRenderer->Render(state, settings, pill, std::nullopt, 0.0f, springs.Size().width, springs.Size().height, false, false, g_testNow);
        return idle.batterySlot_.seen.value;
    };
    for (int i = 0; i < 90; ++i) step();
    for (const bool on : {true, false}) {
        settings.batteryInPill = on ? PillBattery::On : PillBattery::Off;
        float most = 0.0f, before = on ? 0.0f : 1.0f;
        for (int i = 0; i < 90; ++i) {
            const float seen = step();
            most = std::max(most, std::fabs(seen - std::exchange(before, seen)));
        }
        CHECK(before == (on ? 1.0f : 0.0f) && most < 0.1f);
        CHECK(static_cast<bool>(idle.battery_) == on);
    }
    settings = usual;
}

// So does the date, on either side of the clock. From one to the other, it goes and comes, and nothing in the pill jumps.
void TheDateComesAndGoesOnTheClosedIsland() {
    AppState state;
    Settings& settings = g_testSettings;
    const Settings usual = settings;
    settings.batteryInPill = PillBattery::On, settings.pillDateFormat = L"ddd, MMM d";
    state.alerts.Edit().battery.percent = 76;
    IslandSprings springs;
    IdleStrip& idle = g_testRenderer->idle_;
    float width = 0.0f;
    const auto step = [&] {
        g_testNow += 1.0 / 60.0;
        const Activity pill = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow});
        width = pill.width / SizeScale(settings);
        springs.Aim({pill.width, pill.height}, std::nullopt, SizeScale(settings));
        springs.Step(1.0f / 60.0f);
        g_testRenderer->Render(state, settings, pill, std::nullopt, 0.0f, springs.Size().width, springs.Size().height, false, false, g_testNow);
    };
    const auto settle = [&](PillDate where) {
        settings.dateInPill = where;
        float before[2] = {idle.dateSlots_[0].shown, idle.dateSlots_[1].shown}, most = 0.0f;
        for (int i = 0; i < 120; ++i) {
            step();
            for (int side = 0; side < 2; ++side) most = std::max(most, std::fabs(idle.dateSlots_[side].shown - std::exchange(before[side], idle.dateSlots_[side].shown)));
        }
        CHECK(most < 0.4f);   // it is gone in a few frames, but not in one
        CHECK(before[0] == (where == PillDate::Before ? 1.0f : 0.0f) && before[1] == (where == PillDate::After ? 1.0f : 0.0f));
        return width;
    };
    const float without = settle(PillDate::Off), with = settle(PillDate::Before);
    CHECK(with > without + 40.0f && settle(PillDate::After) == with && settle(PillDate::Before) == with);
    settings.batteryInPill = PillBattery::Off;   // with nothing after it
    const float alone = settle(PillDate::Off);
    CHECK(settle(PillDate::Before) > alone && settle(PillDate::After) > alone && settle(PillDate::Off) == alone && settle(PillDate::After) > alone);
    for (int i = 0; i < 4; ++i) settings.dateInPill = PillDate::Before, step();   // and back, halfway
    settle(PillDate::After);
    settings.batteryInPill = PillBattery::On;
    settle(PillDate::Before);
    // Another color fades in, and is turned around halfway.
    float whitest = 0.0f, step1 = 0.0f, last = idle.dateWhite_;
    const auto color = [&](bool white, int frames) {
        settings.pillDateWhite = white;
        for (int i = 0; i < frames; ++i) step(), step1 = std::max(step1, std::fabs(idle.dateWhite_ - std::exchange(last, idle.dateWhite_.value))), whitest = std::max(whitest, last);
    };
    CHECK(last == 0.0f);
    color(true, 8);
    CHECK(last > 0.1f && last < 0.95f);
    color(false, 90);
    CHECK(last == 0.0f && whitest < 1.0f);
    color(true, 90);
    CHECK(last == 1.0f && step1 < 0.2f);
    color(false, 90);
    settings.pillDateFormat = L"M/d";   // another format, while it shows
    CHECK(settle(PillDate::Before) < with - 10.0f && idle.date_.before != idle.date_.text);
    settings.pillDateFormat = L"dddd, MMMM d, yyyy, dddd, MMMM d, yyyy, dddd, MMMM d, yyyy";   // more than there is room for
    settings.dateInPill = PillDate::Before;
    for (int i = 0; i < 120; ++i) step();
    CHECK(idle.dateSlots_[0].shown == 0.0f && width == without);
    settings.pillDateFormat.clear();
    CHECK(settle(PillDate::Before) > without + 40.0f && settle(PillDate::Off) == without);
    // While media plays, it is not on the pill, no more than the weather is.
    state.media.Edit().available = true, state.media.Edit().title = L"Song", state.media.Edit().playing.reported = true;
    const auto music = [&] { return ActivityForKind(IslandKind::Media, {*g_testRenderer, state, settings, g_testNow}).width; };
    const float song = music();
    settings.dateInPill = PillDate::Before;
    CHECK(music() == song);
    settings = usual;
}

// The pill grows for everything at once, also wider than the open island.
void TheClosedIslandHasRoomForEverything() {
    AppState state;
    Settings settings = g_testSettings;
    settings.weather = settings.weatherInPill = settings.weatherRainNote = settings.amPmCollapsed = settings.secondsCollapsed = true;
    settings.batteryInPill = PillBattery::On;
    state.alerts.Edit().battery.percent = 100;
    Weather::Snapshot& w = state.weather.Edit();
    w.hasData = true, w.temperature = {-22.0f}, w.lastUpdated = g_testNow;
    w.hours[0] = {.minutes = Weather::MinutesNow(w.utcOffsetMin) + 60, .chanceSnow = 90};
    w.hourCount = 1;
    IdleStrip& idle = g_testRenderer->idle_;
    for (const wchar_t* format : {L"", L"dddd, MMMM d, yyyy"}) for (const PillDate where : {PillDate::Before, PillDate::After}) {
        settings.pillDateFormat = format, settings.dateInPill = where;
        for (int i = 0; i < 180; ++i) {
            g_testNow += 1.0 / 60.0;
            const Activity pill = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow});
            g_testRenderer->Render(state, settings, pill, std::nullopt, 0.0f, pill.width, pill.height, false, false, g_testNow);
        }
        const IdleStripMetrics m = idle.Measure(state, settings, g_testNow);
        CHECK(idle.dateSlots_[where == PillDate::After].shown == 1.0f && idle.weatherSlot_.shown == 1.0f && idle.rainSlot_.shown == 1.0f && idle.batterySlot_.shown == 1.0f);
        const float all = 2.0f * IdleStripLayout::kPadX + m.clockWidth + IdleStripLayout::kDateGap + m.dateWidth + 3.0f * IdleStripLayout::kGap + m.weatherWidth + m.rainWidth + m.batteryWidth;
        CHECK(m.totalWidth >= all && m.totalWidth < all + 2.1f);
    }
}

// With seconds, only the digits change from one to the next: the clock is as wide and as large, also with a 1 or a 7 in it.
void TickingClocksStayInPlace() {
    Settings settings = g_testSettings;
    settings.clockFollowSystem = settings.use24HourClock = false;
    settings.amPmCollapsed = settings.amPmExpanded = settings.secondsCollapsed = settings.secondsExpanded = true;
    IDWriteTextFormat* pill = g_testRenderer->idleTextFormat_.Get();
    const auto seen = [](const std::wstring& text, float larger) {
        for (const auto& [key, entry] : TextCache::g_layouts) {
            if (key.text != text || key.size < larger || entry.usedAt != TextCache::g_frame) continue;
            DWRITE_TEXT_METRICS m{};
            entry.layout->GetMetrics(&m);
            return std::pair(key.size, m.width);
        }
        return std::pair(0.0f, 0.0f);
    };
    std::pair<float, float> big;
    float small = 0.0f;
    for (WORD second = 0; second < 60; ++second) {
        const SYSTEMTIME at{.wYear = 2026, .wMonth = 7, .wDay = 14, .wHour = 11, .wMinute = 17, .wSecond = second};
        TextCache::g_layouts.clear();
        g_testRenderer->target_->BeginDraw();
        g_testRenderer->clock_.Draw(D2D1::RectF(0.0f, 0.0f, 380.0f, 184.0f), settings, at);
        g_testRenderer->target_->EndDraw();
        const auto now = seen(ExpandedTime(at, settings), 30.0f);
        if (second == 0) big = now;
        CHECK(now.second > 100.0f && now.first == big.first && std::fabs(now.second - big.second) < 0.05f);
        Fonts::TextWidthCache fresh, room;
        const std::wstring text = CollapsedTime(at, settings);
        const float width = g_testRenderer->MeasureTextWidthCached(text, pill, fresh, true);
        if (second == 0) small = width;
        CHECK(width > 30.0f && std::fabs(width - small) < 0.05f);
        CHECK(width <= g_testRenderer->MeasureTextWidthCached(WidestDigitForm(text), pill, room, true) + 0.05f);   // it has the room
    }
}

void TheCollapsedClockCanGoWithoutTheWeather() {
    AppState state;
    Settings with = g_testSettings, without = g_testSettings;
    with.weather = without.weather = true;
    without.weatherInPill = false;
    const auto measure = [&](const Settings& settings, double at) {   // as it is once nothing moves
        g_testRenderer->idle_.weatherSlot_.room.Forget(), g_testRenderer->idle_.rainSlot_.room.Forget();
        SkipFrame(), SkipFrame();
        g_frame.now += 1.0;
        return g_testRenderer->idle_.Measure(state, settings, at);
    };
    const IdleStripMetrics a = measure(with, g_testNow), b = measure(without, g_testNow);
    CHECK(a.weatherShown == 0.0f && a.totalWidth == b.totalWidth);   // nothing to show until it has loaded

    Weather::Snapshot& w = state.weather.Edit();
    w.hasData = true;
    w.lastUpdated = g_testNow;
    const IdleStripMetrics loaded = measure(with, g_testNow);
    CHECK(loaded.weatherShown == 1.0f && loaded.totalWidth > b.totalWidth && measure(without, g_testNow).weatherShown == 0.0f);

    // The note about rain has a switch of its own.
    w.hours[0] = {.minutes = Weather::MinutesNow(w.utcOffsetMin) + 60, .chanceRain = 90};
    w.hourCount = 1;
    CHECK(!g_testRenderer->weather_.RainAlertLabel(w, with, g_testNow).empty());
    CHECK(g_testRenderer->weather_.RainAlertLabel(w, without, g_testNow).empty());
    // It is beside the temperature, which stays where it is, and the pill is as wide at any time.
    const IdleStripMetrics rain = measure(with, g_testNow);
    CHECK(rain.weatherTempWidth == loaded.weatherTempWidth && rain.rainShown == 1.0f && rain.totalWidth > loaded.totalWidth + 60.0f);
    CHECK(measure(with, g_testNow + 7.0).totalWidth == rain.totalWidth);
    with.weatherRainNote = false;
    CHECK(g_testRenderer->weather_.RainAlertLabel(w, with, g_testNow).empty());
    CHECK(measure(with, g_testNow).weatherShown == 1.0f);   // the temperature stays
    // Not updated for an hour, it isn't there.
    w.lastUpdated = g_testNow - 3700.0;
    const IdleStripMetrics old = measure(with, g_testNow);
    CHECK(old.weatherShown == 0.0f && old.totalWidth == b.totalWidth);
}

// It fades in when it has loaded, but is simply there on an island that comes back.
void TheWeatherFadesIntoTheClosedPill() {
    AppState state;
    Settings settings = g_testSettings;
    settings.weather = settings.weatherInPill = true;
    const auto draw = [&](double after) {
        g_testNow += after;
        const Activity pill = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow});
        g_testRenderer->Render(state, settings, pill, std::nullopt, 0.0f, pill.width, pill.height, false, false, g_testNow);
        return g_testRenderer->idle_.weatherSlot_.seen.value;
    };
    for (int i = 0; i < 40; ++i) draw(0.05);   // until the page before it has gone
    CHECK(draw(0.02) == 0.0f);
    state.weather.Edit().hasData = true;
    state.weather.Edit().lastUpdated = g_testNow;
    float most = 0.0f, before = 0.0f;
    for (int i = 0; i < 90; ++i) {
        const float seen = draw(1.0 / 60.0);
        most = std::max(most, seen - std::exchange(before, seen));
    }
    CHECK(most > 0.0f && most < 0.1f);
    CHECK(draw(0.05) == 1.0f);
    CHECK(draw(5.0) == 1.0f);
    // It fades out again when it hasn't been updated for an hour, and comes back with the next reading.
    state.weather.Edit().lastUpdated = g_testNow - 3700.0;
    const float going = draw(0.02);
    CHECK(going > 0.5f && going < 1.0f);
    for (int i = 0; i < 30; ++i) draw(0.05);
    CHECK(draw(0.05) == 0.0f && g_testRenderer->idle_.weatherSlot_.room.value == 0.0f);
    state.weather.Edit().lastUpdated = g_testNow;
    for (int i = 0; i < 30; ++i) draw(0.05);
    CHECK(draw(0.05) == 1.0f);
}

// What leaves the closed pill fades in full, and the pill closes over it halfway through. All of them do so alike.
void WhatLeavesTheClosedPillFadesInFull() {
    enum { DateBefore, DateAfter, TheWeather, AnotherCity, TheRain, TheBattery, ClockBesideMusic, kAll };
    IdleStrip& strip = g_testRenderer->idle_;
    const auto seen = [&](int what) -> float {
        switch (what) {
            case DateBefore: case DateAfter: return strip.dateSlots_[what].shown;
            case TheRain: return strip.rainSlot_.shown;
            case TheBattery: return strip.batterySlot_.shown;
            case ClockBesideMusic: return g_testRenderer->media_.pillClock_.shown;
            default: return strip.weatherSlot_.shown;
        }
    };
    for (int what = 0; what < kAll; ++what) {
        AppState with;
        Settings on = g_testSettings;
        on.weather = true, on.weatherInPill = on.weatherRainNote = on.mediaPillClock = on.collapsedLyrics = false;
        on.dateInPill = PillDate::Off, on.batteryInPill = PillBattery::Off;
        Weather::Snapshot& w = with.weather.Edit();
        w.hasData = true, w.lastUpdated = g_testNow;
        w.hours[0] = {.minutes = Weather::MinutesNow(w.utcOffsetMin) + 60, .chanceRain = 90}, w.hourCount = 1;
        with.alerts.Edit().battery = {.percent = 76};
        Settings off = on;
        if (what == DateBefore || what == DateAfter) on.dateInPill = what == DateBefore ? PillDate::Before : PillDate::After;
        if (what == TheWeather || what == AnotherCity || what == TheRain) on.weatherInPill = true;
        if (what == TheRain) on.weatherRainNote = off.weatherInPill = true;
        if (what == TheBattery) on.batteryInPill = PillBattery::On;
        if (what == ClockBesideMusic) {
            on.mediaPillClock = true;
            Media::State& song = with.media.Edit();
            song.available = true, song.title = L"A Song", song.endTicks = 2000000000, song.songStartedAt = 0.0;
        }
        AppState without = with;
        if (what == AnotherCity) off = on, without.weather.Edit() = {};
        const IslandKind kind = what == ClockBesideMusic ? IslandKind::Media : IslandKind::Idle;
        IslandSprings springs;
        const auto frame = [&](bool there) {
            const Settings& settings = there ? on : off;
            const AppState& state = there ? with : without;
            const Activity pill = ActivityForKind(kind, {*g_testRenderer, state, settings, g_testNow});
            g_testNow += 1.0 / 60.0;
            springs.Aim({pill.width, pill.height}, std::nullopt, SizeScale(settings));
            springs.Step(1.0f / 60.0f);
            g_testRenderer->Render(state, settings, pill, std::nullopt, 0.0f, springs.Size().width, springs.Size().height, false, false, g_testNow);
        };
        for (const bool less : {false, true}) {
            g_reduceMotion = less;
            for (int i = 0; i < 90; ++i) frame(true);
            CHECK(seen(what) == 1.0f);
            g_testNow += 20.0;   // at rest, no frames are drawn, and it leaves no sooner for that
            const float wide = springs.Size().width;
            float before = 1.0f, most = 0.0f;
            int gone = 0, closes = 0;
            for (int i = 1; i <= 60; ++i) {
                frame(false);
                most = std::max(most, before - seen(what)), before = seen(what);
                if (!gone && before <= 0.01f) gone = i;
                if (!closes && springs.Size().width < wide - 0.5f) closes = i;
            }
            const bool faded = most < 0.16f && gone >= 12 && gone <= 15, closed = less ? closes >= gone - 1 && closes <= gone + 3 : closes >= 6 && closes <= 9;
            CHECK(faded && closed);
            if (!faded || !closed) std::printf("  %d, %d: steps of %.2f, gone after %d, closes at %d\n", what, less, most, gone, closes);
        }
        g_reduceMotion = false;
        // Called back and sent off on its way, it only turns round.
        for (int i = 0; i < 90; ++i) frame(true);
        float before = seen(what), most = 0.0f;
        bool there = true;
        for (const int frames : {5, 4, 9, 7, 12, 3, 20, 14, 8, 90}) {
            there = !there;
            for (int i = 0; i < frames; ++i) frame(there), most = std::max(most, std::fabs(seen(what) - std::exchange(before, seen(what))));
        }
        CHECK(there && most < 0.25f && seen(what) == 1.0f);
        if (most >= 0.25f) std::printf("  %d: turning round, steps of %.2f\n", what, most);
    }
}

// Dropped at once, as when there is no battery any more, it takes no room afterward either.
void WhatIsDroppedTakesNoRoom() {
    PillSlot slot;
    for (int i = 0; i < 60; ++i) BeginFrame(g_frame.now + 1.0 / 60.0), slot.Room(true), slot.Seen(1.0f);
    CHECK(slot.shown == 1.0f && slot.Takes() == 1.0f);
    slot.Gone();
    for (int i = 0; i < 5; ++i) {
        CHECK(slot.Room(false) == 0.0f && slot.Takes() == 0.0f);
        BeginFrame(g_frame.now + 1.0 / 60.0);
    }
}
// While the pill closes over the battery, an alert takes its place. What fades out under that goes on from where it was, and nothing of the
// battery is left when the clock is back.
void AnAlertComesWhileThePillCloses() {
    IdleStrip& strip = g_testRenderer->idle_;
    for (const IslandKind alert : {IslandKind::CapsLock, IslandKind::ToolAlert, IslandKind::Notification}) {
        for (const int comes : {3, 8, 10, 14}) {
            AppState state;
            state.alerts.Edit().battery = {.percent = 76};
            state.alerts.Edit().capsLock = {true, true, g_testNow, g_testNow, 1e9};
            state.alerts.Edit().notification = {.active = true, .app = L"Mail", .title = L"Hello", .shownAt = g_testNow, .expiresAt = 1e9};
            state.tools.Edit().alerts = {{false, 1, L"Reminder", L"Call the bank"}};
            Settings settings = g_testSettings;
            settings.weather = false, settings.dateInPill = PillDate::Off, settings.batteryInPill = PillBattery::On;
            IslandSprings springs;
            IslandKind kind = IslandKind::Idle;
            const auto frame = [&] {
                const Activity pill = ActivityForKind(kind, {*g_testRenderer, state, settings, g_testNow});
                g_testNow += 1.0 / 60.0;
                springs.Aim({pill.width, pill.height}, std::nullopt, SizeScale(settings));
                springs.Step(1.0f / 60.0f);
                g_testRenderer->Render(state, settings, pill, std::nullopt, 0.0f, springs.Size().width, springs.Size().height, false, false, g_testNow);
            };
            for (int i = 0; i < 90; ++i) frame();
            settings.batteryInPill = PillBattery::Off;
            float left = strip.left_, shown = strip.batterySlot_.shown, moves = 0.0f, fades = 0.0f;
            for (int i = 0; i < 60; ++i) {
                if (i == comes) kind = alert;
                frame();
                if (strip.clockSeen_.frame != g_frame.number) break;   // the alert covers it by now
                moves = std::max(moves, std::fabs(strip.left_ - std::exchange(left, strip.left_)));
                fades = std::max(fades, std::fabs(strip.batterySlot_.shown - std::exchange(shown, strip.batterySlot_.shown)));
            }
            CHECK(moves < 9.0f && fades < 0.16f);
            for (int i = 0; i < 40; ++i) frame();
            kind = IslandKind::Idle;
            for (int i = 0; i < 90; ++i) frame();
            CHECK(strip.batterySlot_.shown == 0.0f && strip.batterySlot_.room.value == 0.0f && !springs.Moving());
        }
    }
}

// The pill says "12°" and "Rain 3 PM" beside each other. Nothing in it hops as the rain comes, goes, or is due at another hour.
void TheRainOnThePillLeavesQuietly() {
    AppState state;
    Settings settings = g_testSettings;
    settings.weather = settings.weatherInPill = settings.weatherRainNote = true;
    Weather::Snapshot& w = state.weather.Edit();
    w.hasData = true, w.temperature = {12.0f}, w.utcOffsetMin = 0;
    const int nowMin = Weather::TimeThere(0).minutes;
    w.hourCount = 1, w.hours[0] = {.minutes = nowMin + 120, .code = 63, .chanceRain = 90};
    IslandSprings springs;
    IdleStrip& idle = g_testRenderer->idle_;
    const auto step = [&](IslandKind kind) {
        g_testNow += 1.0 / 120.0;
        w.lastUpdated = g_testNow;
        const Activity pill = ActivityForKind(kind, {*g_testRenderer, state, settings, g_testNow});
        springs.Aim({pill.width, pill.height}, std::nullopt, SizeScale(settings));
        springs.Step(1.0f / 120.0f);
        g_testRenderer->Render(state, settings, pill, std::nullopt, 0.0f, springs.Size().width, springs.Size().height, false, false, g_testNow);
        return idle.left_;
    };
    const auto quiet = [&](const char* what, int frames) {   // the furthest that the clock goes in one picture
        float last = step(IslandKind::Idle), most = 0.0f;
        bool seen = false;
        for (int i = 0; i < frames; ++i) {
            const float at = step(IslandKind::Idle);
            if (seen) most = std::max(most, std::fabs(at - last));   // in sight, not from where it was before an alert
            seen = seen || at != last;
            last = at;
        }
        CHECK(most < 5.0f);   // at its fastest the spring goes about 4 with both the weather and the rain
        if (most >= 5.0f) std::printf("  %s: %.1f px in one frame\n", what, most);
    };
    for (int i = 0; i < 240; ++i) step(IslandKind::Idle);
    CHECK(!idle.rain_.text.empty() && idle.weatherSlot_.shown == 1.0f && idle.rainSlot_.shown == 1.0f);
    const float wide = idle.Measure(state, settings, g_testNow).totalWidth;
    // It goes with the words that it had, and comes back.
    const std::wstring words = idle.rain_.text;
    settings.weatherRainNote = false;
    step(IslandKind::Idle);
    CHECK(idle.rain_.text == words && idle.rainSlot_.shown > 0.5f);
    quiet("the rain goes", 200);
    CHECK(idle.rainSlot_.shown == 0.0f && idle.weatherSlot_.shown == 1.0f && idle.Measure(state, settings, g_testNow).totalWidth < wide - 60.0f);
    settings.weatherRainNote = true;
    quiet("the rain comes", 200);
    CHECK(idle.rainSlot_.shown == 1.0f && idle.Measure(state, settings, g_testNow).totalWidth == wide);
    // It went while an alert was up, unseen: the next one still waits for the pill to widen.
    state.alerts.Edit().capsLock = {true, true, 1.0, 1.0, 1e9};
    settings.weatherRainNote = false;
    for (int i = 0; i < 100; ++i) step(IslandKind::CapsLock), idle.Measure(state, settings, g_testNow);
    CHECK(!idle.rainSlot_.here && idle.rainSlot_.shown == 0.0f);
    for (int i = 0; i < 100; ++i) step(IslandKind::Idle);
    settings.weatherRainNote = true;
    for (int i = 0; i < 12; ++i) step(IslandKind::Idle);
    CHECK(idle.rainSlot_.shown == 0.0f && idle.Measure(state, settings, g_testNow).rainShown > 0.0f);
    for (int i = 0; i < 200; ++i) step(IslandKind::Idle);
    CHECK(idle.rainSlot_.shown == 1.0f);
    // Another hour: the one text gives way to the other in its place.
    w.hours[0].minutes += 60;
    step(IslandKind::Idle);
    CHECK(idle.rain_.before == words && idle.rain_.text != words && idle.rain_.at > g_testNow - 0.1);
    quiet("another hour", 200);
    CHECK(idle.rainSlot_.shown == 1.0f);
    // Both go with the weather, and an alert that ends finds them there.
    settings.weatherInPill = false;
    quiet("the weather goes", 200);
    CHECK(idle.rainSlot_.shown == 0.0f && idle.weatherSlot_.shown == 0.0f);
    settings.weatherInPill = true;
    state.alerts.Edit().capsLock = {true, true, 1.0, 1.0, 1e9};
    for (int i = 0; i < 240; ++i) step(IslandKind::CapsLock);
    quiet("after an alert", 200);
    CHECK(idle.weatherSlot_.shown == 1.0f && idle.rainSlot_.shown == 1.0f);
}
// The timer's pill stays beside an alert. Only the one the pointer is on lifts.
void OnlyThePillUnderThePointerLifts() {
    AppState state;
    Reducer::Apply(state, Alerts::NotificationsArrived{{{.active = true, .app = L"Mail", .title = L"Alex", .body = L"See you at six?"}}}, g_testNow);
    Tools::StartTimer(Tools::ToolMs(60000), L"");
    state.tools = StateStore::app.tools;
    const PillContext c{*g_testRenderer, state, g_testSettings, g_testNow};
    const Activity note = ActivityForKind(IslandKind::Notification, c), timer = ActivityForKind(IslandKind::ToolLive, c, true);
    FrameChange change;
    const auto draw = [&](bool hover, bool beside) {
        g_testRenderer->besidePointed_ = beside;
        for (int i = 0; i < 60; ++i) {
            g_testNow += 0.02;
            g_testRenderer->Render(state, g_testSettings, note, timer, 1.0f, note.width, note.height, hover, false, g_testNow);
        }
    };
    const auto zooms = [&](float main, float side) {
        return std::fabs(g_testRenderer->mainLook_.zoom - main) < 0.002f && std::fabs(g_testRenderer->sideLook_.zoom - side) < 0.002f;
    };
    draw(false, false);
    CHECK(zooms(1.0f, 1.0f));
    draw(true, false);
    CHECK(zooms(1.025f, 1.0f));
    draw(true, true);
    CHECK(zooms(1.0f, 1.025f));
    draw(false, false);
    // The faint border shows on both, and is gone again when it is off.
    change.Step();
    g_testSettings.borderPx = 2;
    draw(false, false);
    CHECK(change.Step() > 1.0f);
    // To another thickness, the one that shows fades out first.
    g_testSettings.borderPx = 1;
    g_testNow += 0.02;
    g_testRenderer->Render(state, g_testSettings, note, timer, 1.0f, note.width, note.height, false, false, g_testNow);
    CHECK(g_testRenderer->borderWidth_ == std::floor(2.0f * ScreenScale()) && g_testRenderer->borderShown_.value < 1.0f);
    draw(false, false);
    CHECK(g_testRenderer->borderWidth_ == std::floor(ScreenScale()) && g_testRenderer->borderShown_.value == 1.0f);
    change.Step();
    g_testSettings.borderPx = 0;
    draw(false, false);
    CHECK(change.Step() > 1.0f && g_testRenderer->borderShown_.value == 0.0f);
    Tools::ResetTimer();
}

// Cleared, the small pill takes a moment to leave, and keeps its last look: the hand doesn't jump back to the top.
void TheHandsStayWhileTheirPillLeaves() {
    AppState state;
    const PillContext c{*g_testRenderer, state, g_testSettings, g_testNow};
    const auto draw = [&] { Draw(state, ActivityForKind(IslandKind::Idle, c), ActivityForKind(IslandKind::ToolLive, c, true)); };
    Tools::LiveView& live = g_testRenderer->tools_.live_;
    const auto points = [&](float at) { return std::fabs(live.BubbleOf(live.bubbleTool_).turn - at) < 0.02f; };
    GoToTab(Tab::Clock);
    Tools::StartTimer(Tools::ToolMs(60000), L"");
    ToolsNow().timer.endsAt = Tools::ToolClock::now() + Tools::ToolMs(20000);
    draw();
    CHECK(points(20.0f / 60.0f));
    Tools::ResetTimer();
    draw();
    CHECK(points(20.0f / 60.0f));
    Tools::ToggleStopwatch();
    ToolsNow().stopwatch.startedAt = Tools::ToolClock::now() - Tools::ToolMs(75000);
    draw();
    CHECK(points(0.25f));
    Tools::ToggleStopwatch();   // paused, it stays where it is
    draw();
    CHECK(points(0.25f));
    Tools::ClearStopwatch();
    draw();
    CHECK(points(0.25f));
}

// The system page has the battery's place before its first numbers are in, if there is a battery.
void TheBatteryHasItsPlaceFromTheStart() {
    for (const int percent : {-1, 60}) {
        AppState state;
        Settings settings = g_testSettings;
        settings.systemTab = true;
        state.alerts.Edit().battery.percent = percent;
        const Activity open = ActivityForKind(IslandKind::Idle, {*g_testRenderer, state, settings, g_testNow}, false, true);
        GoToTab(Tab::System);
        System::shown = 0;
        for (const bool valid : {false, true}) {
            if (valid) state.system.Edit() = {.valid = true, .cpu = 20, .battery = percent};
            for (int i = 0; i < 40; ++i) g_testNow += 0.02, g_testRenderer->Render(state, settings, open, std::nullopt, 0.0f, open.width, open.height, false, false, g_testNow);
            CHECK(std::ranges::count_if(g_store.hits.regions, [](const HitRegion& r) { return r.kind == HitKind::Stat && r.index >= System::kCells; }) == (percent < 0 ? 5 : 6));
        }
    }
}
