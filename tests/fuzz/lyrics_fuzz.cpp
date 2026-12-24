// Feeds the lyrics parsers whatever the fuzzer comes up with (see build/build.py --fuzz).
// The first character says which one: 0 an LRCLIB answer, 1 LRC text, 2 a lyricsfile, 3 a file of the cache.
void Expect(bool ok) { if (!ok) __builtin_trap(); }

void CheckLines(const std::vector<Lyrics::LyricsLine>& lines, bool words) {
    for (const Lyrics::LyricsLine& line : lines) {
        uint32_t before = 0;
        for (const Lyrics::LyricsWord& word : line.words) {
            if (!words) continue;
            Expect(word.charStart <= line.text.size() && word.charStart >= before);
            before = word.charStart;
        }
    }
}
extern "C" int FuzzOne(const uint8_t* data, size_t size) {
    if (size == 0) return 0;
    const std::string text(reinterpret_cast<const char*>(data) + 1, size - 1);
    if (data[0] == '0') {
        Lyrics::Found best;
        for (bool exact : {false, true}) Lyrics::Consider(text, {.title = L"Night Bus", .artist = L"The Band", .seconds = 200}, exact, best);
        CheckLines(best.lines, true);
    } else if (data[0] == '1') {
        CheckLines(Lyrics::ParseSyncedLyrics(SharedJson::FromUtf8(text)), true);
        Lyrics::ParsePlainLyrics(SharedJson::FromUtf8(text));
        Lyrics::CleanTitle(SharedJson::FromUtf8(text));
        Lyrics::MainArtist(SharedJson::FromUtf8(text));
    } else if (data[0] == '2') {
        CheckLines(Lyrics::ParseLyricsFile(SharedJson::FromUtf8(text)), true);
    } else {
        if (const auto entry = Lyrics::CacheFile::Read(text)) CheckLines(entry->lines.vec(), true);
        Lyrics::CacheFile::SavedAt(text);
    }
    return 0;
}
