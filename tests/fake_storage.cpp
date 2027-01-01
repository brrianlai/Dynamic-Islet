// Windhawk keeps what the mod stores, such as what the menu picked, and what was typed in its settings. Here both are kept
// for the run, in place of the stubs.
inline std::mutex g_storedMutex;
inline std::unordered_map<std::wstring, std::wstring> g_stored;
inline bool g_storageFails = false;
inline size_t FakeGetStringValue(PCWSTR name, PWSTR buffer, size_t chars) {
    std::lock_guard lock(g_storedMutex);
    const std::wstring& value = g_stored[name];
    if (value.size() >= chars) return 0;
    wcscpy(buffer, value.c_str());
    return value.size();
}
inline BOOL FakeSetStringValue(PCWSTR name, PCWSTR value) {
    std::lock_guard lock(g_storedMutex);
    if (g_storageFails) return FALSE;
    g_stored[name] = value;
    return TRUE;
}
inline std::unordered_map<std::wstring, std::wstring> g_typed;
inline PCWSTR FakeGetStringSetting(PCWSTR name) {
    const auto it = g_typed.find(name);
    return it == g_typed.end() ? L"" : it->second.c_str();
}
inline void FakeFreeStringSetting(PCWSTR) {}
#define Wh_GetStringSetting FakeGetStringSetting
#define Wh_FreeStringSetting FakeFreeStringSetting
#define Wh_GetStringValue FakeGetStringValue
#define Wh_SetStringValue FakeSetStringValue
