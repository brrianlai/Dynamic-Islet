// Tests for what is read from the internet: LRCLIB's lyrics (see build/build.py --test). tests/fuzz tries the odd cases.

Lyrics::Found Pick(const char* body, const wchar_t* title = L"Night Bus", const wchar_t* artist = L"The Band", int seconds = 200) {
    Lyrics::Found pick;
    Consider(body, {.title = title, .artist = artist, .seconds = seconds}, false, pick);
    return pick;
}

void TheClosestSongWins() {
    const Lyrics::Found pick = Pick(R"([
        {"trackName": "Night Bus", "artistName": "The Band", "duration": 260, "syncedLyrics": "[00:01.00] too long"},
        {"trackName": "Day Train", "artistName": "The Band", "duration": 200, "syncedLyrics": "[00:01.00] another song"},
        {"trackName": "Night Bus", "artistName": "The Band", "duration": 200, "instrumental": true, "syncedLyrics": "[00:01.00] none"},
        {"trackName": "Night Bus", "artistName": "The Band", "duration": 200.4, "plainLyrics": "only text"},
        {"trackName": "Night Bus", "artistName": "The Band", "duration": 201, "instrumental": false,
         "syncedLyrics": "[00:01.50] first\n[00:12.345] second"}])");
    CHECK(pick && pick.synced && pick.lines.size() == 2);
    CHECK(pick.lines[0].timeMs == 1500 && pick.lines[0].text == L"first" && pick.lines[1].timeMs == 12345);
}
// What isn't from LRCLIB says nothing about the song. An empty list does.
void OnlyItsOwnAnswersCount() {
    const auto counts = [](const char* body) { Lyrics::Found best; return Consider(body, {.title = L"Night Bus", .artist = L"The Band"}, false, best); };
    CHECK(counts("[]") && counts(R"({"trackName": "Night Bus"})") && counts(R"([{"trackName": "Another"}])"));
    for (const char* other : {"<!DOCTYPE html><html></html>", "", "{}", R"({"message": "Down for maintenance"})", "[1, 2]", "null", R"([{"trackName": "Night B)"}) CHECK(!counts(other));
}
// Another song of the same name can be just as long. No lyrics are better than somebody else's.
void SomebodyElsesSongIsNotIt() {
    const char* theirs = R"([{"trackName": "Night Bus", "artistName": "Other People feat. A Drummer", "duration": 199, "syncedLyrics": "[00:01.00] theirs"}])";
    CHECK(!Pick(theirs));
    CHECK(!Pick(R"([{"trackName": "Night Bus", "artistName": "Other People", "duration": 200, "syncedLyrics": "[00:01.00] theirs"}])"));
    CHECK(Pick(theirs, L"Night Bus", L"Other People"));   // who sings along with them doesn't matter
    CHECK(!Pick(theirs, L"Night Bus", L""));              // nobody knows whose it is
    // A title with the artist in it is enough. Otherwise, there is nothing to ask.
    const auto asked = [](const wchar_t* title) { return Lyrics::Questions({title, L"", L"", 199}, Lyrics::Cleaned({title, L"", L"", 199})); };
    const auto questions = asked(L"Other People - Night Bus");
    CHECK(questions.size() == 2 && questions[0].exact && questions[1].sure);
    for (const Lyrics::Question& question : questions) CHECK(question.wanted.artist == L"Other People" && question.wanted.title == L"Night Bus");
    CHECK(asked(L"Night Bus").empty());
}
void NamesInsideTextAreText() {
    // Looking for "syncedLyrics":" in the raw answer would find it inside other text too.
    const Lyrics::Found pick = Pick(R"({"trackName": "Night Bus", "artistName": "The Band", "duration": 200,
        "albumName": "\"syncedLyrics\":\"[00:01.00] fake\"", "syncedLyrics": null, "plainLyrics": "real"})");
    CHECK(pick && !pick.synced && pick.lines.size() == 1 && pick.lines[0].text == L"real");
}
void EveryCharacterSurvives() {
    const Lyrics::Found pick = Pick(R"({"trackName": "Night Bus", "artistName": "The Band", "duration": 200,
        "plainLyrics": "caf\u00e9 \ud83c\udfb5\nhalf \ud83c of one"})");
    CHECK(pick.lines.size() == 2 && pick.lines[0].text == L"caf\u00e9 \U0001F3B5" && pick.lines[1].text == L"half \uFFFD of one");
}
void WordsAreTimed() {
    const Lyrics::Found pick = Pick(R"({"trackName": "Night Bus", "artistName": "The Band", "duration": 200, "syncedLyrics": "[00:01.00] a b",
        "lyricsfile": "version: 1\nlines:\n- text: one two\n  start_ms: 1000\n  end_ms: 2000\n  words:\n  - text: one\n    start_ms: 1000\n  - text: two\n    start_ms: 1500\n"})");
    CHECK(pick.synced && pick.lines.size() == 1 && pick.lines[0].words.size() == 2);
    CHECK(pick.lines[0].words[1].startMs == 1500 && pick.lines[0].words[1].charStart == 4);
}
void BrokenAnswersGiveNothing() {
    for (const char* body : {"", "[", "null", "<html>busy</html>", "{\"plainLyrics\": \"cut off", "[[[[[[[[[[[[[[[[[[[[[[]]]]]]]]]]]]]]]]]]]]]]"}) {
        CHECK(!Pick(body));
    }
    std::string many = "[";
    for (int i = 0; i < 300000; ++i) many += "[],";
    CHECK(!Pick((many + "[]]").c_str()));
}

