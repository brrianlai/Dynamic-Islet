// Window choice
//
// A browser has one media session however many windows it has open, and a window's title only names the tab in front.
// Plain logic, no calls into Windows (tests/window_choice_test.cpp).
namespace Media {

struct MediaWindow {
    HWND hwnd = nullptr;
    std::wstring title;
    bool front = false;    // the one being used right now
    bool hosted = false;   // a Store app's frame: only its title says whose it is
};

// Lower case, one plain space between words. Browsers put zero-width and no-break spaces in their titles.
std::wstring PlainTitle(std::wstring_view text) {
    std::wstring out;
    for (wchar_t c : text) {
        if (c == 0x200B || c == 0x200E || c == 0x200F || c == 0xFEFF) continue;
        if (iswspace(c) || c == 0xA0) {
            if (!out.empty() && out.back() != L' ') out.push_back(L' ');
        } else {
            out.push_back(static_cast<wchar_t>(towlower(c)));
        }
    }
    while (!out.empty() && out.back() == L' ') out.pop_back();
    return out;
}
bool NamesSong(const MediaWindow& window, std::wstring_view song) {
    const std::wstring name = PlainTitle(song);
    return !name.empty() && PlainTitle(window.title).find(name) != std::wstring::npos;
}
bool IsPrivateWindow(const MediaWindow& window) {
    const std::wstring title = PlainTitle(window.title);
    return title.find(L"inprivate") != std::wstring::npos || title.find(L"incognito") != std::wstring::npos ||
           title.find(L"private browsing") != std::wstring::npos;
}

// `windows` are the player's own, front to back. Best first: the one that names the song, the one it was last seen
// playing in, a private one if the browser is keeping the artist to itself, then one that isn't in front already.
HWND ChooseMediaWindow(const std::vector<MediaWindow>& windows, std::wstring_view song, std::wstring_view artist, HWND seen) {
    HWND best = nullptr;
    int bestScore = -1;
    for (const MediaWindow& w : windows) {
        const bool named = NamesSong(w, song);
        if (w.hosted && !named) continue;
        int score = 0;
        if (named) score += w.hosted ? 16 : 32;
        if (w.hwnd == seen) score += 8;
        if (artist.empty() && IsPrivateWindow(w)) score += 4;
        if (!w.title.empty()) score += 2;
        if (!w.front) score += 1;
        if (score > bestScore) {
            best = w.hwnd;
            bestScore = score;
        }
    }
    return best;
}

}  // namespace Media
