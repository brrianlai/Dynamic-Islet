// Tests for src/core/reducer.cpp. build/build.py --test stitches the manifest up to the reducer,
// adds this file and runs the result, so what is tested is the code that ships.

constexpr int64_t kSec = 10000000;   // media ticks
Outcome Send(AppState& app, StateEvent e, double now) {
    return std::visit([&](auto& ev) { return Reducer::Apply(app, std::move(ev), now); }, e);
}

Alerts::AlertDismissed ShownNotification(const AppState& app) {
    return {Alerts::AlertKind::Notification, app.alerts->notification.revision};
}

std::vector<uint32_t> Numbers(const std::vector<Alerts::WindowsId>& ids) {
    std::vector<uint32_t> numbers;
    for (const Alerts::WindowsId& id : ids) numbers.push_back(id.number);
    return numbers;
}

template <typename T>
const T* Asked(const Outcome& out) {
    for (const Effect& e : out.effects) if (const T* found = std::get_if<T>(&e)) return found;
    return nullptr;
}

// What the media thread posts `at` ms in, for a song at `pos` seconds.
Media::Polled Poll(const wchar_t* title, bool playing, double pos, int64_t at, int64_t stamp) {
    Media::Polled p;
    p.media.available = true;
    p.media.playing.reported = playing;
    p.media.title = title;
    p.media.artist = L"Artist";
    p.media.sourceAppUserModelId = L"Player";
    p.media.positionTicks = static_cast<int64_t>(pos * kSec);
    p.media.endTicks = 200 * kSec;
    p.hasTimeline = true;
    p.rawPosition = p.media.positionTicks;
    p.stamp = stamp;
    p.tick = at;
    return p;
}
double ShownAt(const AppState& app, int64_t at) {
    const Media::State& m = *app.media;
    return double(m.positionTicks) / kSec + (m.playing.reported ? double(at - m.lastUpdatedTicks) / 1000.0 : 0.0);
}

