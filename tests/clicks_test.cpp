// Draws the island for real and clicks on it through its window procedure (see build/build.py --test).
// Runs on a desktop of its own, so nothing shows on the screen.
// The tests are in tests/clicks/, by theme. They are compiled with this file as one program (TOGETHER in build/build.py).

void TheTabsAndControls() {
    AnAlertCanBeAnswered(false);
    AnAlertCanBeAnswered(true);
    AClickBesideTheButtonsOpensThePage();
    ThePagesAnswerClicks();
    TheTogglesAnswerClicks();
    ASwipeLetsGoOfWhatItStartedOn();
    APressCanBeTakenBack();
    TheWheelTurnsInSteps();
    TheWheelKeepsItsWay();
    SideSwipesTurnTheTabs();
    TheWheelTurnsTheVolume();
    TheWheelTurnsTheSliders();
    WakingUpCountsOnce();
    TheRoundButtonKeepsItsReminderLit();
    ARowIsTheReminderItShowed();
    LowPowerModeAndALowBatteryAreOneAlert();
    TheBatteryPageSaysWhatItIsDoing();
    TheBatteryShowsOnTheClosedIsland();
    TheBatteryFadesInOnTheClosedIsland();
    TheDateComesAndGoesOnTheClosedIsland();
    TheClosedIslandHasRoomForEverything();
    TheTogglesAreThereAtOnce();
    AScreenWithoutBrightnessSaysSo();
    TheLightGoesWithItsButtonAsTheIslandCloses(), WhatIsOnItGoesWithTheIsland(), AnAlertMeetsAnIslandThatHides(), AnOpenIslandHides();
    TheBatteryStaysForItsAlert();
    ThePretendBatteryRaisesTheRealAlerts();
    UsbDevicesHaveOnePill();
    ALockKeyStaysPutWithAnimationsOff();
    ATabStaysPutWhileTheIslandOpens();
    TheLyricsHaveTheirOwnControls();
    NobodyIsLeftWithoutLyrics();
    AClickIsForTheSourceThatShowed();
    AClickIsForTheLyricLineThatShowed();
    TheLyricsCacheCanAlwaysBeCleared();
    TheWheelLeavesTheCalendar();
    BackReturnsToTheCalendar();
    AJumpSkipsTheTabsBetween();
    ATabComesAndGoesSmoothly();
    AStillIslandStopsDrawing();
    ThePageDotsRest();
    AToolPageKeepsTheWheel();
}

void TheRest() {
    ATurnedPageGoesOnFromWhereItIs();
    LettersKeepTheirHeight();
    TheBatteryHasItsPlaceFromTheStart();
    TextComesToRestWithoutAHop();
    g_store.tabs.mediaViewActive = true;
    GoToTab(Tab::Media);
    MutingFadesTheVolume();
    TheGraphKeepsItsShape();
    TheGraphKeepsItsPace();
    TheColorFillsTheOpeningBar();
    TheTimeLinesMoveWithTheGraph();
    TheTimeLinesDoNotFlicker();
    TheWeatherCounts();
    TheCoverLandsWithTheIsland();
    TheCoverFadesIntoTheClock();
    TheClockComesToTheMusic();
    TheCollapsedClockCanGoWithoutTheWeather();
    TheWeatherFadesIntoTheClosedPill();
    TurningTheWeatherOffKeepsWhatFadesOut();
    WhatLeavesTheClosedPillFadesInFull();
    AnAlertComesWhileThePillCloses();
    WhatIsDroppedTakesNoRoom();
    TickingClocksStayInPlace();
    TheRainOnThePillLeavesQuietly();
    AlertsFadeInAndOut();
    AnotherMessageFadesIn();
    OnlyThePillUnderThePointerLifts();
    AnAlertMeetsAHalfOpenIsland();
    AnAlertFadesOutBeforeAnIdlePlayer();
    ClosingSoonAfterAnAlertDoesNotHop();
}

