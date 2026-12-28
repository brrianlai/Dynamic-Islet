// Windhawk keeps what the mod stores, such as what the menu picked. Here it is kept for the run, in place of the stubs.
inline std::mutex g_storedMutex;
inline std::unordered_map<std::wstring, std::wstring> g_stored;
inline size_t FakeGetStringValue(PCWSTR name, PWSTR buffer, size_t chars) {
    std::lock_guard lock(g_storedMutex);
    const std::wstring& value = g_stored[name];
    if (value.size() >= chars) return 0;
    wcscpy(buffer, value.c_str());
    return value.size();
}
inline BOOL FakeSetStringValue(PCWSTR name, PCWSTR value) {
    std::lock_guard lock(g_storedMutex);
    g_stored[name] = value;
    return TRUE;
}
#define Wh_GetStringValue FakeGetStringValue
#define Wh_SetStringValue FakeSetStringValue