void AnIdenticalPollChangesNothing() {
    for (bool playing : {false, true}) {
        AppState app;
        CHECK(Send(app, Poll(L"A", playing, 10, 1000, 7), 1).changed);
        const Outcome again = Send(app, Poll(L"A", playing, 10, 2500, 7), 2.5);
        CHECK(!again.changed);
        CHECK(!again.newTrack);
    }
}
// What is in hand on the timeline is for one run of a song: see PointerInput::LetGo.
void EachRunOfASongCounts() {
    AppState app;
    const auto run = [&](Media::Polled poll, double at) { Send(app, std::move(poll), at); return app.media->run; };
    const int first = run(Poll(L"A", true, 100, 1000, 1), 1);
    CHECK(run(Poll(L"A", true, 101, 2000, 2), 2) == first && run(Poll(L"A", false, 102, 3000, 3), 3) == first);
    CHECK(run(Poll(L"A", true, 102, 60000, 4), 60) == first);   // paused for a while
    Send(app, Media::Seeked{5 * kSec, 61000}, 61);
    CHECK(run(Poll(L"A", true, 5, 61500, 5), 61.5) == first && run(Poll(L"A", true, 6, 62500, 6), 62.5) == first);   // the island's own seek
    Send(app, Media::Seeked{190 * kSec, 63000}, 63);
    run(Poll(L"A", true, 190, 63500, 7), 63.5);
    const int before = app.media->run;
    run(Poll(L"A", true, 1, 74000, 8), 74), run(Poll(L"A", true, 2, 75000, 9), 75);   // on repeat
    const int again = app.media->run;
    CHECK(again == before + 1);
    Media::Polled album = Poll(L"A", true, 3, 76000, 10);
    album.media.albumTitle = L"Live";   // it may come late
    CHECK(run(album, 76) == again);
    album.media.albumTitle = L"Studio", album.stamp = 11, album.tick = 76500;
    CHECK(run(album, 76.5) == again + 1 && run(Poll(L"B", true, 3, 77000, 12), 77) == again + 2);
}
// Right after it began again, that is only suspected: one report doesn't say it for sure.
void ASongMayHaveBegunAgain() {
    AppState app;
    const auto may = [&](int64_t tick) { return Reducer::MayHaveBegunAgain(app, tick); };
    Send(app, Poll(L"A", true, 190, 1000, 1), 1);
    CHECK(!may(2000) && !may(30000));   // the clock alone may be wrong
    const int run = app.media->run;
    Send(app, Poll(L"A", true, 1, 12000, 2), 12);
    CHECK(app.media->run == run && may(12100) && may(14000));
    Send(app, Poll(L"A", true, 2, 13000, 3), 13);
    CHECK(app.media->run == run + 1 && !may(13100));
    // In the middle, it is a player that is behind with its position, or a seek.
    Send(app, Poll(L"B", true, 100, 20000, 4), 20);
    Send(app, Poll(L"B", true, 0, 30000, 5), 30);
    CHECK(app.report.pendingSeek >= 0 && !may(30100));
}
void NewTrackOnlyWhenOneStarts() {
    AppState app;
    CHECK(!Send(app, Poll(L"A", false, 0, 1000, 1), 1).newTrack);
    CHECK(Send(app, Poll(L"A", true, 0, 2000, 2), 2).newTrack);
    CHECK(app.media->titleChangedAt == 2);
    CHECK(!Send(app, Poll(L"A", true, 1, 3000, 3), 3).newTrack);
    CHECK(Send(app, Poll(L"B", true, 0, 4000, 4), 4).newTrack);
    CHECK(app.media->titleChangedAt == 4);
}
void ASongStartsOnce() {
    AppState app;
    Send(app, Poll(L"A", false, 0, 1000, 1), 1);
    CHECK(app.media->songStartedAt < 0);                 // not heard yet
    Send(app, Poll(L"A", true, 0, 2000, 2), 2);
    CHECK(app.media->songStartedAt == 2);
    Send(app, Poll(L"A", false, 1, 3000, 3), 3);
    Send(app, Poll(L"A", true, 1, 9000, 4), 9);
    CHECK(app.media->songStartedAt == 2);                // playing on is not a new start
    Send(app, Poll(L"B", true, 0, 10000, 5), 10);
    CHECK(app.media->songStartedAt == 10);
}
void PickingASourceIsNotANewTrack() {
    AppState app;
    Send(app, Poll(L"A", true, 0, 1000, 1), 1);
    Media::Polled other = Poll(L"B", true, 0, 2000, 1);
    other.media.sourceAppUserModelId = L"Other";
    other.userSwitch = true;
    const Outcome out = Send(app, other, 2);
    CHECK(out.changed);
    CHECK(!out.newTrack);
    CHECK(app.media->titleChangedAt == 1);
    // The same player moving to its next song right after a pick is still a new track.
    Media::Polled next = Poll(L"C", true, 0, 3000, 2);
    next.media.sourceAppUserModelId = L"Other";
    next.userSwitch = true;
    CHECK(Send(app, next, 3).newTrack);
}
void ABackwardsJumpWaitsForASecondPoll() {
    AppState app;
    Send(app, Poll(L"A", true, 50, 0, 1), 0);
    Send(app, Poll(L"A", true, 20, 1500, 2), 1.5);          // jitter or a seek? hold
    CHECK(std::fabs(ShownAt(app, 1500) - 51.5) < 0.01);
    Send(app, Poll(L"A", true, 21.5, 3000, 3), 3);          // moved on from there: a seek
    CHECK(std::fabs(ShownAt(app, 3000) - 21.5) < 0.01);
}
void JitterThatGoesAwayIsNeverShown() {
    AppState app;
    Send(app, Poll(L"A", true, 50, 0, 1), 0);
    Send(app, Poll(L"A", true, 20, 1500, 2), 1.5);
    Send(app, Poll(L"A", true, 53, 3000, 3), 3);
    CHECK(std::fabs(ShownAt(app, 3000) - 53) < 0.01);
    CHECK(app.report.pendingSeek == -1);
}
void AForwardSeekShowsAtOnce() {
    AppState app;
    Send(app, Poll(L"A", true, 10, 0, 1), 0);
    Send(app, Poll(L"A", true, 90, 1500, 2), 1.5);
    CHECK(std::fabs(ShownAt(app, 1500) - 90) < 0.01);
}
void ALocalSeekHoldsUntilThePlayerReports() {
    AppState app;
    Send(app, Poll(L"A", true, 10, 0, 1), 0);
    const Outcome out = Send(app, Media::Seeked{100 * kSec, 1000}, 1);
    CHECK(out.changed && Asked<Media::SeekTo>(out) && Asked<Media::SeekTo>(out)->position == 100 * kSec);
    CHECK(app.media->seeks == 1 && Asked<Media::SeekTo>(out)->player == L"Player");
    Send(app, Poll(L"A", true, 10, 1500, 1), 1.5);          // the player hasn't said anything new
    CHECK(std::fabs(ShownAt(app, 1500) - 100.5) < 0.01);
    CHECK(app.media->seeks == 1);
}
void ASeekWhilePausedStays() {
    AppState app;
    Send(app, Poll(L"A", false, 10, 0, 1), 0);
    Send(app, Media::Seeked{100 * kSec, 1000}, 1);
    Send(app, Poll(L"A", false, 10, 1500, 1), 1.5);         // it still says what it said before
    CHECK(app.media->positionTicks == 100 * kSec);
    Send(app, Poll(L"A", false, 100, 3000, 2), 3);
    CHECK(app.media->positionTicks == 100 * kSec);
    Send(app, Poll(L"A", false, 40, 4500, 3), 4.5);         // moved in the player itself
    CHECK(app.media->positionTicks == 40 * kSec);
}
// A player that doesn't make a seek says so, and may say nothing new about where it is.
void ARefusedSeekIsTakenBack() {
    for (const bool pauses : {false, true}) {
        AppState app;
        Send(app, Poll(L"A", true, 10, 0, 1), 0);
        const Outcome out = Send(app, Media::Seeked{100 * kSec, 1000}, 1);
        Send(app, Poll(L"A", true, 10, 2000, 1), 2);
        if (pauses) Send(app, Poll(L"A", false, 10, 3000, 1), 3);
        CHECK(Send(app, Asked<Media::SeekTo>(out)->ifRefused, 4).changed);
        CHECK(std::fabs(ShownAt(app, 4000) - (pauses ? 13 : 14)) < 0.01 && app.media->seeks == 2);
        CHECK(!Send(app, Asked<Media::SeekTo>(out)->ifRefused, 5).changed);
    }
}
// Two or three in a row, each with its own answer: what the last one that was made says counts.
void EachSeekHasItsOwnAnswer() {
    constexpr double kTo[] = {100, 150, 50};
    for (int refused = 0; refused < 8; ++refused) {
        AppState app;
        Send(app, Poll(L"A", false, 10, 0, 1), 0);
        std::vector<Media::SeekRefused> answers;
        for (const double to : kTo) answers.push_back(Asked<Media::SeekTo>(Send(app, Media::Seeked{static_cast<int64_t>(to * kSec), 1000}, 1))->ifRefused);
        double at = 10;
        for (int i = 0; i < 3; ++i) {
            if (refused & 1 << i) Send(app, answers[i], 2);
            else at = kTo[i];
        }
        CHECK(std::fabs(ShownAt(app, 2000) - at) < 0.01);
        const Outcome again = Send(app, Media::Seeked{180 * kSec, 3000}, 3);   // what came before is settled
        Send(app, Asked<Media::SeekTo>(again)->ifRefused, 4);
        CHECK(std::fabs(ShownAt(app, 4000) - at) < 0.01);
    }
}
void ALateRefusalLeavesWhatThePlayerSaid() {
    AppState app;
    Send(app, Poll(L"A", false, 10, 0, 1), 0);
    const Outcome first = Send(app, Media::Seeked{100 * kSec, 1000}, 1);
    Send(app, Poll(L"A", false, 20, 2000, 2), 2);
    CHECK(!Send(app, Asked<Media::SeekTo>(first)->ifRefused, 3).changed && app.media->positionTicks == 20 * kSec);
    const Outcome next = Send(app, Media::Seeked{100 * kSec, 4000}, 4);
    Send(app, Poll(L"B", false, 0, 5000, 3), 5);
    CHECK(!Send(app, Asked<Media::SeekTo>(next)->ifRefused, 6).changed && app.media->positionTicks == 0);
}
// Some players say where they are only now and then, and nothing new when they pause or play on.
void PausingWithAnOldReportStaysInPlace() {
    AppState app;
    Send(app, Poll(L"A", true, 10, 0, 1), 0);
    Media::Polled paused = Poll(L"A", false, 10, 30000, 1);
    Send(app, paused, 30);
    CHECK(std::fabs(ShownAt(app, 30000) - 40) < 0.01);
    paused.tick = 60000;
    Send(app, paused, 60);
    CHECK(std::fabs(ShownAt(app, 60000) - 40) < 0.01);
    Media::Polled on = Poll(L"A", true, 10, 90000, 1);
    on.media.positionTicks = 100 * kSec;   // its report, aged over the pause too
    Send(app, on, 90);
    CHECK(std::fabs(ShownAt(app, 92000) - 42) < 0.01);
    Send(app, Poll(L"A", false, 44, 94000, 2), 94);   // a new report counts
    CHECK(std::fabs(ShownAt(app, 94000) - 44) < 0.01);
}
// Apple Music offers no shuffle or repeat, as a browser.
void OnlyVideosSkipSeconds() {
    Media::State media{.sourceAppUserModelId = L"Chrome", .endTicks = 200 * kSec, .seekSupported = true};
    CHECK(UsesSeekButtons(media));
    media.sourceAppUserModelId = L"AppleInc.AppleMusicWin_nzyj5cx40ttqa!App";
    CHECK(!UsesSeekButtons(media));
}
void AClickStaysWithItsPlayer() {
    AppState app;
    Send(app, Poll(L"A", true, 10, 0, 1), 0);
    Send(app, Media::Pressed{Media::Button::PlayPause}, 1);
    Media::Polled other = Poll(L"B", true, 5, 1200, 1);
    other.media.sourceAppUserModelId = L"other.player";
    Send(app, std::move(other), 1.2);
    CHECK(!app.media->playing.wanted && app.media->playing.Shown());
}
void TwoQuickClicksDontFlicker() {
    AppState app;
    Send(app, Poll(L"A", true, 10, 0, 1), 0);
    Send(app, Media::Pressed{Media::Button::PlayPause}, 1);
    Send(app, Media::Pressed{Media::Button::PlayPause}, 1.1);   // playing again
    Send(app, Poll(L"A", true, 11, 1200, 1), 1.2);              // from before either
    Send(app, Poll(L"A", false, 11, 1300, 2), 1.3);             // the first arrives
    CHECK(app.media->playing.Shown());
    Send(app, Poll(L"A", true, 11, 1500, 3), 1.5);
    Send(app, Poll(L"A", true, 13, 3200, 3), 3.2);
    CHECK(!app.media->playing.wanted && app.media->playing.Shown());
}
void PlayAnswersTheClickAtOnce() {
    AppState app;
    Send(app, Poll(L"A", true, 10, 0, 1), 0);
    const Outcome out = Send(app, Media::Pressed{Media::Button::PlayPause}, 1);
    const auto* asked = Asked<Media::Transport>(out);
    CHECK(out.changed && out.effects.size() == 1 && asked && asked->button == Media::Button::PlayPause);
    CHECK(!app.media->playing.Shown() && app.media->playing.reported);
    Send(app, Poll(L"A", true, 11, 1500, 2), 1.5);          // the player hasn't got to it yet
    CHECK(!app.media->playing.Shown());
    CHECK(!Reducer::Expire(app, 2.9) && Reducer::Expire(app, 3.1));
    CHECK(app.media->playing.Shown());                      // it never did: back to what it says
    Send(app, Media::Pressed{Media::Button::PlayPause}, 4);
    Send(app, Poll(L"A", false, 13, 4500, 3), 4.5);
    CHECK(!app.media->playing.wanted && !app.media->playing.Shown());
}
// Another player may show before the command's turn comes.
void EachCommandGoesToThePlayerThatShowed() {
    using Media::Button;
    AppState app;
    Send(app, Poll(L"A", true, 10, 0, 1), 0);
    CHECK(Asked<Media::Transport>(Send(app, Media::Pressed{Button::Next}, 1))->player == L"Player");
    CHECK(Asked<Media::SetShuffle>(Send(app, Media::Pressed{Button::Shuffle}, 1))->player == L"Player");
    CHECK(Asked<Media::SetRepeat>(Send(app, Media::Pressed{Button::Repeat}, 1))->player == L"Player");
    Media::Polled other = Poll(L"B", true, 10, 9000, 2);
    other.media.sourceAppUserModelId = L"Other", other.userSwitch = true;
    Send(app, std::move(other), 9);
    CHECK(Asked<Media::Transport>(Send(app, Media::Pressed{Button::PlayPause}, 10))->player == L"Other");
}
void ShuffleAndRepeatAnswerToo() {
    AppState app;
    Send(app, Poll(L"A", true, 10, 0, 1), 0);
    const Outcome shuffle = Send(app, Media::Pressed{Media::Button::Shuffle}, 1);
    CHECK(app.media->shuffle.Shown() && Asked<Media::SetShuffle>(shuffle) && Asked<Media::SetShuffle>(shuffle)->on);
    for (int mode : {2, 1, 0}) {                            // off, the list, this song
        const Outcome repeat = Send(app, Media::Pressed{Media::Button::Repeat}, 1);
        CHECK(app.media->repeat.Shown() == mode && Asked<Media::SetRepeat>(repeat) && Asked<Media::SetRepeat>(repeat)->mode == mode);
    }
    Send(app, Media::Pressed{Media::Button::Repeat}, 1);
    CHECK(!Reducer::Expire(app, 3.9) && Reducer::Expire(app, 4.1));
    CHECK(!app.media->shuffle.Shown() && app.media->repeat.Shown() == 0);
}
void ASkipSaysWhichWayTheSongsGo() {
    AppState app;
    Send(app, Poll(L"A", true, 10, 0, 1), 0);
    const Outcome out = Send(app, Media::Pressed{Media::Button::Previous}, 1);
    CHECK(Asked<Media::Transport>(out) && Asked<Media::Transport>(out)->button == Media::Button::Previous);
    Send(app, Poll(L"B", true, 0, 1500, 2), 1.5);
    CHECK(app.media->skips.direction == -1 && app.media->skips.at == 1);    // still known when the song comes
    const Outcome key = Send(app, Media::KeySkipped{true}, 5);              // Windows passes a media key on by itself
    CHECK(key.effects.empty() && app.media->skips.direction == 1 && app.media->skips.at == 5);
}
void MediaGoneClears() {
    AppState app;
    Send(app, Poll(L"A", true, 10, 0, 1), 0);
    CHECK(Send(app, Media::Polled{}, 1).changed);
    CHECK(!app.media->available);
    CHECK(!Send(app, Media::Polled{}, 2).changed);
}
void SourcesKeptWhenUnreadable() {
    AppState app;
    Media::Polled p = Poll(L"A", true, 0, 0, 1);
    p.sources = std::vector<Media::SourceInfo>{{.aumid = L"Player", .name = L"Player"}};
    Send(app, p, 0);
    Send(app, Poll(L"A", true, 0, 1500, 1), 1.5);
    CHECK(app.mediaSources->size() == 1);
}