void NamesAreCleaned() {
    using namespace Lyrics;
    for (const auto& [name, clean] : std::vector<std::pair<const wchar_t*, const wchar_t*>>{
             {L"Song (feat. X) - Remastered 2011 | Channel", L"Song"}, {L"Song [Official Video](Live)", L"Song"}, {L"Song (Reprise)", L"Song (Reprise)"},
             {L"One - Two", L"One - Two"}, {L" - Live", L"- Live"}, {L"Song (unclosed", L"Song (unclosed"}, {L"(Live) Song", L"Song"}, {L"(Live)", L""},
             {L"Night Fever (Stayin' Alive)", L"Night Fever (Stayin' Alive)"}, {L"Song (Credits)", L"Song (Credits)"}, {L"Song (Dancing with Myself)", L"Song (Dancing with Myself)"},
             {L"Song (with X) [Remixed]", L"Song"}, {L"Song - From \"Film\"", L"Song"}, {L"Song (Official Music Video) [4K]", L"Song"}, {L"Song (2011 Remaster)", L"Song"}, {L"Song (Visualizer)", L"Song"}, {L"Song (Visualiser)", L"Song"}}) {
        CHECK(CleanTitle(name) == clean);
    }
    for (const auto& [name, main] : std::vector<std::pair<const wchar_t*, const wchar_t*>>{
             {L"A, B", L"A"}, {L"A feat. B", L"A"}, {L"A - Topic", L"A"}, {L"BandVEVO", L"Band"}, {L"VEVO", L"VEVO"}, {L"Queen Official", L"Queen"}, {L"A x B & C", L"A"},
             {L"Maxx", L"Maxx"}, {L", B", L", B"}, {L" \u00c9mile \u00d7 B", L"\u00c9mile"}}) {
        CHECK(MainArtist(name) == main);
    }
    CHECK(CompareNames(L"Don't Stop!", L"don t  stop") == Alike::Same && CompareNames(L"Night Bus", L"Night Bus (Live)") == Alike::Partly);
    CHECK(CompareNames(L"Beyonc\u00e9", L"Beyonce") == Alike::Same && CompareNames(L"Sigur R\u00f3s", L"sigur ros") == Alike::Same);
    CHECK(CompareNames(L"Simon & Garfunkel", L"Simon and Garfunkel") == Alike::Same && CompareNames(L"\u5b87\u591a\u7530\u30d2\u30ab\u30eb", L"\u5b87\u591a\u7530\u30d2\u30ab\u30eb") == Alike::Same);
    CHECK(MainArtist(L"The Band \u2014 The Album") == L"The Band");   // Apple Music puts the album there
    CHECK(CompareNames(L"Night Bus", L"Day Bus") == Alike::No && CompareNames(L"?!", L"?!") == Alike::No);
}
void AskedInOrder() {
    using namespace Lyrics;
    const auto paths = [](const Wanted& playing, const Wanted& clean) {
        std::wstring all;
        for (const Question& q : Questions(playing, clean)) all += (q.exact ? L"!" : L"?") + q.path + L"\n";
        return all;
    };
    const Wanted song{L"Night Bus (Live)", L"A, B", L"Songs & More", 200}, clean{.title = L"Night Bus", .artist = L"A", .seconds = 200};
    CHECK(paths(song, clean) == L"!/api/get?track_name=Night%20Bus%20%28Live%29&artist_name=A%2C%20B&album_name=Songs%20%26%20More&duration=200\n"
                                L"!/api/get?track_name=Night%20Bus&artist_name=A&duration=200\n"
                                L"?/api/search?q=Night%20Bus%20A\n?/api/search?track_name=Night%20Bus\n");
    CHECK(Questions({L"One", L"A"}, {L"One", L"A"}).size() == 3);   // nothing to clean
}
// A video's title often has the artist in it, and its channel may be somebody else's.
void AVideoNamesItsArtist() {
    using namespace Lyrics;
    const auto own = Cleaned({L"The Band - Night Bus (Official Video)", L"The Band Official", L"", 200});
    CHECK(own.title == L"Night Bus" && own.artist == L"The Band" && own.seconds == 200);
    const auto other = Cleaned({L"The Band \u2013 Night Bus", L"Some Label", L"", 200});
    CHECK(other.title == L"The Band \u2013 Night Bus" && other.artist == L"Some Label");   // or it is a song with a dash in it
    const auto both = InTitle(other);
    CHECK(both && both->title == L"Night Bus" && both->artist == L"The Band");
    CHECK(!InTitle({L"Night Bus", L"The Band"}) && !InTitle({L"Night - ", L"The Band"}));
    const auto questions = Questions({L"The Band \u2013 Night Bus", L"Some Label", L"", 200}, other);
    CHECK(questions.size() == 5 && questions[1].exact && questions[1].path == L"/api/get?track_name=Night%20Bus&artist_name=The%20Band&duration=200");
    CHECK(questions[4].sure && questions[4].wanted.artist == L"The Band");
    // Names that only look alike aren't enough then.
    const char* alike = R"([{"trackName": "Night Bus Home", "artistName": "The Band", "duration": 200, "plainLyrics": "text"}])";
    Found loose, sure;
    Consider(alike, questions[4].wanted, false, loose);
    Consider(alike, questions[4].wanted, false, sure, true);
    CHECK(loose && !sure);
}
// The words of a live version are the same, but not when they are sung.
void AnotherLengthHasOtherTimes() {
    const auto at = [](const char* seconds) {
        return Pick((std::string(R"({"trackName": "Night Bus", "artistName": "The Band", "syncedLyrics": "[00:01.00] one", "duration": )") + seconds + "}").c_str());
    };
    CHECK(at("205").synced && at("205").lines[0].timeMs == 1000);
    CHECK(at("206") && !at("206").synced && at("206").lines[0].timeMs == -1 && at("206").lines[0].text == L"one");
    CHECK(at("260") && !at("260").synced);
    CHECK(!Pick(R"-({"trackName": "Night Bus (Live)", "artistName": "The Band", "syncedLyrics": "[00:01.00] one", "duration": 260})-"));   // that far only by its very name
    const Lyrics::Found words = Pick(R"({"trackName": "Night Bus", "artistName": "The Band", "duration": 207, "syncedLyrics": "[00:01.00] a b",
        "lyricsfile": "version: 1\nlines:\n- text: one two\n  start_ms: 1000\n  end_ms: 2000\n  words:\n  - text: one\n    start_ms: 1000\n  - text: two\n    start_ms: 1500\n"})");
    CHECK(words && words.lines[0].words.empty() && words.lines[0].endMs == -1);
}
void AnInstrumentalSaysSo() {
    const auto one = [](const char* name, bool exact) {
        Lyrics::Found pick;
        Consider(std::string(R"({"artistName": "The Band", "duration": 200, "instrumental": true, "trackName": ")") + name + "\"}",
                 {.title = L"Night Bus", .artist = L"The Band", .seconds = 200}, exact, pick);
        return !pick && pick.instrumental;
    };
    CHECK(one("Night Bus", true) && one("Night Bus", false) && !one("Night Bus (Karaoke)", false) && !one("Day Train", false));
}

