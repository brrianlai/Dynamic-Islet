// Airplane mode. Windows keeps it in the registry, and tells when that changes.
namespace Alerts::AirplaneWatch {
constexpr wchar_t kRadios[] = L"SYSTEM\\CurrentControlSet\\Control\\RadioManagement\\SystemRadioState";
Signal changed;

// Nothing if it can't be read.
std::optional<bool> Read(HKEY key) {
    DWORD value = 0, size = sizeof(value);
    if (RegQueryValueExW(key, nullptr, nullptr, nullptr, reinterpret_cast<BYTE*>(&value), &size) != ERROR_SUCCESS || size != sizeof(value)) return {};
    return value != 0;
}

Task<> Follow(HKEY root = HKEY_LOCAL_MACHINE, std::wstring path = kRadios) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, path.c_str(), 0, KEY_QUERY_VALUE | KEY_NOTIFY, &key) != ERROR_SUCCESS) {
        Wh_Log(L"Airplane mode can't be read");
        co_return;
    }
    const std::unique_ptr<std::remove_pointer_t<HKEY>, decltype(&RegCloseKey)> closes(key, RegCloseKey);
    std::optional<bool> known = Read(key);
    while (!Tasks::Stopping()) {
        // It tells once, whichever thread asked. Asked first and read after that, so no change falls in between.
        if (RegNotifyChangeKeyValue(key, FALSE, REG_NOTIFY_CHANGE_LAST_SET | REG_NOTIFY_THREAD_AGNOSTIC, changed.Handle(), TRUE) != ERROR_SUCCESS) {
            Wh_Log(L"Windows doesn't tell when airplane mode changes; there are no alerts for it");
            co_return;
        }
        const std::optional<bool> now = Read(key);
        if (now && known && *now != *known) ShowMode(StatusKind::Airplane, *now);
        if (now) known = now;
        co_await changed.Wait();
    }
}
}  // namespace Alerts::AirplaneWatch
