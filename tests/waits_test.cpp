// Tests for how long the background tasks sleep when nobody wakes them (see build/build.py --test).

bool Rings(Signal& signal, int ms = 50) {
    static std::atomic<int> answer;
    answer = -1;
    Tasks::Run([](Signal& s, int ms) -> Task<> { answer = co_await s.Wait(ms) ? 1 : 0; }(signal, ms));
    for (int i = 0; i < 2000 && answer < 0; ++i) Sleep(1);
    return answer == 1;
}

void PlayersSayWhenSomethingChanges() {
    CHECK(Media::MediaWaitMs({.reachable = true}) == 30000);
    CHECK(Media::MediaWaitMs({.reachable = false}) == 1500);                          // asks for the players again
    CHECK(Media::MediaWaitMs({.reachable = true, .awaitingCover = true}) == 150);
    CHECK(Media::MediaWaitMs({.reachable = true, .titleFromWindow = true}) == 1500);  // nothing tells when a caption changes
    CHECK(Media::MediaWaitMs({.reachable = true, .coverCheckSec = 0.8}) == 800);      // a late cover, just after a new song
    CHECK(Media::MediaWaitMs({.reachable = true, .coverCheckSec = -3.0}) == 1);
    CHECK(Media::MediaWaitMs({.reachable = true, .coverCheckSec = 55.0}) == 30000);
    // Behind a full-screen app, only the players' own word counts, but for the cover of a song that just began.
    CHECK(Media::MediaWaitMs({.reachable = true, .behind = true}) == Signal::kForGood);
    CHECK(Media::MediaWaitMs({.reachable = true, .titleFromWindow = true, .behind = true}) == Signal::kForGood);
    CHECK(Media::MediaWaitMs({.reachable = true, .awaitingCover = true, .behind = true}) == 150);
}
void BehindMeansNobodySeesIt() {
    CHECK(!OutOfSight());
    g_store.view.front = FrontFacts{.covers = true, .autoHide = true};
    CHECK(OutOfSight());
    g_store.view.fullscreenOverrideVisible = true;   // brought up with the hotkey
    CHECK(!OutOfSight());
    g_store.view.fullscreenOverrideVisible = false;
    g_store.view.pinnedExpanded = true;
    CHECK(!OutOfSight());
    g_store.view.pinnedExpanded = false;
    g_store.view.front = FrontFacts{};
}
void NotificationsAreReadWhenOneArrives() {
    CHECK(Alerts::NotificationsWaitMs(false, true, false) == 30000);
    CHECK(Alerts::NotificationsWaitMs(false, true, true) == 1500);    // its words may still come
    CHECK(Alerts::NotificationsWaitMs(true, true, false) == 200);     // the event may come before the notification
    CHECK(Alerts::NotificationsWaitMs(false, false, false) == 1500);  // no event, or one that has let us down
    using std::chrono::seconds;
    CHECK(Alerts::CameUnannounced(false, false, seconds(9)) && !Alerts::CameUnannounced(true, false, seconds(9)) && !Alerts::CameUnannounced(false, false, seconds(1)));
    CHECK(!Alerts::CameUnannounced(false, true, seconds(9)));   // one that stays without words says nothing about the events
}

namespace TestWnf {
using namespace Alerts;
struct Registration {
    ULONG64 name;
    bool succeeds = false;
    bool leavesHandle = false;
    Wnf::Callback callback = nullptr;
    int released = 0;
};
Registration dnd{DoNotDisturbWatch::kActiveProfileChanged};
Registration published{kWnfToastPublished};
Registration center{kWnfNotifications};

Wnf::Status NTAPI Subscribe(void** handle, ULONG64 name, ULONG, Wnf::Callback callback, void*, const void*, ULONG, ULONG) {
    for (auto* registration : {&dnd, &published, &center}) {
        if (registration->name != name) continue;
        if (registration->succeeds || registration->leavesHandle) *handle = registration;
        if (!registration->succeeds) return -1;
        registration->callback = callback;
        return 0;
    }
    return -1;
}

Wnf::Status NTAPI Unsubscribe(void* handle) {
    auto& registration = *static_cast<Registration*>(handle);
    ++registration.released;
    registration.callback = nullptr;
    return 0;
}

Wnf::Status NTAPI Query(const ULONG64* name, const void*, const void*, ULONG*, void* buffer, ULONG* size) {
    if (*name != dnd.name || *size < sizeof(int)) return -1;
    const int profile = 1;
    std::memcpy(buffer, &profile, sizeof(profile));
    *size = sizeof(profile);
    return 0;
}
}

