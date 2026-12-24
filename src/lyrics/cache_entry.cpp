// A song's lyrics as the cache keeps them: what they are found by, and the file they are written to. The disk is cache.cpp's.
namespace Lyrics {

// Parts of a name in lower case with single spaces. The bar goes between the parts, so there can't be one inside.
std::wstring KeyPart(std::wstring_view text) {
    std::wstring key;
    bool space = false;
    for (const wchar_t c : text) {
        if (iswspace(c) || c == L'|') {
            space = !key.empty();
            continue;
        }
        if (std::exchange(space, false)) key.push_back(L' ');
        key.push_back(static_cast<wchar_t>(towlower(c)));
    }
    return key;
}

// What a song's lyrics are found by.
struct SongKey {
    std::wstring song;        // "artist|title"
    std::wstring recording;   // "artist|title|album|seconds"
    int seconds = 0;          // 0: not known

    static SongKey Of(std::wstring_view title, std::wstring_view artist, std::wstring_view album, int seconds) {
        SongKey key{.song = KeyPart(artist) + L"|" + KeyPart(title), .seconds = seconds};
        key.recording = std::format(L"{}|{}|{}", key.song, KeyPart(album), key.seconds);
        return key;
    }
    // The files of one song start the same, so another recording of it is found without opening the rest.
    std::wstring FilesOfTheSong() const { return std::format(L"{:016x}-*.lrc", Hash(song)); }
    std::wstring FileName() const { return std::format(L"{:016x}-{:016x}.lrc", Hash(song), Hash(recording)); }

    // How many seconds two recordings are apart, or nothing if that is too much for the same one: players disagree a little.
    std::optional<int> SecondsFrom(const SongKey& other) const {
        if (seconds <= 0 || other.seconds <= 0) return 0;
        const int apart = std::abs(seconds - other.seconds);
        return apart <= 3 ? std::optional(apart) : std::nullopt;
    }

   private:
    static uint64_t Hash(const std::wstring& text) {   // FNV-1a
        uint64_t hash = 14695981039346656037ull;
        for (const unsigned char c : SharedJson::ToUtf8(text)) hash = (hash ^ c) * 1099511628211ull;
        return hash;
    }
};

struct CacheEntry {
    SongKey key;
    int64_t savedAt = 0;   // seconds since 1970
    bool synced = false;
    LyricsLines lines;