Alerts::NotificationSnapshot Toast(const wchar_t* app, const wchar_t* body) {
    Alerts::NotificationSnapshot n;
    n.active = true;
    n.app = app;
    n.aumid = app;
    n.body = body;
    return n;
}
void NotificationsFoldAndQueue() {
    AppState app;
    CHECK(Send(app, Alerts::NotificationsArrived{{Toast(L"Mail", L"1")}}, 0).wake == Wake::Pop);
    Send(app, Alerts::NotificationsArrived{{Toast(L"Mail", L"2")}}, 1);
    CHECK(app.alerts->notification.count == 2);
    CHECK(app.alerts->notification.body == L"2");
    Send(app, Alerts::NotificationsArrived{{Toast(L"Chat", L"3")}}, 2);
    CHECK(app.alerts->notification.app == L"Mail");
    CHECK(app.alerts->notification.expiresAt == 2 + kQueuedNotificationSeconds);
    CHECK(!Reducer::Expire(app, 4.4));
    CHECK(Reducer::Expire(app, 4.5));
    CHECK(app.alerts->notification.app == L"Chat");
    CHECK(app.alerts->notification.expiresAt == 4.5 + Alerts::Times{}.toRead);
    CHECK(Send(app, ShownNotification(app), 5).changed);
    CHECK(!app.alerts->notification.active);
}
// An app that sends one after another makes way for the others all the same.
void ANoisyAppMakesWay() {
    using namespace Alerts;
    AppState app;
    const auto up = [&] { return app.alerts->notification.app; };
    const auto mailUntil = [&](double from, double until) {
        for (double at = from; at < until; at += 2.0) {
            Reducer::Expire(app, at);
            if (up() != L"Mail") return at;
            Send(app, NotificationsArrived{{Toast(L"Mail", L"more")}}, at);
        }
        return until;
    };
    Send(app, NotificationsArrived{{Toast(L"Mail", L"1")}}, 0);
    CHECK(mailUntil(2, 20) == 20);   // nobody else waits
    Send(app, NotificationsArrived{{Toast(L"Chat", L"2")}}, 20);
    const double way = mailUntil(21, 60);
    CHECK(way > 24 && way <= 20 + kMostWhileOthersWait + 2 && up() == L"Chat");
    // The same for one that came up with others behind it.
    app = {};
    Send(app, AlertsHeld{true}, 0);
    for (const wchar_t* name : {L"Mail", L"Chat"}) Send(app, NotificationsArrived{{Toast(name, L"1")}}, 1);
    Send(app, AlertsHeld{false}, 100);
    CHECK(up() == L"Mail" && mailUntil(102, 160) <= 100 + kMostWhileOthersWait + 2 && up() == L"Chat");
}
// While the island is open, they wait, however long that is, and then come one after another.
void NotificationsWaitForAnOpenIsland() {
    AppState app;
    using namespace Alerts;
    Send(app, AlertsHeld{true}, 0);
    CHECK(Send(app, NotificationsArrived{{Toast(L"Mail", L"1")}}, 1).wake == Wake::None);
    Send(app, NotificationsArrived{{Toast(L"Chat", L"2")}}, 100);
    Send(app, NotificationsArrived{{Toast(L"Mail", L"3")}}, 200);   // one for each app, the latest last
    CHECK(!app.alerts->notification.active && app.alerts->toasts.size() == 2);
    CHECK(!Reducer::Expire(app, 500) && Reducer::NextExpiry(app) == kForever);
    CHECK(Send(app, AlertsHeld{false}, 500).wake == Wake::Pop);
    CHECK(app.alerts->notification.app == L"Chat" && app.alerts->notification.expiresAt == 500 + kQueuedNotificationSeconds);
    CHECK(app.alerts->notification.arrivedAt == 100);
    CHECK(Reducer::Expire(app, 503));
    CHECK(app.alerts->notification.body == L"3" && app.alerts->notification.count == 2 && app.alerts->notification.expiresAt == 503 + Alerts::Times{}.toRead);
    // One that is up when the island opens isn't lost either. With none waiting, nothing happens.
    Send(app, AlertsHeld{true}, 504);
    CHECK(!app.alerts->notification.active && app.alerts->toasts.size() == 1);
    Send(app, AlertsHeld{false}, 600);
    CHECK(app.alerts->notification.body == L"3");
    Send(app, ShownNotification(app), 601);
    Send(app, AlertsHeld{true}, 602);
    CHECK(Send(app, AlertsHeld{false}, 603).wake == Wake::None && !app.alerts->notification.active);
    // Cleared while they wait, they are gone.
    Send(app, AlertsHeld{true}, 604);
    Send(app, NotificationsArrived{{Toast(L"Mail", L"4")}}, 605);
    Send(app, NotificationsCleared{}, 606);
    Send(app, AlertsHeld{false}, 607);
    CHECK(!app.alerts->notification.active);
    CHECK(NotificationAge(5) == L"now" && NotificationAge(59) == L"now" && NotificationAge(125) == L"2m" && NotificationAge(7300) == L"2h");
}
// Pointed at, an alert that is to be read has time left for a click. Those that waited for the island make way for it again.
void AnAlertIsThereForThePointer() {
    using namespace Alerts;
    AppState app;
    Send(app, NotificationsArrived{{Toast(L"Mail", L"1")}}, 0);
    Send(app, AlertPointed{true}, 5.5);
    CHECK(app.alerts->notification.expiresAt == 5.5 + kReturnSeconds);
    CHECK(Reducer::Expire(app, 7.5) && !app.alerts->notification.active);
    app = {};
    Send(app, AlertsHeld{true}, 0);
    Send(app, BatteryAlertRaised{BatteryAlertKind::BatteryLow, BatteryTitle(20), L"", 20}, 1);
    for (const wchar_t* from : {L"Mail", L"Chat"}) Send(app, NotificationsArrived{{Toast(from, L"1")}}, 2);
    Send(app, AlertsHeld{false}, 10);
    Send(app, AlertPointed{true, true}, 11);
    CHECK(Reducer::Expire(app, 16));   // the battery has had its time, and the two others wait again
    CHECK(app.alerts->held && !app.alerts->batteryAlert.active && !app.alerts->notification.active && app.alerts->toasts.size() == 2 && app.alerts->toasts[0].app == L"Mail");
    Send(app, AlertPointed{false}, 17);
    Send(app, AlertsHeld{false}, 20);
    CHECK(app.alerts->notification.app == L"Mail");
    CHECK(Reducer::Expire(app, 23) && app.alerts->notification.app == L"Chat" && !app.alerts->held);   // not pointed at: the next
}
// So does a low battery, unless it is out of date by then. What else there is about the battery only passes.
void ALowBatteryWaitsForAnOpenIsland() {
    using namespace Alerts;
    const BatteryAlertRaised low{BatteryAlertKind::BatteryLow, BatteryTitle(20), L"Click", 20};
    AppState app;
    Send(app, BatteryRead{{20, false, false}}, 0);
    Send(app, AlertsHeld{true}, 0);
    CHECK(Send(app, low, 1).wake == Wake::None && !app.alerts->batteryAlert.active);
    Send(app, NotificationsArrived{{Toast(L"Mail", L"1")}}, 2);
    Send(app, StatusRaised{StatusKind::Bluetooth, L"Connected", L"Headphones"}, 3);
    Reducer::Expire(app, 100);
    Send(app, BatteryRead{{17, false, false}}, 300);
    CHECK(!Reducer::Expire(app, 400));
    CHECK(Send(app, AlertsHeld{false}, 500).wake == Wake::Pop);
    CHECK(app.alerts->batteryAlert.active && app.alerts->batteryAlert.percent == 17 && app.alerts->batteryAlert.title == BatteryTitle(17));
    CHECK(app.alerts->batteryAlert.expiresAt == 500 + Alerts::Times{}.toRead);
    CHECK(app.alerts->notification.active && app.alerts->notification.expiresAt == app.alerts->batteryAlert.expiresAt + Alerts::Times{}.toRead);
    // Plugged in meanwhile
    app = {};
    Send(app, AlertsHeld{true}, 0);
    Send(app, low, 1);
    Send(app, BatteryRead{{20, true, false}}, 2);
    CHECK(Send(app, AlertsHeld{false}, 3).wake == Wake::None && !app.alerts->batteryAlert.active);
    // The energy saver, on and off again
    Send(app, BatteryRead{{50, false, true}}, 4);
    Send(app, AlertsHeld{true}, 4);
    Send(app, BatteryAlertRaised{BatteryAlertKind::LowPower, BatteryTitle(50), L"On", 50}, 5);
    Send(app, BatteryRead{{50, false, false}}, 6);
    Send(app, AlertsHeld{false}, 7);
    CHECK(!app.alerts->batteryAlert.active);
    Send(app, AlertsHeld{true}, 8);
    Send(app, BatteryAlertRaised{BatteryAlertKind::Charging, L"Charging", L"50%", 50}, 9);
    CHECK(app.alerts->batteryAlert.active);
}
// The same goes for one that is up, or covered by another alert.
void ALowBatteryWarningGoesOnceItIsOver() {
    using namespace Alerts;
    for (const bool covered : {false, true}) {
        for (const bool plugged : {false, true}) {
            AppState app;
            Send(app, BatteryRead{{50, false, true}}, 0);
            Send(app, NotificationsArrived{{Toast(L"Mail", L"Hello")}}, 0);
            Send(app, BatteryAlertRaised{BatteryAlertKind::LowPower, BatteryTitle(50), L"On", 50}, 1);
            if (covered) Send(app, StatusRaised{StatusKind::Bluetooth, L"Connected", L"Headphones"}, 2);
            const double status = app.alerts->status.expiresAt;
            Send(app, BatteryRead{{49, false, true}}, 2.5);
            CHECK(app.alerts->batteryAlert.active);   // still true
            Send(app, BatteryRead{{49, plugged, plugged}}, 3);
            CHECK(!app.alerts->batteryAlert.active && app.alerts->notification.active);
            CHECK(app.alerts->status.active == covered && app.alerts->status.expiresAt == status);
            Send(app, AlertsHeld{true}, 3.1);
            CHECK(!app.alerts->lowBattery);
            Send(app, AlertsHeld{false}, 20);
            CHECK(!app.alerts->batteryAlert.active && app.alerts->notification.active);
        }
    }
    AppState app;   // what only confirms something isn't a warning
    Send(app, BatteryAlertRaised{BatteryAlertKind::Charging, L"Charging", L"50%", 50}, 1);
    Send(app, BatteryRead{{50, true, false}}, 2);
    CHECK(app.alerts->batteryAlert.active);
    Send(app, BatteryRead{{50, false, false}}, 2.5);   // unplugged again: it no longer charges
    CHECK(!app.alerts->batteryAlert.active);
}
// A music player tells Windows of every song. The island shows the song already.
void ThePlayersOwnNotificationsAreLeftOut() {
    AppState app;
    app.media.Edit().sourceAppUserModelId = L"Music.App";
    app.media.Edit().shuffleSupported = true;
    Alerts::NotificationSnapshot song = Toast(L"Music", L"A Song"), mail = Toast(L"Mail", L"1");
    song.aumid = L"Music.App";
    mail.aumid = L"Mail.App";
    CHECK(!Send(app, Alerts::NotificationsArrived{{song}}, 0).changed);
    CHECK(!app.alerts->notification.active);
    CHECK(Send(app, Alerts::NotificationsArrived{{song, mail}}, 1).changed);
    CHECK(app.alerts->notification.app == L"Mail" && app.alerts->toasts.empty());
    // Apple Music offers neither shuffle nor repeat.
    AppState apple;
    apple.media.Edit().sourceAppUserModelId = song.aumid = L"AppleInc.AppleMusicWin_nzyj5cx40ttqa!App";
    CHECK(!Send(apple, Alerts::NotificationsArrived{{song}}, 0).changed);
    song.aumid = L"Music.App";
    // A browser that plays something also has the mail and the chats.
    AppState browsing;
    browsing.media.Edit().sourceAppUserModelId = L"Music.App";
    CHECK(Send(browsing, Alerts::NotificationsArrived{{song}}, 0).changed);
}
// Names can be shared, and some senders have no app id: neither folds, and each is removed from Windows by itself.
void OnlyOneAppFoldsIntoABanner() {
    using namespace Alerts;
    const auto from = [](const wchar_t* aumid, uint32_t id) {
        NotificationSnapshot n = Toast(L"Mail", L"Hello");
        n.aumid = aumid;
        n.windowsIds = {{id}};
        return NotificationsArrived{{n}};
    };
    const auto ids = [](const NotificationSnapshot& n) { return Numbers(n.windowsIds); };
    for (const wchar_t* other : {L"Other.Mail", L""}) {
        const wchar_t* first = *other ? L"Mail.App" : L"";
        // Up
        AppState app;
        Send(app, from(first, 1), 0);
        Send(app, from(other, 2), 1);
        CHECK(app.alerts->notification.count == 1 && app.alerts->toasts.size() == 1);
        const Outcome out = Send(app, ShownNotification(app), 2);
        CHECK(Asked<RemoveFromWindows>(out) && Numbers(Asked<RemoveFromWindows>(out)->ids) == std::vector<uint32_t>{1});
        CHECK(ids(app.alerts->notification) == std::vector<uint32_t>{2});
        // Last in line
        app = {};
        Send(app, from(L"Chat", 0), 0);
        Send(app, from(first, 1), 0);
        Send(app, from(other, 2), 0);
        CHECK(app.alerts->toasts.size() == 2 && ids(app.alerts->toasts[0]) == std::vector<uint32_t>{1} && ids(app.alerts->toasts[1]) == std::vector<uint32_t>{2});
        // Waiting for the open island
        app = {};
        Send(app, AlertsHeld{true}, 0);
        Send(app, from(first, 1), 0);
        Send(app, from(other, 2), 0);
        CHECK(app.alerts->toasts.size() == 2);
    }
    // Unknown senders have only a few of the places, and don't push out the others.
    AppState app;
    Send(app, AlertsHeld{true}, 0);
    for (const wchar_t* known : {L"A", L"B", L"C"}) Send(app, from(known, 1), 0);
    for (uint32_t id = 10; id < 20; ++id) Send(app, from(L"", id), 0);
    CHECK(app.alerts->toasts.size() == kMaxQueuedToasts && app.alerts->toasts[0].aumid == L"A" && app.alerts->toasts[2].aumid == L"C");
    CHECK(ids(app.alerts->toasts[3]) == std::vector<uint32_t>{18} && ids(app.alerts->toasts[4]) == std::vector<uint32_t>{19});
    // An icon goes to its own app's banners.
    app = {};
    Send(app, from(L"Mail.App", 1), 0);
    Send(app, from(L"Other.Mail", 2), 0);
    Send(app, from(L"", 3), 0);
    BitmapPixels picture;
    picture.bgra = {0, 0, 0, 0};
    Send(app, NotificationIconFound{L"Other.Mail", PixelsRef(std::move(picture))}, 0);
    CHECK(!app.alerts->notification.icon && app.alerts->toasts[0].icon && !app.alerts->toasts[1].icon);
}
void TheQueueIsBounded() {
    AppState app;
    for (int i = 0; i < 20; ++i) Send(app, Alerts::NotificationsArrived{{Toast(std::to_wstring(i).c_str(), L"")}}, 0);
    CHECK(app.alerts->toasts.size() == kMaxQueuedToasts);
    CHECK(app.alerts->toasts.back().app == L"19");
    Send(app, Alerts::NotificationsCleared{}, 1);
    CHECK(app.alerts->toasts.empty() && !app.alerts->notification.active);
}
void CapsLockPopsOnceAndFollowsPresses() {
    AppState app;
    CHECK(Send(app, Alerts::LockKeyPressed{true}, 0).wake == Wake::Pop);
    const Outcome second = Send(app, Alerts::LockKeyPressed{false}, 1);
    CHECK(second.changed);                 // the pill must redraw on every press
    CHECK(second.wake == Wake::None);
    CHECK(!app.alerts->lockKey.on && app.alerts->lockKey.shownAt == 0);
    CHECK(!Reducer::Expire(app, 4));      // the press at 1 extended it
    CHECK(Reducer::Expire(app, 4.5));
    CHECK(Send(app, Alerts::LockKeyPressed{false}, 5).wake == Wake::Quiet);
}
void LyricsForAnotherSongAreDropped() {
    AppState app;
    Send(app, Poll(L"A", true, 0, 0, 1), 0);
    CHECK(!Send(app, Lyrics::LyricsChanged{{.hasData = true, .matchedTitle = L"B", .matchedArtist = L"Artist"}}, 1).changed);
    CHECK(Send(app, Lyrics::LyricsChanged{{.hasData = true, .matchedTitle = L"A", .matchedArtist = L"Artist"}}, 1).changed);
    CHECK(app.lyrics->hasData);
}
void OneAlertAtATime() {
    AppState app;
    Alerts::NotificationsArrived mail;
    mail.items.push_back({.active = true, .app = L"Mail", .title = L"Hello"});
    Send(app, std::move(mail), 0);
    Send(app, Alerts::LockKeyPressed{true}, 3);
    CHECK(app.alerts->notification.expiresAt >= app.alerts->lockKey.expiresAt + kReturnSeconds);   // it comes back for a moment
    Send(app, Alerts::OutputChanged{L"Headset"}, 5);
    CHECK(app.alerts->output.active && !app.alerts->lockKey.active);   // the latest of these two
    CHECK(app.alerts->notification.expiresAt >= app.alerts->output.expiresAt + kReturnSeconds);
    Send(app, Alerts::LockKeyPressed{false}, 6);
    CHECK(!app.alerts->output.active && app.alerts->lockKey.active);
}
// Do Not Disturb and airplane mode turn around in place, as Caps Lock does.
// The two lock keys share a place: the latest one pressed takes it, as a new alert, but without another push.
void TheOtherLockKeyTakesOver() {
    using namespace Alerts;
    AppState app;
    Send(app, LockKeyPressed{true}, 0);
    CHECK(Send(app, LockKeyPressed{true, LockKey::Num}, 1).wake == Wake::None);   // no push: the island is up
    CHECK(app.alerts->lockKey.key == LockKey::Num && app.alerts->lockKey.shownAt == 1);
    CHECK(Send(app, LockKeyPressed{false, LockKey::Num}, 2).wake == Wake::None);
    CHECK(!app.alerts->lockKey.on && app.alerts->lockKey.shownAt == 1);
}
void ModesTurnAroundInPlace() {
    using namespace Alerts;
    AppState app;
    const auto dnd = [&](bool on, double at) { return Send(app, StatusRaised{.kind = StatusKind::DoNotDisturb, .title = L"Do Not Disturb", .on = on}, at).wake; };
    CHECK(dnd(true, 0) == Wake::Pop && app.alerts->status.on);
    CHECK(dnd(false, 1) == Wake::None && !app.alerts->status.on && app.alerts->status.changedAt == 0);
    CHECK(app.alerts->status.expiresAt == 1 + app.alerts->times.quick);
    CHECK(dnd(false, 20) == Wake::Quiet && app.alerts->status.changedAt == 20);
    CHECK(Send(app, StatusRaised{.kind = StatusKind::Airplane, .title = L"Airplane mode", .on = true}, 21).wake == Wake::Pop && app.alerts->status.changedAt == 21);   // another one
    // What waits about the battery goes on waiting.
    Send(app, AlertsHeld{true}, 30);
    Send(app, BatteryAlertRaised{BatteryAlertKind::BatteryLow, L"20% Battery", L"", 20}, 31);
    dnd(true, 32);
    CHECK(app.alerts->lowBattery && app.alerts->status.kind == StatusKind::DoNotDisturb);
    Send(app, QuickPassed{}, 33);
    CHECK(!app.alerts->status.active);
    Send(app, AlertsHeld{false}, 34);
    CHECK(app.alerts->batteryAlert.active && app.alerts->batteryAlert.kind == BatteryAlertKind::BatteryLow);
}
void ModesReplaceEarlierQuickAlerts() {
    using namespace Alerts;
    for (const StatusKind mode : {StatusKind::DoNotDisturb, StatusKind::Airplane}) {
        for (int quick = 0; quick < 3; ++quick) {
            AppState app;
            if (quick == 2) Send(app, OutputChanged{L"Speakers"}, 1);
            else Send(app, LockKeyPressed{true, quick == 0 ? LockKey::Caps : LockKey::Num}, 1);
            Send(app, StatusRaised{.kind = mode, .title = L"Mode", .on = true}, 2);
            CHECK(app.alerts->status.active && !app.alerts->lockKey.active && !app.alerts->output.active);
            Reducer::Expire(app, 2 + app.alerts->times.quick);
            CHECK(!app.alerts->status.active && !app.alerts->lockKey.active && !app.alerts->output.active);
        }
    }
}