// A quick word and then a long one: the lit part changes speed gradually, and never strays from the voice.
void TheSingAlongGlides() {
    using namespace Lyrics;
    const LyricsLine line{.timeMs = 1000, .text = L"Run very slowly now", .endMs = 4000, .words = {{0, 1000}, {4, 1150}, {9, 1300}, {16, 3200}}};
    const SungLine sung(line, 5000, 0.3);
    const auto at = [&](int64_t ms) { return sung.Gliding(ms); };
    double before = at(600), speed = 0.0, jolt = 0.0, astray = 0.0;
    CHECK(before == 0.0);
    for (int64_t ms = 616; ms < 4600; ms += 16) {
        const double lit = at(ms), now = (lit - before) / 0.016;
        CHECK(now >= -0.001);
        jolt = std::max(jolt, std::fabs(now - speed));
        astray = std::max(astray, std::fabs(lit - sung.At(static_cast<double>(ms))));
        before = lit, speed = now;
    }
    if (jolt >= 3.0 || astray >= 1.6) std::printf("  jolt %.2f, astray %.2f\n", jolt, astray);
    CHECK(jolt < 3.0);       // characters a second, from one frame to the next
    CHECK(astray < 1.6);     // characters
    CHECK(before == 19.0);
}

// Without times for the words, by syllables: at the song's pace, or as fast as the next line needs.
void SyllablesTakeTheirTurns() {
    using namespace Lyrics;
    const auto count = [](const wchar_t* text) { return Syllables::In(text).size(); };
    CHECK(count(L"make") == 1 && count(L"little") == 2 && count(L"see") == 1 && count(L"beautiful") == 3 && count(L"\u65e5\u672c\u8a9e") == 3 && count(L"?!") == 0);
    const LyricsLine line{.timeMs = 1000, .text = L"one better day"};   // 4 syllables, 4.6 beats
    const SungLine slow(line, 60000, 0.5), fast(line, 2000, 0.5);
    CHECK(slow.At(999) == 0.0 && std::fabs(slow.At(1500 + 250) - 5.5) < 0.01 && slow.At(3299) < 14.0 && slow.At(3301) == 14.0);
    CHECK(fast.At(1900) < 14.0 && fast.At(1921) == 14.0);
    CHECK(SungLine({.timeMs = 1000, .text = L"one better day", .endMs = 1500}, 60000, 0.5).At(1501) == 14.0);
    CHECK(SungLine({.timeMs = 0, .text = L""}, 100, 0.3).Gliding(50) == 0.0);
}