    // Lyrics get corrected, so they are looked up again after a while. A date from the future says nothing.
    static bool TooOld(int64_t savedAt, int64_t now) {
        constexpr int64_t kDay = 24 * 3600, kKept = 90 * kDay;
        return savedAt <= 0 || savedAt > now + kDay || now - savedAt > kKept;
    }
    // Without times they are good enough to show, but somebody may have added the times since.
    bool WorthAskingAgain(int64_t now) const { return !synced && now - savedAt > 3 * 24 * 3600; }
};

// The file, in UTF-8. Each line has "start <tab> end <tab> words <tab> text", where the words are "start:character,...".
// Without times it is the text alone.
//   DIWLC 3
//   saved=1767225600
//   status=found
//   synced=1
//   dur=200
//   lkey=artist|title
//   fkey=artist|title|album|200
//   title=Title            only for whoever opens the file
//   artist=Artist
//   ---
//   1000   2500   1000:0,1500:4   one two
namespace CacheFile {

constexpr std::string_view kFirstLine = "DIWLC 3";   // of another version: looked up again

std::string Write(const CacheEntry& entry, const std::wstring& title, const std::wstring& artist) {
    const auto oneLine = [](std::wstring text) {
        std::erase(text, L'\r');
        std::ranges::replace(text, L'\n', L' ');
        return text;
    };
    std::wstring lines;
    for (const LyricsLine& line : entry.lines.vec()) {
        if (entry.synced) {
            std::wstring words;
            for (const LyricsWord& word : line.words) words += std::format(L"{}{}:{}", words.empty() ? L"" : L",", word.startMs, word.charStart);
            lines += std::format(L"{}\t{}\t{}\t", line.timeMs, line.endMs, words);
        }
        lines += oneLine(line.text) + L'\n';
    }
    return std::format("{}\nsaved={}\nstatus=found\nsynced={}\ndur={}\n", kFirstLine, entry.savedAt, entry.synced ? 1 : 0, entry.key.seconds) +
           SharedJson::ToUtf8(std::format(L"lkey={}\nfkey={}\ntitle={}\nartist={}\n---\n", entry.key.song, entry.key.recording, oneLine(title), oneLine(artist)) + lines);
}

// Takes what is before the next `end` off the front.
template <class Char>
std::basic_string_view<Char> TakeUntil(std::basic_string_view<Char>& text, Char end) {
    const auto part = text.substr(0, text.find(end));
    text.remove_prefix(std::min(part.size() + 1, text.size()));
    return part;
}

// Another program can write to these files. Times are kept where the sums can't overflow, and words that aren't in order
// are left out. Nothing if the line is broken.
std::optional<LyricsLine> ReadTimedLine(std::wstring_view row) {
    constexpr int64_t kMostMs = 1'000'000'000'000'000;
    if (std::ranges::count(row, L'\t') < 3 || row.starts_with(L'\t')) return {};
    const auto number = [](std::wstring_view text) { return static_cast<int64_t>(wcstoll(std::wstring(text).c_str(), nullptr, 10)); };
    LyricsLine line{.timeMs = std::clamp(number(TakeUntil(row, L'\t')), -kMostMs, kMostMs)};
    line.endMs = number(TakeUntil(row, L'\t'));
    if (line.endMs <= line.timeMs || line.endMs > kMostMs) line.endMs = -1;
    std::wstring_view words = TakeUntil(row, L'\t');
    line.text = row;
    bool inOrder = true;
    while (!words.empty()) {
        std::wstring_view word = TakeUntil(words, L',');
        if (!word.contains(L':')) return {};
        const int64_t start = number(TakeUntil(word, L':')), character = number(word);
        if (character < 0 || character > static_cast<int64_t>(line.text.size())) return {};
        const LyricsWord before = line.words.empty() ? LyricsWord{} : line.words.back();
        inOrder = inOrder && start >= before.startMs && start <= kMostMs && character >= before.charStart;
        line.words.push_back({static_cast<uint32_t>(character), start});
    }
    if (!inOrder) line.words.clear();
    return line;
}

// Nothing if the file isn't whole, or is from another version.
std::optional<CacheEntry> Read(std::string_view text) {
    if (TakeUntil(text, '\n') != kFirstLine) return {};
    CacheEntry entry;
    bool found = false, whole = false;
    while (!text.empty() && !whole) {
        std::string_view value = TakeUntil(text, '\n');
        if (value == "---") {
            whole = true;
        } else if (value.contains('=')) {
            const std::string_view name = TakeUntil(value, '=');
            const auto number = [&] { return strtoll(std::string(value).c_str(), nullptr, 10); };
            if (name == "saved") entry.savedAt = number();
            else if (name == "status") found = value == "found";   // songs without lyrics used to be kept too
            else if (name == "synced") entry.synced = value == "1";
            else if (name == "dur") entry.key.seconds = static_cast<int>(std::clamp<int64_t>(number(), INT_MIN, INT_MAX));
            else if (name == "lkey") entry.key.song = SharedJson::FromUtf8(value);
            else if (name == "fkey") entry.key.recording = SharedJson::FromUtf8(value);
        }
    }
    if (!whole || !found || entry.savedAt <= 0 || entry.key.song.empty() || entry.key.recording.empty()) return {};

    std::vector<LyricsLine> lines;
    const std::wstring body = SharedJson::FromUtf8(text);
    for (std::wstring_view rest = body; !rest.empty();) {
        const std::wstring_view row = TakeUntil(rest, L'\n');
        if (row.empty()) continue;
        auto line = entry.synced ? ReadTimedLine(row) : LyricsLine{.text = std::wstring(row)};
        if (!line) return {};
        lines.push_back(std::move(*line));
    }
    if (lines.empty()) return {};
    entry.lines = LyricsLines(std::move(lines));
    return entry;
}

// When a file was saved, from its first lines. Nothing if there are no lyrics of ours in it.
constexpr size_t kEnoughToTell = 255;
std::optional<int64_t> SavedAt(std::string_view start) {
    if (TakeUntil(start, '\n') != kFirstLine || !start.starts_with("saved=")) return {};
    const int64_t savedAt = strtoll(std::string(TakeUntil(start, '\n').substr(6)).c_str(), nullptr, 10);
    return savedAt > 0 && start.starts_with("status=found") ? std::optional(savedAt) : std::nullopt;
}

}  // namespace CacheFile

}  // namespace Lyrics