void TheLatestBatteryOrStatusAlertTakesThePill() {
    using namespace Alerts;
    AppState app;
    Send(app, StatusRaised{StatusKind::Usb, L"Connected", L"Card Reader"}, 1);
    const AlertDismissed usb{AlertKind::Status, app.alerts->status.revision};
    Send(app, BatteryAlertRaised{BatteryAlertKind::BatteryLow, BatteryTitle(20), L"Click", 20}, 2);
    const AlertDismissed battery{AlertKind::Battery, app.alerts->batteryAlert.revision};
    CHECK(!app.alerts->status.active && app.alerts->batteryAlert.active);
    CHECK(!Send(app, usb, 2).changed);

    Send(app, StatusRaised{StatusKind::Bluetooth, L"Connected", L"Headphones"}, 3);
    CHECK(app.alerts->status.active && app.alerts->batteryAlert.active);   // the warning waits under it, and comes back
    CHECK(app.alerts->batteryAlert.expiresAt >= app.alerts->status.expiresAt + kReturnSeconds);
    CHECK(Reducer::NextExpiry(app) == 3 + app.alerts->times.quick);
    Reducer::Expire(app, 3 + app.alerts->times.quick);
    CHECK(!app.alerts->status.active && app.alerts->batteryAlert.active && Send(app, battery, 7).changed && !app.alerts->batteryAlert.active);

    // One that only confirms something doesn't wait.
    Send(app, BatteryAlertRaised{BatteryAlertKind::Charging, L"Charging", L"64%", 64}, 20);
    Send(app, StatusRaised{StatusKind::Usb, L"Connected", L"Card Reader"}, 21);
    CHECK(app.alerts->status.active && !app.alerts->batteryAlert.active);
}
// Windows turns Do Not Disturb on for a full-screen app. That is never told, and leaves the other alerts alone.
void ABlockedAlertTakesNothingWithIt() {
    using namespace Alerts;
    AppState app;
    const auto mode = [&](StatusKind kind, bool on, double at) { return Send(app, StatusRaised{.kind = kind, .title = L"Mode", .on = on}, at); };
    Send(app, BatteryAlertRaised{BatteryAlertKind::BatteryLow, BatteryTitle(20), L"Click", 20}, 0);
    mode(StatusKind::DoNotDisturb, true, 1);
    Send(app, DoNotDisturbBlocked{app.alerts->status.revision}, 1);
    CHECK(!app.alerts->status.active && app.alerts->batteryAlert.active);
    CHECK(!mode(StatusKind::DoNotDisturb, false, 2).changed && app.alerts->batteryAlert.active);
    // Airplane mode came on in between: the block is not about that.
    mode(StatusKind::DoNotDisturb, true, 20);
    const DoNotDisturbBlocked blocked{app.alerts->status.revision};
    mode(StatusKind::Airplane, true, 20);
    Send(app, DoNotDisturbBlocked(blocked), 20);
    CHECK(app.alerts->status.active && app.alerts->status.kind == StatusKind::Airplane);
    CHECK(!mode(StatusKind::DoNotDisturb, false, 21).changed && app.alerts->status.kind == StatusKind::Airplane);
}
// Pointing at an alert means the island is wanted back: once that has gone, what is under it waits again.
void ACoveredWarningWaitsAgain() {
    using namespace Alerts;
    AppState app;
    Send(app, BatteryAlertRaised{BatteryAlertKind::BatteryLow, BatteryTitle(20), L"Click", 20}, 0);
    Send(app, StatusRaised{StatusKind::Usb, L"Connected", L"Card Reader"}, 1);
    Send(app, AlertPointed{.on = true, .yields = true}, 1);
    CHECK(Reducer::Expire(app, 1 + app.alerts->times.quick) && app.alerts->held && !app.alerts->batteryAlert.active && app.alerts->lowBattery);
    Send(app, AlertsHeld{false}, 10);
    CHECK(app.alerts->batteryAlert.active);
}
// An app can replace a notification and keep its number.
void AReplacementTakesThePlaceOfTheOldOne() {
    using namespace Alerts;
    const auto from = [](const wchar_t* app, const wchar_t* body, WindowsId id) {
        NotificationSnapshot n = Toast(app, body);
        n.windowsIds = {id};
        return NotificationsArrived{{n}};
    };
    AppState app;
    Send(app, from(L"Mail", L"Up", {1, 10}), 0);
    Send(app, from(L"Chat", L"Old", {2, 20}), 0);
    Send(app, from(L"News", L"Behind", {3, 30}), 0);
    Send(app, from(L"Chat", L"New", {2, 40}), 1);
    const auto& toasts = app.alerts->toasts;
    CHECK(toasts.size() == 2 && toasts[0].body == L"New" && toasts[0].count == 1 && (toasts[0].windowsIds == std::vector<WindowsId>{{2, 40}}));
    Send(app, from(L"Mail", L"Again", {1, 50}), 1);   // also the one that is up
    CHECK(app.alerts->notification.body == L"Again" && app.alerts->notification.count == 1);
    const Outcome out = Send(app, ShownNotification(app), 2);
    CHECK((Asked<RemoveFromWindows>(out)->ids == std::vector<WindowsId>{{1, 50}}));
}
// The banner goes at once. Whether it leaves Windows too is up to the app: see OpenNotification.
void AClickOpensTheSender() {
    using namespace Alerts;
    AppState app;
    NotificationSnapshot mail = Toast(L"Mail", L"Hello");
    mail.windowsIds = {{1, 10}};
    Send(app, NotificationsArrived{{mail}}, 0);
    const NotificationSnapshot shown = app.alerts->notification;
    const Outcome out = Send(app, NotificationOpened{shown}, 1);
    CHECK(out.changed && !app.alerts->notification.active && !Asked<RemoveFromWindows>(out));
    CHECK(Asked<OpenSender>(out) && Asked<OpenSender>(out)->app == L"Mail" && Asked<OpenSender>(out)->ids == shown.windowsIds);
    // One that has just made way for the next still opens, and leaves that one up.
    Send(app, NotificationsArrived{{mail}}, 2);
    const Outcome late = Send(app, NotificationOpened{shown}, 3);
    CHECK(!late.changed && Asked<OpenSender>(late) && app.alerts->notification.active);
}
void AnExcludedAppNoLongerWaits() {
    using namespace Alerts;
    AppState app;
    for (const wchar_t* name : {L"Mail", L"Chat", L"News"}) Send(app, NotificationsArrived{{Toast(name, L"Hello")}}, 0);
    CHECK(app.alerts->toasts.size() == 2);
    CHECK(!Send(app, AppsChosen{}, 1).changed);
    CHECK(Send(app, AppsChosen{{L"mail", L"news"}}, 1).changed && app.alerts->notification.app == L"Mail" && app.alerts->toasts.size() == 1 && app.alerts->toasts[0].app == L"News");
}
// The one that shows goes as well, or it would be back once the island was open.
void AnExcludedAppNoLongerShows() {
    using namespace Alerts;
    AppState app;
    for (const wchar_t* name : {L"Mail", L"Chat", L"News"}) Send(app, NotificationsArrived{{Toast(name, L"Hello")}}, 0);
    const Outcome next = Send(app, AppsChosen{{L"news"}}, 1);
    CHECK(app.alerts->notification.active && app.alerts->notification.app == L"News" && app.alerts->toasts.empty());
    CHECK(next.changed && next.effects.empty());   // it stays in Windows
    CHECK(app.alerts->notification.expiresAt > 1);
    CHECK(Send(app, AppsChosen{{L"mail"}}, 2).changed && !app.alerts->notification.active);
    Send(app, AlertsHeld{true}, 3);
    CHECK(Send(app, AlertsHeld{false}, 4).wake == Wake::None && !app.alerts->notification.active);
    Send(app, NotificationsArrived{{Toast(L"Mail", L"Hello")}}, 5);
    CHECK(!Send(app, AppsChosen{{L"mail"}}, 6).changed && app.alerts->notification.active);
}

