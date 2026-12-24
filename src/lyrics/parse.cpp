// The three ways LRCLIB writes lyrics down: with a time for each line, in a file with times for the words too, and plain.
namespace Lyrics {

// Takes the time off the front of a line: "[01:15.50]". Whatever follows the dot is a fraction, however many digits it has.
std::optional<int64_t> TakeTime(std::wstring_view& line) {
    const size_t close = line.find(L']');
    if (!line.starts_with(L'[') || close == std::wstring_view::npos) return {};
    int64_t parts[2] = {}, unit = 1000, fraction = 0;
    int part = 0;
    bool digits = false;
    for (const wchar_t c : line.substr(1, close - 1)) {
        if (c >= L'0' && c <= L'9') {
            digits = true;
            if (part < 2) parts[part] = std::min<int64_t>(parts[part] * 10 + (c - L'0'), 1000000);
            else fraction += (unit /= 10) * (c - L'0');
        } else if (digits && c == (part == 0 ? L':' : L'.') && part < 2) {
            ++part;
            digits = part == 2;   // "12." is fine, "01:" isn't
        } else {
            return {};
        }
    }
    if (part == 0 || !digits) return {};
    line.remove_prefix(close + 1);
    return parts[0] * 60000 + parts[1] * 1000 + fraction;
}

std::wstring_view Trimmed(std::wstring_view text) {
    const auto space = [](wchar_t c) { return c == L' ' || c == L'\t' || c == L'\r'; };
    while (!text.empty() && space(text.front())) text.remove_prefix(1);
    while (!text.empty() && space(text.back())) text.remove_suffix(1);
    return text;
}

// "[00:12.00] words", one to a line. A line that comes back can have several times in front.
std::vector<LyricsLine> ParseSyncedLyrics(const std::wstring& text) {
    std::vector<LyricsLine> lines;
    for (const auto part : std::views::split(text, L'\n')) {
        std::wstring_view line = Trimmed({part.begin(), part.end()});
        std::vector<int64_t> times;
        while (const auto time = TakeTime(line)) times.push_back(*time);
        for (const int64_t time : times) lines.push_back({.timeMs = time, .text = std::wstring(Trimmed(line))});
    }
    std::ranges::stable_sort(lines, {}, &LyricsLine::timeMs);
    return lines;
}

// LRCLIB's "lyricsfile": YAML, of which only what LRCLIB writes is read. Under "lines:" is an item for each line, with
// `text`, `start_ms`, `end_ms` and maybe `words`, a list of items with a `text` and `start_ms` of their own.
namespace LyricsFile {

// It comes from the internet, so there is an end to what it can ask for. Without its words a line still has its own time.
constexpr size_t kMostLines = 5000, kMostWordsInALine = 300, kMostWords = 40000;
constexpr size_t kLongestLine = 1000, kLongestWord = 80;   // letters, for lines whose words are placed
constexpr int64_t kLatest = 24LL * 60 * 60 * 1000;

struct Row {
    int indent = 0;
    bool item = false;   // "- " in front
    std::wstring_view key, value;
};
Row RowOf(std::wstring_view text) {
    Row row;
    row.indent = static_cast<int>(std::min(text.find_first_not_of(L' '), text.size()));
    text = Trimmed(text);
    row.item = text == L"-" || text.starts_with(L"- ");
    if (row.item) text = Trimmed(text.substr(1));
    const size_t colon = std::min(text.find(L':'), text.size());
    row.key = text.substr(0, colon);
    if (colon < text.size()) row.value = Trimmed(text.substr(colon + 1));
    return row;
}

std::optional<wchar_t> HexLetter(std::wstring_view digits) {
    if (digits.size() < 4) return {};
    unsigned code = 0;
    for (const wchar_t c : digits.substr(0, 4)) {
        const size_t digit = std::wstring_view(L"0123456789abcdef").find(c >= L'A' && c <= L'F' ? static_cast<wchar_t>(c + 32) : c);
        if (digit == std::wstring_view::npos) return {};
        code = code * 16 + static_cast<unsigned>(digit);
    }
    return static_cast<wchar_t>(code);
}
// Text as it is, or in quotes: in 'single' ones '' is a quote, in "double" ones a backslash says what comes next.
// It is drawn on one line, so a line break or a tab in it becomes a space.
std::wstring TextOf(std::wstring_view value) {
    std::wstring text;
    const auto add = [&](wchar_t c) { if (c != 0) text += c < 0x20 || c == 0x7F ? L' ' : c; };
    const wchar_t quote = value.size() >= 2 && value.front() == value.back() && (value.front() == L'\'' || value.front() == L'"') ? value.front() : 0;
    if (quote) value = value.substr(1, value.size() - 2);
    for (size_t i = 0; i < value.size(); ++i) {
        const wchar_t c = value[i], next = i + 1 < value.size() ? value[i + 1] : 0;
        if (quote == L'\'' && c == L'\'' && next == L'\'') {
            add(value[++i]);
        } else if (quote == L'"' && c == L'\\' && next) {
            ++i;
            if (const auto letter = next == L'u' ? HexLetter(value.substr(i + 1)) : std::nullopt) add(*letter), i += 4;
            else add(next == L'n' || next == L't' ? L' ' : next);
        } else {
            add(c);
        }
    }
    return text;
}
int64_t TimeOf(std::wstring_view value) {   // -1 if there is none that makes sense
    int64_t ms = 0;
    size_t digits = 0;
    for (; digits < value.size() && value[digits] >= L'0' && value[digits] <= L'9'; ++digits) {
        ms = std::min<int64_t>(ms * 10 + (value[digits] - L'0'), kLatest + 1);
    }
    return digits > 0 && ms <= kLatest ? ms : -1;
}

struct Line : LyricsLine {
    std::vector<std::wstring> texts;   // of its words
    bool tooMany = false;