void TheMenusAndTheWindow() {
    TheForecastKnowsTheMidnightSun();
    TheWeatherGraphBends();
    ThePrecipitationBarsRise();
    AUnitStaysInItsPlace();
    ManyRemindersScroll();
    AStatOpensAndCloses();
    TheSystemTabWaitsForItsNumbers();
    TheSystemGraphAnswers();
    TheBusiestDriveIsNamed();
    TheSystemGraphBeginsAnew();
    TheCalendarShowsOtherMonths();
    TheWeatherPagesOpen();
    TheSunHasItsDay();
    TheSunRisesOnce();
    TheGridCloses();
    TheGridGoesWithItsPages();
    AToolAlertHasItsOwnMenu();
    EachPageHasItsOwnMenu();
    TheScreensAreInTheMenu();
    AFailedFrameLeavesTheClicksAlone();
    AToolIsTheOneOnTheScreen();
    AMenuIsOfThePageOnTheScreen();
    SettingsCanBePicked();
    RemindersClearFromTheirMenu();
    RemindersAreSavedInTheEnd();
    IdleCardsStartFromTheirMenu();
    AReminderFoundFromTheCalendarLightsUp();
    TextRollsUpInAndDownOut();
    ANewTimersEndRollsIn();
    ATickedRemindersWaitRollsOut();
    TheEndHoldsStill();
    TheEndMovesWithMoreTime();
    DismissAlertComesWithAnAlert();
    AlertsArePausedFromTheMenu();
    QuietStartsWithTheSettingToo();
    TheStopwatchHandGoesRoundInAMinute();
    TheHandsStayWhileTheirPillLeaves();
    DeviceAlertsHaveTwoLines();
    TestAlertsShowUp();
    OpeningAnAppIsLeftToTheBackground();
    AClickAfterItsAlertIsGoneDoesNothing();
    AClickIsForTheAlertItWasPressedOn();
    AnAlertsButtonAnswersThatAlert();
    AnAlertIsFlickedAway();
    TheMenuStaysInFrontOfTheIsland();
    AMenuDrawsWithNewGraphics();
    TheWheelScrollsALongMenu();
    TheMenuShowsWhatWasPicked();
    AMenuIsFromOneCopyOfTheSettings();
    APickDuringAReloadStays();
    TheSizeChangesAsAWhole();
    TypingGoesOnUnderAnAlert();
    CutKeepsWhatTheClipboardDoesNotTake();
    TheOpenShortcutFollowsKeyboardHandoff();
    WithoutTheKeyboardTheOpenShortcutEndsWithTheApp();
    TheOpenShortcutWorksOverAFullScreenApp();
    OnlyOneThatCoveredTheScreenMayBeAPixelShorter();
    TheMousesBackButtonLeavesAPage();
    TheLightComesAndGoes(), TheLightGoesWithItsPage(), TabGoesThroughTheButtons();
    EnterOpensTheVolumeSlider();
    TheTimelineCanBeMoved();
    WindowsTellsWhenToLookAgain();
}

int main() {
    BYTE noKeys[256] = {};
    SetKeyboardState(noKeys);   // Ctrl or Shift may be held in another app while the tests run
    HDESK desk = CreateDesktopW(L"IslandTest", nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desk || !SetThreadDesktop(desk)) {
        std::printf("click tests skipped: no desktop to run them on\n");
        return 2;
    }
    Tasks::refuseWork = true;   // no click here may reach this PC's sound, radios, screen or apps
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.lpszClassName = L"IslandTest";
    wc.hInstance = GetModuleHandleW(nullptr);
    RegisterClassW(&wc);
    g_testWindow = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOREDIRECTIONBITMAP | WS_EX_NOACTIVATE, wc.lpszClassName, L"", WS_POPUP,
                                   0, 0, 520, 140, nullptr, nullptr, wc.hInstance, nullptr);
    g_testSettings.weather = g_testSettings.toolSound = false;
    g_publishedSettings = std::make_shared<Settings>(g_testSettings);
    Tools::g_ui.loaded = true;
    GpuSurface::refreshes = 0;
    // In parts, which run at the same time (PARTS in build/build.py).
    const wchar_t* part = wcsstr(GetCommandLineW(), L"--part=");
    const int only = part ? _wtoi(part + 7) : -1;
    if (only > 0) RenderCore::driver = D3D_DRIVER_TYPE_WARP;   // they would wait for each other at the graphics card. The first part draws with it
    Renderer renderer;
    g_testRenderer = &renderer;
    if (!renderer.Initialize(g_testWindow)) {
        std::printf("click tests skipped: no graphics device\n");
        return 2;
    }
    for (int i = 0; i < 4; ++i) if (only < 0 || only == i + 1) AlertsHandOverSmoothly(i);
    if (only > 0 && only < 5) return g_failures ? 1 : 0;
    if (only <= 0) TheTabsAndControls();
    if (only < 0 || only == 5) TheRest();
    if (only < 0 || only == 6) TheMenusAndTheWindow();
    if (only < 0 || only == 7) PlainLyricsLeaveFromTheTop(), BetterLyricsTakeOver();
    if (only < 0 || only == 8) g_store.tabs.mediaViewActive = true, ALongTitleTravelsWithoutAJump();
    if (only < 0 || only == 9) TabGoesThroughTheReminders();
    std::printf(g_failures ? "%d check(s) failed\n" : "all click tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
