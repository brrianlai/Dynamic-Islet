DWORD ProcessOf(HWND hwnd) {
    DWORD process = 0;
    if (hwnd) GetWindowThreadProcessId(hwnd, &process);
    return process;
}
// Empty when Windows won't say, as with some games that are protected against cheating.
std::wstring ProgramPath(DWORD process) {
    const wil::unique_process_handle handle(process ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process) : nullptr);
    std::wstring path(1024, L'\0');
    DWORD length = static_cast<DWORD>(path.size());
    if (!handle || !QueryFullProcessImageNameW(handle.get(), 0, path.data(), &length)) return {};
    path.resize(length);
    return path;
}
std::wstring ProgramPath(HWND hwnd) { return ProgramPath(ProcessOf(hwnd)); }
// "spotify" of "C:\...\Spotify.exe".
std::wstring ProgramName(const std::wstring& path) { return ToLowerCopy(StripExtension(BaseNameFromPath(path))); }

void BringToFront(HWND hwnd) {
    if (IsIconic(hwnd)) ShowWindowAsync(hwnd, SW_RESTORE);
    SetForegroundWindow(hwnd);
}

std::wstring WindowTitle(HWND hwnd) {
    wchar_t title[512] = {};
    return std::wstring(title, static_cast<size_t>(std::max(0, GetWindowTextW(hwnd, title, ARRAYSIZE(title)))));
}
std::wstring WindowClass(HWND hwnd) {
    wchar_t name[256] = {};
    return std::wstring(name, static_cast<size_t>(std::max(0, GetClassNameW(hwnd, name, ARRAYSIZE(name)))));
}

// The first window that `wanted` says yes to, from front to back, or nullptr. The island's own is left out.
template <class Wanted>
HWND FindWindowThat(Wanted&& wanted) {
    struct Search {
        std::remove_reference_t<Wanted>& wanted;
        HWND found = nullptr;
        static BOOL CALLBACK Look(HWND hwnd, LPARAM to) {
            Search& search = *reinterpret_cast<Search*>(to);
            if (hwnd == g_hwnd || !IsWindowVisible(hwnd) || !search.wanted(hwnd)) return TRUE;
            search.found = hwnd;
            return FALSE;
        }
    } search{wanted};
    EnumWindows(Search::Look, reinterpret_cast<LPARAM>(&search));
    return search.found;
}