void NotificationSubscriptionsReleasePartialSetup() {
    using namespace TestWnf;
    g_notificationsWake.Clear();
    dnd.succeeds = true;
    published.leavesHandle = true;
    center.succeeds = true;
    {
        const NotificationSubscriptions subscriptions({Subscribe, Unsubscribe, Query});
        CHECK(g_isDnDActive && DoNotDisturbWatch::initialized);
        CHECK(!subscriptions.HasToastPublicationEvents() && center.callback);
        CHECK(published.released == 1 && dnd.released == 0 && center.released == 0);
        if (center.callback) center.callback(center.name, 0, nullptr, nullptr, nullptr, 0);
        CHECK(WaitForSingleObject(g_notificationsWake.Handle(), 0) == WAIT_OBJECT_0);
    }
    CHECK(dnd.released == 1 && published.released == 1 && center.released == 1);
    CHECK(!dnd.callback && !published.callback && !center.callback);

    dnd.succeeds = false;
    published.succeeds = true;
    published.leavesHandle = false;
    center.succeeds = false;
    {
        const NotificationSubscriptions subscriptions({Subscribe, Unsubscribe});
        CHECK(subscriptions.HasToastPublicationEvents());
        CHECK(!g_isDnDActive && !DoNotDisturbWatch::initialized);
    }
    CHECK(dnd.released == 1 && published.released == 2 && center.released == 1);
    // The first news of it counts as well: what shows goes, but nothing tells that it came on.
    TakePosted();
    const int on = 1;
    DoNotDisturbWatch::Changed(DoNotDisturbWatch::kActiveProfileChanged, 0, nullptr, nullptr, &on, sizeof(on));
    const auto posted = TakePosted();
    CHECK(posted.size() == 1 && std::holds_alternative<NotificationsCleared>(posted[0]) && g_isDnDActive);
    {
        const NotificationSubscriptions subscriptions({Subscribe, nullptr, Query});
        CHECK(!subscriptions.HasToastPublicationEvents() && !published.callback);
        CHECK(g_isDnDActive && DoNotDisturbWatch::initialized);
    }
    CHECK(published.released == 2);
    g_isDnDActive = false;
    DoNotDisturbWatch::initialized = false;
}

