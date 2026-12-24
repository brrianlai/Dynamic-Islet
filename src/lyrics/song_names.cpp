// Song names as LRCLIB knows them. Players add a lot to them: who else sings, the year it was remastered, the channel.
namespace Lyrics {

std::wstring Cropped(std::wstring_view text) {
    constexpr const wchar_t* kSpace = L" \t\r\n";
    const size_t first = text.find_first_not_of(kSpace);
    if (first == std::wstring_view::npos) return {};
    return std::wstring(text.substr(first, text.find_last_not_of(kSpace) - first + 1));
}

// Whether what is in brackets or after a dash says something about the recording, and isn't part of the title.
bool AboutTheRecording(std::wstring_view text) {
    static constexpr std::wstring_view kWords[] = {
        L"feat", L"ft", L"featuring", L"remaster", L"remastered", L"version", L"edit", L"mix", L"remix", L"remixed", L"live", L"official",
        L"video", L"audio", L"lyric", L"lyrics", L"visualizer", L"visualiser", L"hd", L"hq", L"4k", L"explicit", L"deluxe", L"bonus", L"mono",
        L"stereo", L"single", L"radio", L"soundtrack", L"anniversary"};
    const std::wstring lower = ToLowerCopy(std::wstring(text));
    return lower.starts_with(L"with ") || lower.starts_with(L"from ") || std::ranges::any_of(kWords, [&](std::wstring_view word) { return HasWords(lower, word); });
}

// "Song (feat. X) - Remastered 2011 | Channel": "Song".
std::wstring CleanTitle(std::wstring title) {
    constexpr size_t npos = std::wstring::npos;
    for (size_t open = 0; (open = title.find_first_of(L"([", open)) != npos;) {
        const size_t close = title.find(title[open] == L'(' ? L')' : L']', open + 1);
        if (close == npos || !AboutTheRecording(std::wstring_view(title).substr(open + 1, close - open - 1))) {
            ++open;
            continue;
        }
        while (open > 0 && title[open - 1] == L' ') --open;
        title.erase(title.begin() + static_cast<ptrdiff_t>(open), title.begin() + static_cast<ptrdiff_t>(close) + 1);
        // The next bracket may follow right here.
    }
    if (const size_t bar = title.find(L" | "); bar != npos && bar > 0) title.resize(bar);
    for (size_t dash; (dash = title.rfind(L" - ")) != npos && dash > 0 && AboutTheRecording(std::wstring_view(title).substr(dash + 3));) title.resize(dash);
    return Cropped(title);
}

// "A, B", "A feat. B", "A - Topic" and "A — Album", as Apple Music has it: "A".
std::wstring MainArtist(std::wstring artist) {
    artist = Cropped(artist);
    std::wstring lower = ToLowerCopy(artist);
    for (const std::wstring_view end : {L" - topic", L"vevo", L" official"}) {   // names of channels
        if (lower.size() <= end.size() || !lower.ends_with(end)) continue;
        lower.resize(lower.size() - end.size());
        break;
    }
    size_t length = lower.size();
    for (const std::wstring_view between : {L",", L";", L"/", L" feat", L" ft.", L" ft ", L" featuring ", L" x ", L" \u00d7 ", L" \u2014 "}) {
        if (const size_t at = lower.find(between); at != std::wstring::npos && at > 0) length = std::min(length, at);
    }
    artist.resize(length);
    return Cropped(artist);
}

enum class Alike { No, Partly, Same };   // Partly: one name has the other in it

// Without regard to capitals, accents and punctuation: "Beyoncé" is Beyonce, "Simon & Garfunkel" is Simon and Garfunkel.
Alike CompareNames(std::wstring_view a, std::wstring_view b) {
    const auto plain = [](std::wstring_view text) {
        std::wstring out;
        bool space = false;
        std::wstring apart(text);   // each letter, and its accents after it
        if (const int length = text.empty() ? 0 : FoldStringW(MAP_COMPOSITE, text.data(), static_cast<int>(text.size()), nullptr, 0); length > 0) {
            apart.resize(static_cast<size_t>(length));
            FoldStringW(MAP_COMPOSITE, text.data(), static_cast<int>(text.size()), apart.data(), length);
        }
        for (const wchar_t c : apart) {
            if (c >= 0x0300 && c <= 0x036F) continue;
            if (c == L'&') {
                out += out.empty() ? L"and" : L" and";
                space = true;
                continue;
            }
            if (!iswalnum(c)) {
                space = !out.empty();
                continue;
            }
            if (std::exchange(space, false)) out.push_back(L' ');
            out.push_back(static_cast<wchar_t>(towlower(c)));
        }
        return out;
    };
    const std::wstring x = plain(a), y = plain(b);
    if (x.empty() || y.empty()) return Alike::No;
    return x == y ? Alike::Same : x.contains(y) || y.contains(x) ? Alike::Partly : Alike::No;
}

}  // namespace Lyrics
