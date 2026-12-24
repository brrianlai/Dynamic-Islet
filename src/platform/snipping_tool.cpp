// Snipping Tool detection
//
// Screen-clip helpers the island yields to.
namespace ClipUi {

// True while the foreground window belongs to the Snipping Tool / screen clip UI.
bool ScreenClipUiActive() {
    const std::wstring name = ProgramName(ProgramPath(GetForegroundWindow()));
    return name == L"snippingtool" || name == L"screenclippinghost";
}

// Set from the foreground-change event (see ForegroundChanged), so the check costs
// nothing per frame. Until that hook exists, it falls back to polling every 100 ms.
std::atomic<bool> g_clipUiActive{false};
std::atomic<bool> g_foregroundHooked{false};

// While the Snipping Tool overlay is foreground the island must not raise or
// show itself.
bool ClipUiActiveCached() {
    if (g_foregroundHooked.load(std::memory_order_relaxed)) return g_clipUiActive.load(std::memory_order_relaxed);
    static std::atomic<ULONGLONG> lastCheck{0};
    static std::atomic<bool> last{false};
    const ULONGLONG now = GetTickCount64();
    if (now - lastCheck.load() >= 100) {
        last.store(ScreenClipUiActive());
        lastCheck.store(now);
    }
    return last.load();
}

}  // namespace ClipUi