void ANotificationHasTwoLines() {
    using namespace Alerts;
    const auto lines = [](const wchar_t* app, const wchar_t* title, std::wstring body = L"", int age = 5) {
        NotificationSnapshot n{.app = app, .title = title, .body = std::move(body)};
        return FinishText(n, std::chrono::seconds(age)) == Toast::Show ? n.title + L"|" + n.body : L"(later)";
    };
    CHECK(lines(L"Mail", L"Hello", L"A message") == L"Hello|A message" && lines(L"Mail", L"Hello") == L"Hello|");
    CHECK(lines(L"Mail", L"") == L"Mail|" && lines(L"Mail", L"", L"A message") == L"Mail|A message" && lines(L"", L"") == L"New notification|");
    CHECK(lines(L"Mail", L"", L"", 1) == L"(later)" && lines(L"Mail", L"Hello", L"", 1) == L"Hello|" && lines(L"Mail", L"", L"A message", 1) == L"Mail|A message");   // only the words are waited for
    CHECK(lines(kNoName, L"") == L"(later)" && lines(kNoName, L"Hello") == L"Hello|");   // its words may still come
    CHECK(lines(kNoName, L"", L"A message") == std::wstring(kNoName) + L"|A message");
    CHECK(lines(L"Mail", L"Hello", std::wstring(200, L'x')) == L"Hello|" + std::wstring(120, L'x') + L"...");
    CHECK(FromAConsole(L"Windows PowerShell") && FromAConsole(L"C:\\Windows\\cmd.exe") && !FromAConsole(L"Mail"));
    CHECK(FromAChosenApp({}, L"Mail", L"") && FromAChosenApp({L"discord"}, L"Discord", L""));
    CHECK(FromAChosenApp({L"outlook"}, L"Mail", L"Microsoft.OutlookForWindows") && !FromAChosenApp({L"discord"}, L"Mail", L""));
}
void LyricsAreLookedUpWhenTheyShow() {
    AppState song;
    song.media.Edit().title = L"A Song";
    Rings(Lyrics::g_lyricsWake, 1);
    Lyrics::LyricsOnScreen(song, 100.0);
    CHECK(Rings(Lyrics::g_lyricsWake) && Lyrics::LyricsShowing(102.0) && !Lyrics::LyricsShowing(104.0));
    for (int i = 1; i < 5; ++i) Lyrics::LyricsOnScreen(song, 100.0 + i * 0.1);
    CHECK(!Rings(Lyrics::g_lyricsWake));
    song.media.Edit().endTicks = 100;   // another version of it
    Lyrics::LyricsOnScreen(song, 100.5);
    CHECK(Rings(Lyrics::g_lyricsWake));
    song.media.Edit().title = L"Another";
    Lyrics::LyricsOnScreen(song, 100.6);
    CHECK(Rings(Lyrics::g_lyricsWake));
    Lyrics::LyricsOnScreen(song, 160.0);   // away for a while: a failed one may be tried again
    CHECK(Rings(Lyrics::g_lyricsWake));
}

