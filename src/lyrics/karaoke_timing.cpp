// Where the singer is inside a line.
//
// Most lyrics only say when a line starts. Filling it evenly until the next one starts lags behind long words and crawls
// through every pause. So each syllable gets the same time, the last one a bit more, and how long that is comes from the
// song itself: from the lines that are followed closely by the next one. A pause after a line no longer drags it out.
namespace Lyrics {

namespace Syllables {

struct Syllable { uint32_t begin = 0, end = 0; };   // what lights up while it is sung; spaces light up with the next one

// One for each character in Chinese, Japanese and Korean.
bool IsWhole(wchar_t c) {
    return (c >= 0x3040 && c <= 0x30FF) || (c >= 0x3400 && c <= 0x9FFF) || (c >= 0xAC00 && c <= 0xD7AF) || (c >= 0xF900 && c <= 0xFAFF);
}
bool IsLetter(wchar_t c) { return iswalnum(c) || c == L'\'' || c == 0x2019 || (c >= 0xD800 && c <= 0xDFFF); }
bool IsVowel(wchar_t c) {
    static constexpr std::wstring_view kVowels =
        L"aeiouy\u00e0\u00e1\u00e2\u00e3\u00e4\u00e5\u00e6\u00e8\u00e9\u00ea\u00eb\u00ec\u00ed\u00ee\u00ef\u00f2\u00f3\u00f4\u00f5\u00f6"
        L"\u00f9\u00fa\u00fb\u00fc\u00fd\u00ff\u0430\u0435\u0451\u0438\u043e\u0443\u044b\u044d\u044e\u044f";
    return kVowels.contains(static_cast<wchar_t>(towlower(c)));
}

// A word has as many as it has groups of vowels. The consonants between two are shared: "lo|ner", "bet|ter".
void AddWord(std::wstring_view text, uint32_t begin, uint32_t end, std::vector<Syllable>& out) {
    std::vector<Syllable> vowels;
    for (uint32_t i = begin; i < end; ++i) {
        if (!IsVowel(text[i])) continue;
        if (!vowels.empty() && vowels.back().end == i) ++vowels.back().end;
        else vowels.push_back({i, i + 1});
    }
    // The last "e" of "make" is silent, the ones of "little" and "see" aren't.
    if (vowels.size() > 1 && vowels.back().begin == end - 1 && towlower(text[end - 1]) == L'e' && towlower(text[end - 2]) != L'l') vowels.pop_back();
    for (size_t i = 1; i < vowels.size(); ++i) {
        const uint32_t cut = (vowels[i - 1].end + vowels[i].begin) / 2;
        out.push_back({begin, cut});
        begin = cut;
    }
    out.push_back({begin, end});
}

std::vector<Syllable> In(std::wstring_view text) {
    std::vector<Syllable> syllables;
    const auto length = static_cast<uint32_t>(text.size());
    for (uint32_t i = 0; i < length;) {
        if (!IsLetter(text[i])) {
            ++i;
        } else if (IsWhole(text[i])) {
            syllables.push_back({i, i + 1});
            ++i;
        } else {
            const uint32_t begin = i;
            while (i < length && IsLetter(text[i]) && !IsWhole(text[i])) ++i;
            AddWord(text, begin, i, syllables);
        }
    }
    if (!syllables.empty()) syllables.front().begin = 0;   // a quote in front is there from the start
    return syllables;
}

constexpr double kLastOne = 1.6;   // is held for this many

// How long a line takes, counted in syllables.
double Beats(const std::vector<Syllable>& syllables) { return syllables.empty() ? 0.0 : static_cast<double>(syllables.size()) - 1.0 + kLastOne; }

}  // namespace Syllables

// Seconds for a syllable of this song.
double SongPace(const std::vector<LyricsLine>& lines) {
    std::vector<double> paces;
    for (size_t i = 0; i + 1 < lines.size(); ++i) {
        const int64_t ms = lines[i + 1].timeMs - lines[i].timeMs;
        if (lines[i].timeMs < 0 || ms <= 0 || ms > 15000) continue;
        if (const double beats = Syllables::Beats(Syllables::In(lines[i].text)); beats >= 2.0) paces.push_back(ms / 1000.0 / beats);
    }
    if (paces.size() < 4) return 0.30;
    // A pause makes a line look slow, so the faster ones count.
    const auto typical = paces.begin() + static_cast<ptrdiff_t>(paces.size() * 2 / 5);
    std::ranges::nth_element(paces, typical);
    return std::clamp(*typical, 0.12, 0.65);
}

// A line with the moments its parts light up. Worked out once, then asked in every frame.
class SungLine {
   public:
    // `nextMs`: when the next line starts. `pace`: SongPace. The times of the words count most, then where the line ends.
    SungLine(const LyricsLine& line, int64_t nextMs, double pace) : length_(static_cast<double>(line.text.size())) {
        if (line.text.empty()) return;
        if (!line.words.empty()) ByWords(line, nextMs);
        else if (line.endMs > line.timeMs) BySyllables(line, std::max(0.2, static_cast<double>(line.endMs - line.timeMs) / 1000.0));
        else BySyllables(line, Sung(line, nextMs, pace));
    }