// Blocked by a full-screen app, "On" is dropped, and so is the "Off" that follows. After that, it is as always.
void BlockedDoNotDisturbIsNeverTold() {
    using namespace Alerts;
    AppState app;
    const auto mode = [&](StatusKind kind, bool on, double at) { return Send(app, StatusRaised{.kind = kind, .title = L"Mode", .on = on}, at).wake; };
    const auto dnd = [&](bool on, double at) { return mode(StatusKind::DoNotDisturb, on, at); };
    const auto blocked = [&](bool seen = false) { return DoNotDisturbBlocked{app.alerts->status.revision, seen}; };
    dnd(true, 0);
    CHECK(Send(app, blocked(), 0).wake == Wake::None && !app.alerts->status.active);
    CHECK(mode(StatusKind::Airplane, false, 5) == Wake::Quiet && app.alerts->status.active);   // another mode is told of
    CHECK(dnd(false, 20) == Wake::None && app.alerts->status.kind == StatusKind::Airplane);
    CHECK(dnd(true, 30) == Wake::Pop && dnd(false, 40) == Wake::Quiet && app.alerts->status.active);
    // On again before it was off: that one is seen, so its end is as well.
    dnd(true, 50), Send(app, blocked(), 50);
    CHECK(dnd(true, 60) == Wake::Pop && dnd(false, 70) == Wake::Quiet && app.alerts->status.active);
    // Seen before it was blocked.
    dnd(true, 80), Send(app, blocked(true), 81);
    CHECK(!app.alerts->status.active && dnd(false, 90) == Wake::Quiet && app.alerts->status.active);
}
// Two settings say how long they stay: one for what is seen at a glance, one for what has to be read.
void EveryAlertStaysAsLongAsTheSettingsSay() {
    using namespace Alerts;
    CHECK(Times{}.quick == 3.5 && Times{}.toRead == 6.0);
    for (const Times times : {Times{2.0, 12.0}, Times{8.0, 3.0}}) {
        AppState app;
        Send(app, AlertTimesSet{times}, 0);
        Send(app, LockKeyPressed{true}, 100);
        CHECK(app.alerts->lockKey.expiresAt == 100 + times.quick);
        Send(app, OutputChanged{L"Headset"}, 200);
        CHECK(app.alerts->output.expiresAt == 200 + times.quick);
        for (const StatusKind kind : {StatusKind::Bluetooth, StatusKind::Usb, StatusKind::DoNotDisturb, StatusKind::Airplane}) {
            Send(app, StatusRaised{kind, L"", L""}, 300);
            CHECK(app.alerts->status.expiresAt == 300 + times.quick);
        }
        for (const BatteryAlertKind kind : {BatteryAlertKind::Charging, BatteryAlertKind::Charged}) {
            Send(app, BatteryAlertRaised{kind, L"", L"", 20}, 300);
            CHECK(app.alerts->batteryAlert.expiresAt == 300 + times.quick);
        }
        for (const BatteryAlertKind kind : {BatteryAlertKind::BatteryLow, BatteryAlertKind::LowPower}) {
            Send(app, BatteryAlertRaised{kind, L"", L"", 20}, 300);
            CHECK(app.alerts->batteryAlert.expiresAt == 300 + times.toRead);
        }
        Send(app, NotificationsArrived{{Toast(L"Mail", L"1")}}, 400);
        CHECK(app.alerts->notification.expiresAt == 400 + times.toRead);
        Send(app, NotificationsArrived{{Toast(L"Chat", L"2")}}, 400);   // with one behind it, no longer than it takes to read
        CHECK(app.alerts->notification.expiresAt == 400 + kQueuedNotificationSeconds);
    }
}
void PausedAlertsStayAway() {
    using Alerts::BatteryAlertKind;
    using Alerts::StatusKind;
    AppState s;
    const auto quiet = [&s] {
        const Alerts::State& a = *s.alerts;
        return !a.notification.active && a.toasts.empty() && !a.lockKey.active && !a.output.active && !a.status.active && !a.batteryAlert.active && !a.lowBattery;
    };
    const auto everything = [&s](double now) {
        bool woke = false;
        const auto raise = [&](StateEvent e) { woke |= Send(s, std::move(e), now).wake != Wake::None; };
        raise(Alerts::NotificationsArrived{{{.active = true, .app = L"Mail", .title = L"Hi"}}});
        raise(Alerts::LockKeyPressed{true});
        raise(Alerts::OutputChanged{L"Headset"});
        raise(Alerts::BatteryAlertRaised{BatteryAlertKind::BatteryLow, L"9% Battery", L"", 9});
        return woke;
    };
    CHECK(everything(10.0) && !quiet());
    Send(s, Alerts::AlertsPaused{100.0}, 11.0);
    CHECK(quiet());   // what is up goes too
    CHECK(!everything(12.0) && quiet());
    // Also with the island open, when some of them would wait: nothing comes late.
    Send(s, Alerts::AlertsHeld{true}, 13.0);
    everything(14.0);
    Send(s, Alerts::AlertsHeld{false}, 15.0);
    CHECK(quiet());
    // Do Not Disturb came on unseen, so nobody is told that it goes off.
    Send(s, Alerts::StatusRaised{.kind = StatusKind::DoNotDisturb, .on = true}, 16.0);
    Send(s, Alerts::StatusRaised{.kind = StatusKind::DoNotDisturb, .on = false}, 101.0);
    CHECK(quiet());
    CHECK(everything(102.0) && !quiet());   // the time is up
    Send(s, Alerts::AlertsPaused{200.0}, 103.0);
    Send(s, Alerts::AlertsPaused{}, 104.0);
    CHECK(quiet() && everything(105.0));   // resumed
}