    void Take(const Row& row) {
        if (row.key == L"text") text = TextOf(row.value);
        else if (row.key == L"start_ms") timeMs = TimeOf(row.value);
        else if (row.key == L"end_ms") endMs = TimeOf(row.value);
    }
    void TakeOfWord(const Row& row) {
        if (row.key == L"text") texts.back() = TextOf(row.value);
        else if (row.key == L"start_ms") words.back().startMs = TimeOf(row.value);
    }
    // Finds each word in the text, one after the other. False if one isn't there, or is sung before the one in front of it.
    bool PlaceWords() {
        if (tooMany || text.size() > kLongestLine) return false;
        size_t from = 0;
        int64_t before = timeMs;
        for (size_t i = 0; i < words.size(); ++i) {
            const std::wstring_view word = Trimmed(texts[i]);
            const size_t at = word.empty() || word.size() > kLongestWord ? std::wstring::npos : text.find(word, from);
            if (at == std::wstring::npos || words[i].startMs < before) return false;
            words[i].charStart = static_cast<uint32_t>(i == 0 ? 0 : at);   // what is in front of the first belongs to it
            before = words[i].startMs;
            from = at + word.size();
        }
        return true;
    }
};

std::vector<Line> Read(const std::wstring& file) {
    std::vector<Line> lines;
    size_t words = 0;
    int depth = -1;   // of the lines' items
    bool inLines = false, inWords = false;
    for (const auto part : std::views::split(file, L'\n')) {
        const Row row = RowOf({part.begin(), part.end()});
        if (row.key.empty() && !row.item) continue;
        if (row.indent == 0 && !row.item) {
            inLines = row.key == L"lines" && row.value.empty();
            inWords = false;
        } else if (!inLines) {
            continue;
        } else if (row.item && (depth < 0 || row.indent == depth)) {
            if (lines.size() == kMostLines) return {};   // that is no song
            depth = row.indent;
            inWords = false;
            lines.emplace_back().timeMs = -1;
            lines.back().Take(row);
        } else if (!lines.empty()) {
            Line& line = lines.back();
            if (row.item && inWords) {
                line.tooMany = line.tooMany || line.words.size() == kMostWordsInALine || words == kMostWords;
                if (line.tooMany) continue;
                ++words;
                line.words.push_back({.charStart = 0, .startMs = -1});
                line.texts.emplace_back();
                line.TakeOfWord(row);
            } else if (inWords && row.indent > depth + 2) {
                if (!line.tooMany && !line.words.empty()) line.TakeOfWord(row);
            } else if (!row.item) {
                inWords = row.key == L"words" && row.value.empty();
                line.Take(row);
            }
        }
    }
    return lines;
}

}  // namespace LyricsFile

// Nothing if a line has no time: then the lyrics come from elsewhere.
std::vector<LyricsLine> ParseLyricsFile(const std::wstring& file) {
    std::vector<LyricsFile::Line> read = LyricsFile::Read(file);
    if (std::ranges::any_of(read, [](const LyricsLine& line) { return line.timeMs < 0; })) return {};
    std::ranges::stable_sort(read, {}, &LyricsLine::timeMs);
    std::vector<LyricsLine> lines;
    for (LyricsFile::Line& line : read) {
        // It says nothing about a long break. One gets an empty line, as in the other files, for the note that is shown there.
        constexpr int64_t kBreak = 5000, kAfterTheLine = 800;
        const int64_t end = lines.empty() ? -1 : lines.back().endMs;
        if (end > 0 && line.timeMs - end > kBreak) lines.push_back({.timeMs = end + kAfterTheLine});
        if (line.endMs <= line.timeMs) line.endMs = -1;
        if (!line.PlaceWords()) line.words.clear();
        lines.push_back(std::move(line));
    }
    return lines;
}

std::vector<LyricsLine> ParsePlainLyrics(const std::wstring& text) {
    std::vector<LyricsLine> lines;
    for (const auto part : std::views::split(text, L'\n')) {
        const std::wstring_view line = Trimmed({part.begin(), part.end()});
        if (!line.empty()) lines.push_back({.timeMs = -1, .text = std::wstring(line)});
    }
    return lines;
}

}  // namespace Lyrics
