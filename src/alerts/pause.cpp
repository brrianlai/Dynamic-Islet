// Pausing the alerts for a while, from the right-click menu. It outlives a restart.
namespace Alerts {

constexpr const wchar_t* kPausedKey = L"AlertsPausedUntil";   // in Unix seconds

void PauseUntil(int64_t unix) {   // 0: they are back
    PostEvent(AlertsPaused{unix > 0 ? NowSeconds() + static_cast<double>(unix - UnixNowSeconds()) : 0.0});
    Wh_SetStringValue(kPausedKey, unix > 0 ? std::to_wstring(unix).c_str() : L"");
}
// At the start.
void LoadPause() {
    wchar_t stored[32] = {};
    Wh_GetStringValue(kPausedKey, stored, std::size(stored));
    if (const int64_t until = _wtoi64(stored); until > UnixNowSeconds()) PauseUntil(until);
}

int64_t Midnight(const SYSTEMTIME& today) {   // the next one
    SYSTEMTIME day = AddDays(today, 1);
    day.wHour = day.wMinute = day.wSecond = day.wMilliseconds = 0;
    return UnixFromLocal(day);
}
// "until 3:30 PM", or "until tomorrow".
std::wstring PausedNote(int64_t until, const Settings& settings) {
    if (until >= Midnight(LocalTimeNow()) && LocalFromUnix(until).wHour == 0 && LocalFromUnix(until).wMinute == 0) return L"until tomorrow";
    return L"until " + FormatIslandTime(LocalFromUnix(until), settings.clockFollowSystem, settings.use24HourClock, false);
}
MenuItem PauseItem() {
    const double left = CurrentState()->alerts->pausedUntil - NowSeconds();
    const auto during = [](int seconds) { return [seconds] { PauseUntil(UnixNowSeconds() + seconds); }; };
    MenuItems items;
    if (left > 0.0) items = {{.label = L"Resume alerts", .run = [] { PauseUntil(0); }}, MenuLine()};
    items.push_back({.label = L"For 30 minutes", .run = during(kHourSec / 2)});
    items.push_back({.label = L"For 1 hour", .run = during(kHourSec)});
    items.push_back({.label = L"Until tomorrow", .run = [] { PauseUntil(Midnight(LocalTimeNow())); }});
    // Both clocks were read in whole seconds: rounded up, midnight is not the minute before it.
    std::wstring note = left > 0.0 ? PausedNote(UnixNowSeconds() + std::llround(left) + 1, *CurrentSettings()) : L"";
    return {.label = L"Pause alerts", .detail = std::move(note), .sub = std::move(items)};
}

}  // namespace Alerts