void DismissingTakesEveryAlertDown() {
    AppState app;
    Alerts::NotificationsArrived mail;
    mail.items.push_back({.active = true, .app = L"Mail", .title = L"Hello"});
    Send(app, std::move(mail), 0);
    Send(app, Alerts::OutputChanged{L"Headset"}, 1);
    Send(app, Alerts::BatteryAlertRaised{Alerts::BatteryAlertKind::Charging, L"Charging", L"64%", 64}, 1);
    Send(app, Alerts::AlertsDismissed{}, 2);
    CHECK(!app.alerts->notification.active && !app.alerts->lockKey.active && !app.alerts->output.active && !app.alerts->status.active && !app.alerts->batteryAlert.active);
}
// What the person dismisses leaves Windows too, with all that was folded into it. What they haven't seen stays there.
void DismissedNotificationsLeaveWindows() {
    using namespace Alerts;
    AppState app;
    const auto mail = [](uint32_t id) {
        NotificationSnapshot n = Toast(L"Mail", L"Hello");
        n.windowsIds = {{id}};
        return NotificationsArrived{{n}};
    };
    const auto removed = [](const Outcome& out) {
        return out.effects.empty() ? std::vector<uint32_t>{} : Numbers(std::get<RemoveFromWindows>(out.effects.front()).ids);
    };
    Send(app, mail(1), 0);
    const AlertDismissed beforeFold = ShownNotification(app);
    Send(app, mail(2), 1);
    const Outcome stale = Send(app, beforeFold, 2);
    CHECK(!stale.changed && stale.effects.empty());
    CHECK((removed(Send(app, ShownNotification(app), 2)) == std::vector<uint32_t>{1, 2}));
    Send(app, mail(3), 3);
    const auto beforeNext = ShownNotification(app);
    CHECK((removed(Send(app, beforeNext, 4)) == std::vector<uint32_t>{3}));
    Send(app, mail(4), 5);
    CHECK(!Send(app, beforeNext, 5).changed);
    for (const auto kind : {BatteryAlertKind::BatteryLow, BatteryAlertKind::LowPower}) {
        Send(app, BatteryAlertRaised{.kind = kind, .percent = 10}, 5);
        const Outcome warning = Send(app, AlertDismissed{AlertKind::Battery, app.alerts->batteryAlert.revision}, 5.5);
        CHECK(warning.changed && warning.effects.empty() && !app.alerts->batteryAlert.active);
        CHECK(app.alerts->notification.active && (Numbers(app.alerts->notification.windowsIds) == std::vector<uint32_t>{4}));
    }
    Send(app, LockKeyPressed{true}, 6);   // covers it
    CHECK(Send(app, AlertsDismissed{}, 7).effects.empty());
    Send(app, mail(5), 8);
    CHECK(Send(app, AlertsPaused{100}, 9).effects.empty());
    Send(app, AlertsPaused{0}, 10);
    Send(app, mail(6), 11);
    const Outcome cleared = Send(app, NotificationsCleared{}, 12);
    CHECK(cleared.effects.empty());
}