// Kept lyrics without times are shown at once, and asked for again when they are some days old.
Lyrics::Answer g_answer;
int g_asked = 0;
void OldWordsStayUntilThereAreBetterOnes() {
    using namespace Lyrics;
    wchar_t temp[MAX_PATH] = {};
    GetTempPathW(ARRAYSIZE(temp), temp);
    const std::wstring path = std::format(L"{}island-waits-{}\\lyrics", std::wstring(temp), GetCurrentProcessId());
    Media::State& song = StateStore::app.media.Edit();
    song.available = true, song.title = L"Night Bus", song.artist = L"The Band", song.endTicks = 2000000000;
    PublishState();
    const SongKey key = SongKey::Of(L"Night Bus", L"The Band", L"", 200);
    const auto play = [&](int daysOld, Answer answer) {
        CacheFolder(path).Keep({.key = key, .savedAt = UnixNowSeconds() - daysOld * 24 * 3600, .lines = LyricsLines({{.text = L"old"}})}, L"", L"");
        g_answer = std::move(answer), g_asked = 0;
        TakePosted();
        static std::atomic<bool> done;
        done = false;
        Tasks::Run([](std::wstring path) -> Task<> {
            LyricsWatch watch(path, [](Wanted) -> Task<Answer> { ++g_asked; co_return g_answer; });
            for (int wait = 1; wait != Signal::kForGood; ) {
                g_lyricsShownAt = NowSeconds();
                wait = co_await watch.Look();
                if (wait > 1) co_await Pause(wait);
            }
            done = true;
        }(path));
        for (int i = 0; i < 8000 && !done; ++i) Sleep(1);
        CHECK(done);
        std::wstring shown;
        for (const StateEvent& event : TakePosted()) {
            const auto* lyrics = std::get_if<LyricsChanged>(&event);
            if (lyrics) shown += (lyrics->lyrics.fetching ? L"..." : lyrics->lyrics.lines.empty() ? L"none" : lyrics->lyrics.lines[0].text) + L"|";
        }
        return shown;
    };
    const auto found = [](const wchar_t* text, bool synced) { return Found{.score = 1, .synced = synced, .lines = {{.timeMs = synced ? 1000 : -1, .text = text}}}; };
    CHECK(play(1, {found(L"new", true)}) == L"old|" && g_asked == 0);
    CHECK(play(5, {found(L"new", false)}) == L"old|" && g_asked == 1);
    CHECK(play(5, {}) == L"old|" && g_asked == 1);
    CHECK(play(5, {.heard = false}) == L"old|" && g_asked == 1);
    CHECK(play(5, {found(L"new", true)}) == L"old|new|" && g_asked == 1);
    // A search that was cut short isn't kept, so the next time it asks again.
    CHECK(play(5, {found(L"new", false), false}) == L"old|" && g_asked == 1);
    const auto kept = CacheFolder(path).Exact(key, UnixNowSeconds());
    CHECK(kept && kept->WorthAskingAgain(UnixNowSeconds()) && kept->lines[0].text == L"old");
    CacheFolder(path).Clear();
    ForEachFile(path + L"\\*", [&](const WIN32_FIND_DATAW& file) { CHECK(!file.cFileName[0]); });
    RemoveDirectoryW(path.c_str());
    RemoveDirectoryW(path.substr(0, path.find_last_of(L'\\')).c_str());
}
// Another version of a song can have its title and artist. Its album and length say so, but those can also just come late.
void AnotherVersionIsLookedUp() {
    using namespace Lyrics;
    static std::atomic<int> s_asked;
    static std::atomic<bool> s_done;
    s_asked = 0, s_done = false;
    const auto play = [](const wchar_t* album, int seconds) {
        Media::State& song = StateStore::app.media.Edit();
        song.available = true, song.title = L"Night Bus", song.artist = L"The Band", song.albumTitle = album, song.endTicks = seconds * kTicksPerSecond;
        PublishState();
    };
    Tasks::Run([](auto play) -> Task<> {
        LyricsWatch watch(L"", [](Wanted) -> Task<Answer> { ++s_asked; co_return Answer{Found{.score = 1, .synced = true, .lines = {{.timeMs = 1000, .text = L"words"}}}}; });
        const auto askedAfter = [&](const wchar_t* album, int seconds) -> Task<int> {
            play(album, seconds);
            for (int wait = 1; wait == 1;) g_lyricsShownAt = NowSeconds(), wait = co_await watch.Look();
            co_return s_asked.load();
        };
        CHECK(co_await askedAfter(L"", 200) == 1);
        CHECK(co_await askedAfter(L"Songs", 202) == 1 && co_await askedAfter(L"", 0) == 1);   // late, or gone for a moment
        CHECK(co_await askedAfter(L"Songs", 206) == 1);    // as a live stream does. Looked at again later
        CHECK(co_await askedAfter(L"Songs", 260) == 2);
        CHECK(co_await askedAfter(L"Songs", 150) == 3);
        CHECK(co_await askedAfter(L"Live", 150) == 3);     // kept: it is as long
        s_done = true;
    }(play));
    for (int i = 0; i < 15000 && !s_done; ++i) Sleep(1);
    CHECK(s_done);
    TakePosted();
}
// A click on a notification opens its app. One that only has the same name doesn't take the notification out of Windows.
void AnotherAppOfThatNameIsNotTheSender() {
    using namespace Alerts;
    const std::wstring packaged = L"Maker.Notes_8wekyb3d8bbwe!App", other = L"Somebody.Notes_1a2b3c4d5e6f7!App";
    CHECK(FitOf(packaged, L"Notes", {L"", packaged}, L"ApplicationFrameHost") == Fit::ById && FitOf(L"maker.notes", L"Notes", {L"Maker.Notes", L""}, L"Notes") == Fit::ById);
    CHECK(FitOf(packaged, L"Notes", {L"", other}, L"Notes") == Fit::No && FitOf(packaged, L"Notes", {L"", L""}, L"Notes") == Fit::No);   // it is started by its id
    CHECK(FitOf(L"Maker.Notes", L"Notes", {L"", L""}, L"Notes") == Fit::ByName && FitOf(L"", L"Notes", {L"", L""}, L"Notes") == Fit::ByName);
    CHECK(FitOf(L"Maker.Notes", L"Notes", {L"", L""}, L"Chat") == Fit::No && FitOf(L"", L"", {L"", L""}, L"") == Fit::No);
}
// The next song waits for this, so it stops when nobody wants to know any more.
void ASkippedSongIsNotAskedFor() {
    using namespace Lyrics;
    static int s_asked;
    static std::atomic<int> s_over;
    static std::atomic<bool> s_heard;
    const auto play = [](const wchar_t* title) {
        StateStore::app.media.Edit().title = title;
        PublishState();
    };
    const auto ask = [&](Get get) {
        play(L"Night Bus");
        s_asked = 0, s_over = -1;
        Tasks::Run([](Get get) -> Task<> {
            const Answer answer = co_await AskAll({.title = L"Night Bus", .artist = L"The Band", .seconds = 200}, get);
            s_heard = answer.heard;
            s_over = answer.over ? 1 : 0;
        }(get));
        for (int i = 0; i < 5000 && s_over < 0; ++i) Sleep(1);
        return s_over == 1;
    };
    CHECK(!ask([](std::wstring) -> Task<HttpResult> { ++s_asked; co_return HttpResult{true, 404}; }) && s_asked == 3 && s_heard);
    CHECK(!ask([](std::wstring) -> Task<HttpResult> { ++s_asked; co_return HttpResult{true, 200, "<html>Sign in</html>"}; }) && s_asked == 1 && !s_heard);   // it is asked again later
    CHECK(ask([](std::wstring) -> Task<HttpResult> {
        ++s_asked;
        StateStore::app.media.Edit().title = L"Another";
        PublishState();
        co_return HttpResult{true, 404};
    }) && s_asked == 1);
    CHECK(ask([](std::wstring) -> Task<HttpResult> {   // nor is a failed one tried again
        ++s_asked;
        StateStore::app.media.Edit().title = L"Another";
        PublishState();
        co_return HttpResult{};
    }) == false && s_asked == 1);
    // Lyrics are turned off meanwhile: during a question, and before a failed one is tried again.
    const auto before = CurrentSettings();
    static const auto turnOff = [] {
        auto off = std::make_shared<Settings>(*CurrentSettings());
        off->collapsedLyrics = off->lyricsButton = false;
        g_publishedSettings = off;
    };
    CHECK(ask([](std::wstring) -> Task<HttpResult> { ++s_asked, turnOff(); co_return HttpResult{true, 404}; }) && s_asked == 1);
    g_publishedSettings = before;
    ask([](std::wstring) -> Task<HttpResult> {
        if (++s_asked == 1) Tasks::Run([]() -> Task<> { co_await Pause(150); turnOff(); }());
        co_return HttpResult{};
    });
    CHECK(s_asked == 1);
    g_publishedSettings = before;
}
void WeatherComesBackSoonAfterSleep() {
    CHECK(Weather::RetryMs(0, true) == 5000 && Weather::RetryMs(1, true) == 10000 && Weather::RetryMs(3, true) == 60000);
    CHECK(Weather::RetryMs(0, false) == 60000 && Weather::RetryMs(3, false) == 900000 && Weather::RetryMs(50, true) == 900000);
}

int main() {
    Tasks::Start();
    OldWordsStayUntilThereAreBetterOnes();
    AnotherVersionIsLookedUp();
    ASkippedSongIsNotAskedFor();
    WeatherComesBackSoonAfterSleep();
    PlayersSayWhenSomethingChanges();
    BehindMeansNobodySeesIt();
    NotificationsAreReadWhenOneArrives();
    NotificationSubscriptionsReleasePartialSetup();
    ANotificationHasTwoLines();
    AnotherAppOfThatNameIsNotTheSender();
    LyricsAreLookedUpWhenTheyShow();
    Tasks::Stop(3000);
    if (!g_failures) std::printf("all wait tests passed\n");
    return g_failures ? 1 : 0;
}