    // How many characters are lit.
    double At(double ms) const {
        const auto next = std::ranges::upper_bound(parts_, ms, {}, &Part::from);
        if (next == parts_.begin()) return 0.0;
        const Part& part = *std::prev(next);
        const double way = (ms - part.from) / part.takes;
        return way < 1.0 ? std::lerp(part.begin, part.end, way) : part.after;   // also without any time
    }

    // The same with some weight to it. Each word is sung at its own speed, and the edge would jump from one speed to the
    // next. The average over a moment around now, its middle counting most, speeds up and slows down on the way instead,
    // and still arrives with the voice. It is taken at fixed times, so that it moves evenly from frame to frame. Towards the
    // end of the line the moment gets shorter: the last word has to be full when it is over, as the next line may follow at once.
    double Gliding(int64_t ms) const {
        constexpr int64_t kLongest = 240, kStep = 20;
        const int64_t left = parts_.empty() ? 0 : static_cast<int64_t>(std::ceil(parts_.back().from + parts_.back().takes)) - ms;
        if (left <= 0) return parts_.empty() ? 0.0 : length_;
        const int64_t reach = std::clamp(left, kStep, kLongest);
        double sum = 0.0, weights = 0.0;
        for (int64_t t = (ms - reach) / kStep * kStep; t < ms + reach; t += kStep) {
            const double weight = static_cast<double>(std::max<int64_t>(0, reach - std::abs(t - ms)));
            sum += weight * At(static_cast<double>(t));
            weights += weight;
        }
        return sum / weights;
    }

   private:
    // Lights up the characters from `begin` to `end`, and then stays at `after` until the next one's turn.
    struct Part { double from, takes, begin, end, after; };

    // Seconds the whole line takes at the song's pace, or less if the next line comes before that.
    static double Sung(const LyricsLine& line, int64_t nextMs, double pace) {
        const double beats = Syllables::Beats(Syllables::In(line.text)), room = static_cast<double>(nextMs - line.timeMs) / 1000.0;
        if (beats == 0.0) return room > 0.0 ? room : 2.0;
        return room > 0.0 ? std::min(beats * pace, std::max(0.2, room - 0.08)) : beats * pace;
    }

    void BySyllables(const LyricsLine& line, double seconds) {
        const std::vector<Syllables::Syllable> syllables = Syllables::In(line.text);
        double from = static_cast<double>(line.timeMs);
        if (syllables.empty()) parts_.push_back({from, seconds * 1000.0, 0.0, length_, length_});   // only signs
        const double each = seconds * 1000.0 / Syllables::Beats(syllables);
        for (const auto& syllable : syllables) {
            const double takes = &syllable == &syllables.back() ? each * Syllables::kLastOne : each;
            parts_.push_back({from, takes, static_cast<double>(syllable.begin), static_cast<double>(syllable.end), length_});
            from += takes;
        }
    }

    void ByWords(const LyricsLine& line, int64_t nextMs) {
        const auto length = static_cast<uint32_t>(line.text.size());
        for (size_t i = 0; i < line.words.size(); ++i) {
            const LyricsWord& word = line.words[i];
            const bool last = i + 1 == line.words.size();
            const uint32_t begin = std::min(word.charStart, length), next = last ? length : std::clamp(line.words[i + 1].charStart, begin, length);
            uint32_t end = next;
            while (end > begin && !Syllables::IsLetter(line.text[end - 1])) --end;   // the space after it
            int64_t until = !last ? line.words[i + 1].startMs : line.endMs > word.startMs ? line.endMs
                          : nextMs > word.startMs ? std::min(nextMs, word.startMs + 1200) : word.startMs + 1200;
            // A pause after a word doesn't make it longer.
            const size_t syllables = std::max<size_t>(1, Syllables::In(std::wstring_view(line.text).substr(begin, end - begin)).size());
            until = std::min(until, word.startMs + 300 + static_cast<int64_t>(syllables) * 550);
            parts_.push_back({static_cast<double>(word.startMs), static_cast<double>(until - word.startMs), static_cast<double>(begin),
                              static_cast<double>(end), static_cast<double>(next)});
        }
    }

    double length_ = 0.0;
    std::vector<Part> parts_;   // in order
};

// Where the soft edge of the light is while it goes along a row, from `from` to `to`. It is `edge` wide, and that much more is
// ahead of it. It sets off before the first letter and goes on until the last one is all lit, so nothing is left to switch.
constexpr float kEdgeAhead = 0.4f;
float EdgeAt(float from, float to, float x, float edge) {
    const float way = to > from ? std::clamp((x - from) / (to - from), 0.0f, 1.0f) : 1.0f;
    return from - edge * kEdgeAhead + (to - from + edge * (1.0f + kEdgeAhead)) * way;
}

// How far along a line on one row, laid out from the left, that many characters reach.
float ReachOf(IDWriteTextLayout* layout, double characters, UINT32 length, float width) {
    if (!layout || length == 0 || characters >= length) return width;
    if (!(characters > 0.0)) return 0.0f;
    const auto at = static_cast<UINT32>(characters);
    FLOAT x = 0.0f, y = 0.0f;
    DWRITE_HIT_TEST_METRICS box{};
    if (FAILED(layout->HitTestTextPosition(at, FALSE, &x, &y, &box)) || box.length == 0) return width * static_cast<float>(characters / length);
    return box.left + box.width * static_cast<float>(std::clamp((characters - box.textPosition) / box.length, 0.0, 1.0));
}

}  // namespace Lyrics