void ALongBurstKeepsOnlyTheNewestWindowsIds() {
    using namespace Alerts;
    AppState app;
    Send(app, AlertsHeld{true}, 0);
    constexpr uint32_t burst = 500;
    AppState published;
    for (uint32_t id = 1; id <= burst; ++id) {
        NotificationSnapshot n = Toast(L"Mail", L"Hello");
        n.windowsIds = {{id}};
        Send(app, NotificationsArrived{{std::move(n)}}, id);
        CHECK(app.alerts->toasts.size() == 1 && app.alerts->toasts.front().windowsIds.size() <= kMaxToastIds);
        if (id == 10) published = app;
    }
    CHECK(published.alerts->toasts.front().windowsIds.size() == 10);
    Send(app, AlertsHeld{false}, burst + 1);
    CHECK(app.alerts->notification.count == burst);
    const Outcome outcome = Send(app, ShownNotification(app), burst + 2);
    const auto* removal = Asked<RemoveFromWindows>(outcome);
    CHECK(removal && std::ranges::equal(Numbers(removal->ids), std::views::iota(burst - static_cast<uint32_t>(kMaxToastIds) + 1, burst + 1)));
}
void TheSameOutputIsAnnouncedOnce() {
    AppState app;
    CHECK(Send(app, Alerts::OutputChanged{L"Headset"}, 0).changed);
    CHECK(!Send(app, Alerts::OutputChanged{L"Headset"}, 1).changed);
    CHECK(Send(app, Alerts::OutputChanged{L"Speakers"}, 1).changed);
}
// Headphones that connect and become the output are told of once, whichever of the two comes first.
void ConnectingHeadphonesIsToldOnce() {
    using namespace Alerts;
    const winrt::guid headphones{1, 0, 0, {}}, speakers{2, 0, 0, {}};
    const StatusRaised connected{.kind = StatusKind::Bluetooth, .title = L"Connected", .detail = L"Headphones", .device = headphones};
    const OutputChanged picked{L"Headphones", headphones};
    AppState app;
    Send(app, connected, 0);
    CHECK(!Send(app, picked, 1).changed && app.alerts->status.active && !app.alerts->output.active);
    Reducer::Expire(app, 10);
    CHECK(Send(app, picked, 10).wake == Wake::Pop && app.alerts->output.active);   // picked again later
    // The output first: the connection takes its place.
    app = {};
    Send(app, picked, 0);
    CHECK(Send(app, connected, 1).wake == Wake::None);
    CHECK(app.alerts->status.active && !app.alerts->output.active && app.alerts->status.expiresAt == 1 + app.alerts->times.quick);
    // An older output's alert is out of date once the headphones have taken over.
    app = {};
    Send(app, OutputChanged{L"Speakers", speakers}, 0);
    Send(app, connected, 1);
    CHECK(Send(app, picked, 2).changed && !app.alerts->output.active && app.alerts->status.active);
    // Another device, or one without an id, is not the same.
    app = {};
    Send(app, connected, 0);
    CHECK(Send(app, OutputChanged{L"Headphones", speakers}, 1).wake == Wake::Pop && app.alerts->output.active);
    app = {};
    Send(app, StatusRaised{StatusKind::Bluetooth, L"Connected", L"Headphones"}, 0);
    CHECK(Send(app, OutputChanged{L"Headphones"}, 1).wake == Wake::Pop && app.alerts->output.active);
}
void SystemReadingsArrive() {
    AppState app;
    System::Readings r;
    r.valid = true;
    r.cpu = 42.0f;
    const Outcome out = Send(app, System::Sampled{r}, 1.0);
    CHECK(out.changed && out.wake == Wake::None && app.system->valid && app.system->cpu == 42.0f);
}
void SystemReadingsAreKeptForAMinute() {
    AppState app;
    for (int i = 0; i < 100; ++i) Send(app, System::Sampled{{.valid = true, .cpu = static_cast<float>(i)}}, 1000.0 + i);
    const std::vector<System::Past>& past = app.system->past;
    CHECK(past.back().level[System::kCpu] == 99.0f && past.back().at == 1099.0);
    CHECK(1099.0 - past.front().at >= System::kMinute && past.size() < 70);
    Send(app, System::Sampled{}, 1100.0);   // not measured yet
    CHECK(app.system->past.back().at == 1099.0);
    Send(app, System::Sampled{{.valid = true}}, 9000.0);   // the page was closed for long
    CHECK(app.system->past.size() == 1);
}