void AFileIsRead() {
    const auto lines = Lyrics::ParseLyricsFile(L"version: '1.0'\nlines:\r\n- text: 'don''t \"go\"'\r\n  start_ms: 1000\n  end_ms: 2000\n"
                                               L"- text: \"caf\\u00e9\\tnow\"\n  start_ms: 9000\n  end_ms: 8000\nplain: |\n  - text: not a line\n");
    CHECK(lines.size() == 3);
    if (lines.size() != 3) return;
    CHECK(lines[0].text == L"don't \"go\"" && lines[0].timeMs == 1000 && lines[0].endMs == 2000);
    CHECK(lines[1].text.empty() && lines[1].timeMs == 2800);   // a long break
    CHECK(lines[2].text == L"caf\u00e9 now" && lines[2].endMs == -1);
}
void WordsThatDontFitAreDropped() {
    const auto words = [](const std::wstring& list) {
        const auto lines = Lyrics::ParseLyricsFile(L"lines:\n- text: '(one two'\n  start_ms: 1000\n  words:\n" + list);
        return lines.size() == 1 ? lines[0].words : std::vector<Lyrics::LyricsWord>(99);
    };
    const auto fit = words(L"  - text: one\n    start_ms: 1000\n  - text: two\n    start_ms: 1200\n");
    CHECK(fit.size() == 2 && fit[0].charStart == 0 && fit[1].charStart == 5);
    CHECK(words(L"  - text: one\n    start_ms: 1300\n  - text: two\n    start_ms: 1200\n").empty());   // backwards
    CHECK(words(L"  - text: one\n    start_ms: 1000\n  - text: three\n    start_ms: 1200\n").empty());
    CHECK(words(L"  - text: one\n    start_ms: 1000\n  - text: two\n").empty());
    std::wstring many;
    for (int i = 0; i < 301; ++i) many += L"  - text: o\n    start_ms: 1000\n";
    CHECK(words(many).empty());
}
void AFileWithoutTimesIsNotUsed() {
    for (const wchar_t* time : {L"", L"  start_ms: null\n", L"  start_ms: -5\n", L"  start_ms: 99999999999999999999\n"}) {
        CHECK(Lyrics::ParseLyricsFile(std::wstring(L"lines:\n- text: one\n") + time).empty());
    }
}

