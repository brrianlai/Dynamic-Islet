// Tests for the lyrics that are kept (see build/build.py --test), in a folder of their own.
int g_failures = 0;
#define CHECK(cond) \
    do { if (!(cond)) { ++g_failures; std::printf("  FAILED %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)

using namespace Lyrics;

const std::string kSaved = "DIWLC 3\nsaved=1767225600\nstatus=found\nsynced=1\ndur=200\nlkey=the band|night bus\nfkey=the band|night bus|songs|200\n"
                           "title=Night Bus\nartist=The Band\n---\n1000\t2500\t1000:0,1500:4\tone two\n3000\t-1\t\tthree\n";

// The test's folder, which goes away with it.
struct TestFolder {
    std::wstring path;
    TestFolder() {
        wchar_t temp[MAX_PATH] = {};
        GetTempPathW(ARRAYSIZE(temp), temp);
        path = std::format(L"{}island-lyrics-{}\\lyrics", std::wstring(temp), GetCurrentProcessId());
    }
    ~TestFolder() {
        ForEachFile(path + L"\\*", [&](const WIN32_FIND_DATAW& file) { DeleteFileW((path + L"\\" + file.cFileName).c_str()); });
        RemoveDirectoryW(path.c_str());
        RemoveDirectoryW(path.substr(0, path.find_last_of(L'\\')).c_str());
    }
    std::vector<std::wstring> Names() const {
        std::vector<std::wstring> names;
        ForEachFile(path + L"\\*", [&](const WIN32_FIND_DATAW& file) { names.push_back(file.cFileName); });
        return names;
    }
    void Put(const std::wstring& name, const std::string& text, int hoursAgo = 0) const {
        const wil::unique_hfile file(CreateFileW((path + L"\\" + name).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr));
        DWORD written = 0;
        WriteFile(file.get(), text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
        FILETIME now = {};
        GetSystemTimeAsFileTime(&now);
        const uint64_t at = (static_cast<uint64_t>(now.dwHighDateTime) << 32 | now.dwLowDateTime) - hoursAgo * 36000000000ull;
        const FILETIME used = {static_cast<DWORD>(at), static_cast<DWORD>(at >> 32)};
        SetFileTime(file.get(), nullptr, nullptr, &used);
    }
};

SongKey Key(int seconds, const wchar_t* title = L"Night Bus") { return SongKey::Of(title, L"The Band", L"", seconds); }
State Song(const wchar_t* words) { return {.hasData = true, .synced = true, .matchedTitle = L"Night Bus", .lines = LyricsLines({{.timeMs = 1000, .text = words}})}; }
std::wstring Words(Cache& cache, const SongKey& key) {
    const auto found = cache.Find(key, L"Night Bus", L"The Band");
    return found && found->lyrics.hasData && found->lyrics.synced && found->lyrics.matchedArtist == L"The Band" && found->lyrics.lines.size() == 1 ? found->lyrics.lines[0].text : L"";
}

// A file from before this version: lyrics that were looked up once aren't looked up again.
void OldFilesStillLoad() {
    const auto e = CacheFile::Read(kSaved);
    CHECK(e && e->synced && e->savedAt == 1767225600 && e->key.seconds == 200 && e->lines.size() == 2);
    if (!e || e->lines.size() != 2) return;
    CHECK(e->key.song == L"the band|night bus" && e->key.recording == L"the band|night bus|songs|200");
    CHECK(e->key.FileName() == SongKey::Of(L" Night  BUS", L"The Band ", L"Songs", 200).FileName());
    CHECK(Key(200).FileName() == L"3f9525bf06f947eb-125eb126ad6b43b3.lrc");
    CHECK(e->lines[0].timeMs == 1000 && e->lines[0].endMs == 2500 && e->lines[0].text == L"one two" && e->lines[0].words.size() == 2);
    CHECK(e->lines[0].words[1].startMs == 1500 && e->lines[0].words[1].charStart == 4);
    CHECK(e->lines[1].timeMs == 3000 && e->lines[1].endMs == -1 && e->lines[1].text == L"three" && e->lines[1].words.empty());
    CHECK(CacheFile::Write(*e, L"Night Bus", L"The Band") == kSaved);   // and still written the same way
    CHECK(CacheFile::SavedAt(std::string_view(kSaved).substr(0, CacheFile::kEnoughToTell)) == 1767225600);
}
void BrokenFilesDont() {
    const auto with = [](std::string_view what, std::string_view instead) {
        std::string text = kSaved;
        return text.replace(text.find(what), what.size(), instead);
    };
    CHECK(!CacheFile::Read(with("found", "notfound")) && !CacheFile::SavedAt(with("found", "notfound")));
    CHECK(!CacheFile::Read(with("DIWLC 3", "DIWLC 2")) && !CacheFile::SavedAt(with("DIWLC 3", "DIWLC 2")));
    CHECK(!CacheFile::Read(with("1767225600", "x")) && !CacheFile::Read(with("---\n", "")) && !CacheFile::Read(with("1500:4", "1500")));
    CHECK(!CacheFile::Read(with("1500:4", "1500:8")) && !CacheFile::Read(kSaved.substr(0, kSaved.find("1000\t"))) && !CacheFile::Read(""));
    const auto unordered = CacheFile::Read(with("1000:0,1500:4", "1500:4,1000:0"));
    CHECK(unordered && unordered->lines[0].words.empty());
}
// The same song from another player is a second or two longer; a live version is much longer.
void AnotherLengthOfTheSameSong(Cache& cache) {
    CHECK(Words(cache, Key(200)).empty());
    cache.Keep(Key(200), Song(L"one"));
    CHECK(Words(cache, Key(200)) == L"one" && Words(cache, Key(203)) == L"one" && Words(cache, Key(0)) == L"one");
    CHECK(Words(cache, Key(204)).empty() && Words(cache, Key(200, L"Day Bus")).empty());
    cache.Keep(Key(202), Song(L"other"));
    CHECK(Words(cache, Key(203)) == L"other" && Words(cache, Key(200)) == L"one");   // the closer one, and the very one
}
void FilesOutliveTheProgram(const TestFolder& folder) {
    CHECK(folder.Names().size() == 2);
    Cache cache(folder.path);
    CHECK(Words(cache, Key(200)).empty());   // files are off
    cache.Allow(1 << 20);
    CHECK(Words(cache, Key(203)) == L"other" && Words(cache, Key(200)) == L"one");   // its own file, before a similar one in memory
}
// Broken and old files go when they are met, one of somebody else's never does, and the least recently used make room.
void TheFolderIsKeptTidy(const TestFolder& folder) {
    Cache cache(folder.path);
    cache.Allow(1 << 20);
    folder.Put(Key(100).FileName(), "junk");
    CHECK(Words(cache, Key(100)).empty() && folder.Names().size() == 2);
    folder.Put(L"half.lrc.tmp", kSaved);
    folder.Put(L"old.LRC", "DIWLC 3\nsaved=1000000\nstatus=found\n");
    folder.Put(L"notes.txt", "mine");
    cache.CleanUpWhenDue(100.0);
    CHECK(folder.Names().size() == 3 && g_cacheStatus.counted && g_cacheStatus.songs == 2);
    const uint64_t two = g_cacheStatus.bytes;
    cache.Keep(Key(300), Song(L"three"));
    CHECK(g_cacheStatus.songs == 3 && g_cacheStatus.bytes > two);
    folder.Put(L"half.lrc.tmp", "");
    cache.CleanUpWhenDue(120.0);
    CHECK(folder.Names().size() == 5);   // not again so soon
    cache.CleanUpWhenDue(161.0);
    CHECK(folder.Names().size() == 5);   // there is room, so the files aren't looked through for one more song
    cache.CleanUpWhenDue(100.0 + 24 * 3600.0);
    CHECK(folder.Names().size() == 4);   // but once a day they are
    const uint64_t counted = g_cacheStatus.bytes.exchange(2ull << 20);
    cache.Keep(Key(300), Song(L"three"));
    cache.CleanUpWhenDue(200.0 + 24 * 3600.0);
    CHECK(g_cacheStatus.bytes == counted);   // too much, as far as is known: counted again

    std::string old = kSaved;
    const std::string now = std::to_string(UnixNowSeconds());
    for (int i = 0; i < 3; ++i) folder.Put(std::format(L"{}.lrc", i), std::string(kSaved).replace(old.find("1767225600"), 10, now), 5 - i);
    cache.Allow(g_cacheStatus.bytes + old.size() * 2);   // room for what was there, and one and a bit
    cache.CleanUpWhenDue(201.0 + 24 * 3600.0);   // the limit changed: at once
    const auto names = folder.Names();
    CHECK(!std::ranges::contains(names, L"0.lrc") && std::ranges::contains(names, L"2.lrc") && std::ranges::contains(names, Key(300).FileName()));
}
// Asked for again on the same day, but not each time the song is played.
void SongsWithoutLyricsAreRemembered() {
    Cache cache(L"");
    cache.KeepNone(Key(200), 100.0);
    CHECK(cache.HasNone(Key(200), 3600.0) && !cache.HasNone(Key(260), 3600.0) && !cache.HasNone(Key(200), 7 * 3600.0));
    CHECK(!cache.HasNone(Key(200), 3600.0)->instrumental);
    cache.KeepNone(Key(200), 100.0, true);
    CHECK(cache.HasNone(Key(200), 3600.0)->instrumental);
    g_cacheStatus.clear = true;
    cache.ClearIfAsked();
    CHECK(!cache.HasNone(Key(200), 3600.0));
}
// Somebody may have added the times since.
void LyricsWithoutTimesAreAskedForAgain() {
    const auto after = [](int days, bool synced) {
        CacheEntry entry{.key = Key(200), .savedAt = UnixNowSeconds() - days * 24 * 3600, .synced = synced, .lines = LyricsLines({{.text = L"one"}})};
        return entry.WorthAskingAgain(UnixNowSeconds());
    };
    CHECK(!after(2, false) && after(4, false) && !after(4, true) && !after(80, true));
}
void ClearingIsAskedFor(const TestFolder& folder) {
    Cache cache(folder.path);
    cache.Allow(1 << 20);
    CHECK(Words(cache, Key(300)) == L"three");
    g_cacheStatus.clear = true;
    CHECK(folder.Names().size() > 1);
    cache.ClearIfAsked();
    CHECK(folder.Names() == std::vector<std::wstring>{L"notes.txt"} && g_cacheStatus.songs == 0 && g_cacheStatus.bytes == 0);
    CHECK(Words(cache, Key(300)).empty() && !g_cacheStatus.clear);
}

int main() {
    const TestFolder folder;
    OldFilesStillLoad();
    BrokenFilesDont();
    Cache memory(L"");
    AnotherLengthOfTheSameSong(memory);
    Cache files(folder.path);
    files.Allow(1 << 20);
    AnotherLengthOfTheSameSong(files);
    FilesOutliveTheProgram(folder);
    TheFolderIsKeptTidy(folder);
    ClearingIsAskedFor(folder);
    SongsWithoutLyricsAreRemembered();
    LyricsWithoutTimesAreAskedForAgain();
    std::printf(g_failures ? "%d check(s) failed\n" : "all lyrics cache tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