void ALowBatteryBeatsAndThenRests() {
    using namespace Alerts;
    CHECK(BeatsIn(Times{}.toRead) == 4.0f && BeatsIn(4.0) == 2.0f && BeatsIn(5.0) == 3.0f && BeatsIn(1.0) == 1.0f);
    for (const double seconds : {4.0, 5.0, 6.0, 8.0, 10.0, 15.0, 20.0}) {   // as in the settings
        const float beats = BeatsIn(seconds), over = kFirstBeat + kBeatEvery * beats;
        CHECK(LowBatteryBeat(0.3f, beats).ring == 0.0f);   // still coming up
        CHECK(over <= seconds + 0.001 && LowBatteryBeat(over + 0.01f, beats).ring == 0.0f);   // none is cut off
        float ring = 0.0f, jump = 0.0f;
        int count = 0;
        Beat last;
        for (float t = 0.0f; t < seconds; t += 0.01f) {
            const Beat b = LowBatteryBeat(t, beats);
            ring = std::max(ring, b.ring);
            jump = std::max(jump, std::fabs(b.ring - last.ring));
            count += b.ring > 0.3f && last.ring <= 0.3f;
            last = b;
        }
        CHECK(ring > 0.6f && jump < 0.12f && count == static_cast<int>(beats));   // nothing blinks
    }
}

// The loop sleeps until then, so nothing that ends by itself may be missing.
void TheNextToEndIsKnown() {
    AppState app;
    CHECK(Reducer::NextExpiry(app) == kForever);
    app.alerts.Edit().status = {.active = true, .expiresAt = 100.0};
    app.alerts.Edit().output = {.active = false, .expiresAt = 5.0};
    CHECK(Reducer::NextExpiry(app) == 100.0);
    app.media.Edit().available = true;
    Send(app, Media::Pressed{Media::Button::PlayPause}, 8.0);
    CHECK(Reducer::NextExpiry(app) == 8.0 + Media::kPlayPatience);
    Send(app, VolumeDragged{0.5f, false}, 8.2);
    CHECK(Reducer::NextExpiry(app) == 8.0 + Media::kPlayPatience);   // a held slider never gives up
    Send(app, VolumeDragged{0.5f, true}, 8.2);
    CHECK(Reducer::NextExpiry(app) == 8.2 + kVolumePatience);
    // Each is over right after its time, and then no longer counts: otherwise the loop would never rest.
    double at = 0.0;
    for (int i = 0; i < 3; ++i) {
        const double next = Reducer::NextExpiry(app);
        CHECK(next > at && next < kForever && !Reducer::Expire(app, next - 0.001));
        Reducer::Expire(app, next + 0.001);
        at = next;
    }
    CHECK(Reducer::NextExpiry(app) == kForever && !app.alerts->status.active && !app.media->playing.wanted && !app.audio->level.wanted);
}

// An alert that was flicked away makes room at once: what waited under it gets its own time from then on, not what was
// added for the wait. Something else that comes up arrives with a bump; the island going back to small doesn't.
void WhatWasUnderAFlickedAlertGetsItsTime() {
    using namespace Alerts;
    AppState app;
    Send(app, AlertsHeld{true}, 0);
    Send(app, NotificationsArrived{{Toast(L"Mail", L"1")}}, 1);
    Send(app, BatteryAlertRaised{.kind = BatteryAlertKind::BatteryLow, .percent = 9}, 1);
    Send(app, AlertsHeld{false}, 10);
    CHECK(app.alerts->notification.expiresAt > 20.0);
    const Outcome dismissed = Send(app, AlertDismissed{AlertKind::Battery, app.alerts->batteryAlert.revision}, 11);
    CHECK(dismissed.wake == Wake::Pop && dismissed.effects.empty());
    CHECK(!app.alerts->batteryAlert.active && std::fabs(app.alerts->notification.expiresAt - 17.0) < 0.01);
    CHECK(Send(app, ShownNotification(app), 12).wake == Wake::None);
    // One that was nearly over is still there for long enough to be seen.
    Send(app, NotificationsArrived{{Toast(L"Mail", L"2")}}, 20);
    Send(app, LockKeyPressed{true}, 25);
    Send(app, AlertDismissed{AlertKind::LockKey, app.alerts->lockKey.revision}, 26);
    CHECK(std::fabs(app.alerts->notification.expiresAt - 28.0) < 0.01);
    Send(app, NotificationsArrived{{Toast(L"Chat", L"3")}}, 26.5);
    CHECK(Send(app, ShownNotification(app), 27).wake == Wake::Pop && app.alerts->notification.active);
    Send(app, ShownNotification(app), 28);
    Send(app, LockKeyPressed{true}, 30);
    CHECK(Send(app, AlertDismissed{AlertKind::LockKey, app.alerts->lockKey.revision}, 31).wake == Wake::None);
    // One that had hardly to wait for it isn't cut short.
    app = {};
    Send(app, NotificationsArrived{{Toast(L"Mail", L"1")}}, 0);
    Send(app, LockKeyPressed{true}, 1);
    Send(app, AlertDismissed{AlertKind::LockKey, app.alerts->lockKey.revision}, 1.5);
    CHECK(std::fabs(app.alerts->notification.expiresAt - 6.0) < 0.01);
    Send(app, LockKeyPressed{true}, 2);   // and again: only what this one added goes
    Send(app, AlertDismissed{AlertKind::LockKey, app.alerts->lockKey.revision}, 2.5);
    CHECK(std::fabs(app.alerts->notification.expiresAt - 6.0) < 0.01);
}

int main() {
    WhatWasUnderAFlickedAlertGetsItsTime();
    AnExcludedAppNoLongerShows();
    ALowBatteryWarningGoesOnceItIsOver();
    TheNextToEndIsKnown();
    ALowBatteryBeatsAndThenRests();
    AnIdenticalPollChangesNothing();
    EachRunOfASongCounts();
    ASongMayHaveBegunAgain();
    NewTrackOnlyWhenOneStarts();
    ASongStartsOnce();
    PickingASourceIsNotANewTrack();
    ABackwardsJumpWaitsForASecondPoll();
    JitterThatGoesAwayIsNeverShown();
    AForwardSeekShowsAtOnce();
    ALocalSeekHoldsUntilThePlayerReports();
    ASeekWhilePausedStays();
    ARefusedSeekIsTakenBack();
    EachSeekHasItsOwnAnswer();
    ALateRefusalLeavesWhatThePlayerSaid();
    PausingWithAnOldReportStaysInPlace();
    OnlyVideosSkipSeconds();
    AClickStaysWithItsPlayer();
    TwoQuickClicksDontFlicker();
    PlayAnswersTheClickAtOnce();
    EachCommandGoesToThePlayerThatShowed();
    ShuffleAndRepeatAnswerToo();
    ASkipSaysWhichWayTheSongsGo();
    MediaGoneClears();
    SourcesKeptWhenUnreadable();
    NotificationsFoldAndQueue();
    ANoisyAppMakesWay();
    NotificationsWaitForAnOpenIsland();
    ALowBatteryWaitsForAnOpenIsland();
    AnAlertIsThereForThePointer();
    ThePlayersOwnNotificationsAreLeftOut();
    OnlyOneAppFoldsIntoABanner();
    TheQueueIsBounded();
    CapsLockPopsOnceAndFollowsPresses();
    TheOtherLockKeyTakesOver();
    ModesTurnAroundInPlace();
    ModesReplaceEarlierQuickAlerts();
    TheLatestBatteryOrStatusAlertTakesThePill();
    ABlockedAlertTakesNothingWithIt();
    ACoveredWarningWaitsAgain();
    AReplacementTakesThePlaceOfTheOldOne();
    AClickOpensTheSender();
    AnExcludedAppNoLongerWaits();
    BlockedDoNotDisturbIsNeverTold();
    LyricsForAnotherSongAreDropped();
    PausedAlertsStayAway();
    DismissingTakesEveryAlertDown();
    DismissedNotificationsLeaveWindows();
    ALongBurstKeepsOnlyTheNewestWindowsIds();
    TheSameOutputIsAnnouncedOnce();
    ConnectingHeadphonesIsToldOnce();
    OneAlertAtATime();
    EveryAlertStaysAsLongAsTheSettingsSay();
    SystemReadingsArrive();
    SystemReadingsAreKeptForAMinute();
    std::printf(g_failures ? "%d check(s) failed\n" : "all reducer tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