// A chorus can be written once, with all its times in front.
void ALineCanHaveSeveralTimes() {
    const auto lines = Lyrics::ParseSyncedLyrics(L"[00:12.00][01:15.50]Chorus\r\n[00:20.00] Verse \r\n[00:30.00]\r\n[ar:Someone]\r\n");
    CHECK(lines.size() == 4);
    if (lines.size() != 4) return;
    CHECK(lines[0].timeMs == 12000 && lines[0].text == L"Chorus");
    CHECK(lines[1].timeMs == 20000 && lines[1].text == L"Verse");
    CHECK(lines[2].text.empty());                                    // an instrumental break
    CHECK(lines[3].timeMs == 75500 && lines[3].text == L"Chorus");   // in its place
    const auto plain = Lyrics::ParsePlainLyrics(L"One\r\n\r\nTwo\r\n");
    CHECK(plain.size() == 2 && plain[0].text == L"One" && plain[1].text == L"Two");
}

// The last word fills all the way before the line is over, also when the next one follows closely, and at no point in one go.
void TheLastWordFills() {
    using namespace Lyrics;
    const LyricsLine words{.timeMs = 1000, .text = L"hold on tonight", .words = {{.startMs = 1000, .charStart = 0}, {.startMs = 1300, .charStart = 5}, {.startMs = 1700, .charStart = 8}}};
    const LyricsLine plain{.timeMs = 1000, .text = L"hold on tonight"};
    for (const LyricsLine* line : {&words, &plain}) {
        const SungLine sung(*line, 2500, 0.3);
        CHECK(sung.Gliding(2500) >= 15.0);
        double before = sung.Gliding(900), most = 0.0;
        for (int64_t ms = 905; ms <= 2600; ms += 5) {
            const double now = sung.Gliding(ms);
            CHECK(now >= before - 1e-6);
            most = std::max(most, now - before), before = now;
        }
        CHECK(most < 0.35);   // of a letter, in 5 ms
    }
    // The soft edge starts before the first letter and ends past the last one, and moves evenly in between.
    CHECK(EdgeAt(0.0f, 100.0f, 0.0f, 14.0f) <= -14.0f * kEdgeAhead && EdgeAt(0.0f, 100.0f, 100.0f, 14.0f) >= 114.0f);
    for (float x = 1.0f; x <= 100.0f; x += 1.0f) {
        const float step = EdgeAt(0.0f, 100.0f, x, 14.0f) - EdgeAt(0.0f, 100.0f, x - 1.0f, 14.0f);
        CHECK(step > 0.9f && step < 1.3f);
    }
}

int main() {
    TheLastWordFills();
    ALineCanHaveSeveralTimes();
    AFileIsRead();
    WordsThatDontFitAreDropped();
    AFileWithoutTimesIsNotUsed();
    NamesAreCleaned();
    AskedInOrder();
    AVideoNamesItsArtist();
    AnotherLengthHasOtherTimes();
    AnInstrumentalSaysSo();
    TheClosestSongWins();
    OnlyItsOwnAnswersCount();
    SomebodyElsesSongIsNotIt();
    NamesInsideTextAreText();
    EveryCharacterSurvives();
    WordsAreTimed();
    TheSingAlongGlides();
    SyllablesTakeTheirTurns();
    BrokenAnswersGiveNothing();
    std::printf(g_failures ? "%d check(s) failed\n" : "all parser tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
