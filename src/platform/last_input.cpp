// When a key or the mouse was last used.

// @testing
std::optional<DWORD> g_pretendInput;   // whoever runs the tests may be typing. Window thread
// As if nobody had been there for some time, which goes on from there (the test menu). It ends with the next key or move of the
// mouse, but for the first moment: the click that began it is still going on.
struct PretendIdle {
    static constexpr double kSettles = 2.0;
    double seconds = 0.0, begunAt = -kForever;
    bool on = false;
    std::optional<DWORD> input;   // the last one, once it has settled

    void Begin(double already, double now) { *this = {.seconds = already, .begunAt = now, .on = true}; }
    // For how long nobody has been there, or 0.
    double Seconds(DWORD lastInput, double now) {
        if (on && now - begunAt >= kSettles) on = lastInput == *(input = input.value_or(lastInput));
        return on ? seconds + now - begunAt : 0.0;
    }
} g_pretendIdle;   // window thread
// @end testing

// In GetTickCount's milliseconds.
DWORD LastInputTick() {
    // @testing
    if (g_pretendInput) return *g_pretendInput;
    // @end testing
    LASTINPUTINFO last = {.cbSize = sizeof(last)};
    GetLastInputInfo(&last);
    return last.dwTime;
}
double SecondsSinceInput() {
    const DWORD last = LastInputTick();
    double seconds = std::max(0, static_cast<int>(GetTickCount() - last)) / 1000.0;   // the tick count starts over after 49 days
    // @testing
    seconds = std::max(seconds, g_pretendIdle.Seconds(last, NowSeconds()));
    // @end testing
    return seconds;
}
