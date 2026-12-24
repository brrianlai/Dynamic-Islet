// The windows a media source has open, and the one it was last seen playing in.
namespace Media {

std::mutex g_seenWindowsMutex;
std::unordered_map<std::wstring, HWND> g_seenWindows;   // by the source's app id

std::vector<MediaWindow> MediaWindowsOf(const std::wstring& source) {
    std::vector<MediaWindow> windows;
    if (source.empty()) return windows;
    const bool packaged = source.contains(L'!') && !IsBrowser(source);
    FindWindowThat([&](HWND hwnd) {
        if (GetWindow(hwnd, GW_OWNER)) return false;
        const std::wstring program = ProgramName(ProgramPath(hwnd));
        const bool own = IsProgramOf(program, source), hosted = !own && packaged && program == L"applicationframehost";
        if (own || hosted) windows.push_back({hwnd, WindowTitle(hwnd), hwnd == GetForegroundWindow(), hosted});
        return false;   // all of them
    });
    return windows;
}

HWND SeenMediaWindow(const std::wstring& source) {
    std::lock_guard lock(g_seenWindowsMutex);
    const auto it = g_seenWindows.find(source);
    return it == g_seenWindows.end() ? nullptr : it->second;
}

// Called when a song or video starts, while its tab is most likely still the one in front. `started`: it was started
// in the player itself, so if no title names it, the window being used is the one.
void NoteMediaWindow(const std::wstring& source, const std::wstring& song, bool started) {
    if (!IsBrowser(source)) return;
    const std::vector<MediaWindow> windows = MediaWindowsOf(source);
    const HWND seen = SeenMediaWindow(source);
    HWND now = nullptr;
    bool seenOpen = false;
    for (const MediaWindow& w : windows) {
        seenOpen |= w.hwnd == seen;
        if (NamesSong(w, song) && (!now || w.hwnd == seen)) now = w.hwnd;
    }
    if (!now && (started || !seenOpen)) {
        for (const MediaWindow& w : windows) if (w.front) now = w.hwnd;
    }
    if (!now) return;
    std::lock_guard lock(g_seenWindowsMutex);
    g_seenWindows[source] = now;
}

}  // namespace Media
