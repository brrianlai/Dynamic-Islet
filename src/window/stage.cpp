// Fixed stage
//
// The window is one fixed size (the largest pill the island can draw) and the pill animates inside it. It never resizes
// or moves while animating. Two pills side by side are the widest case.
constexpr float kStageContentWidth = 880.0f;   // content px, before the scale
constexpr float kStageContentHeight = 320.0f;

struct StageLayout {
    POINT origin = {0, 0};   // on the screen
    int width = 0;           // window size in px
    int height = 0;
    float pillLeft = 0.0f;   // inside the window (fractional)
    float pillTop = 0.0f;    // inside the window, before the nudge
};

// In client px, from Renderer::Render. Read by WM_NCHITTEST on the same thread, so no lock is needed.
struct PillClientRect {
    float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;
    bool valid = false;
};
PillClientRect g_pillClientRect;

// `scale`: of the island, or the larger one while it changes.
StageLayout ComputeStageLayout(const Settings& settings, float pillW, float pillH, float scale) {
    StageLayout s;
    pillW = std::max(pillW, 0.0f);

    const RECT work = GetAnchorWorkRect();
    const int workW = work.right - work.left;
    s.width = static_cast<int>(std::ceil(kStageContentWidth * scale + kRenderPadX * 2.0f));
    s.height = static_cast<int>(std::ceil(kStageContentHeight * scale + kRenderPadY * 2.0f));

    // The stage is anchored, and the pill sits inside it at the chosen position.
    if (AtLeft(settings.position)) {
        s.origin.x = work.left + 16 - static_cast<int>(kRenderPadX);
        s.pillLeft = kRenderPadX;
    } else if (AtRight(settings.position)) {
        s.origin.x = work.right - 16 + static_cast<int>(kRenderPadX) - s.width;
        s.pillLeft = static_cast<float>(s.width) - kRenderPadX - pillW;
    } else {
        s.origin.x = work.left + (workW - s.width) / 2;
        s.pillLeft = (static_cast<float>(s.width) - pillW) * 0.5f;
    }
    s.origin.x += settings.offsetX;

    // Hangs from the top of the work area, or sits on its bottom (above the taskbar) and grows upward.
    const int offsetY = settings.offsetY;
    if (AtBottom(settings.position)) {
        s.origin.y = (work.bottom - 8) + offsetY - s.height + static_cast<int>(kRenderPadY);
        s.pillTop = static_cast<float>(s.height) - kRenderPadY - std::max(pillH, 0.0f);
    } else {
        s.origin.y = (work.top + 8) + offsetY;
        s.pillTop = kRenderPadY;
    }
    return s;
}

// The main pill and the small one beside it. `present`: 0 to 1 as the small one slides out from behind the main pill's
// end and makes room for itself. The pair is placed as a whole, so the main pill drifts to the middle as the other one
// leaves.
struct PairLayout {
    float total = 0.0f;
    D2D1_RECT_F main{}, side{};
};
constexpr float kPairGap = 12.0f;   // content px
float PairWidth(float mainW, float sideW, float present, float gap) { return mainW + std::max(present, 0.0f) * (gap + sideW); }
// `sideH`: how tall the small one is at rest. Until then, it can be a little more or less, `extra`, about the same middle.
PairLayout LayOutPair(float left, float top, float mainW, float mainH, float sideW, float sideH, float present, float gap,
                      float centered, bool growsUp, float maxRadius, float extra = 0.0f) {
    PairLayout p;
    p.total = PairWidth(mainW, sideW, present, gap);
    p.main = D2D1::RectF(left, top, left + mainW, top + mainH);
    // Going in, the small one goes on until its round end touches the main pill's corner from the inside. Level with
    // the main pill's end, it would make that corner look square.
    const float deeper = std::max(0.0f, std::min(mainH * 0.5f, maxRadius) - std::min((sideH + extra) * 0.5f, maxRadius));
    const float right = left + p.total - deeper * std::clamp(1.0f - present, 0.0f, 1.0f);
    // Centered on the main pill, or level with the end of it that stays put while it opens, or between the two.
    const float y = top + (mainH - sideH) * std::lerp(growsUp ? 1.0f : 0.0f, 0.5f, centered) - extra * 0.5f;
    p.side = D2D1::RectF(std::max(left, right - sideW), y, right, y + sideH + extra);
    return p;
}

// In front, but not of the Snipping Tool's overlay. (No SWP_NOOWNERZORDER: with it, the island would cover its own
// menu.) If its recording bar lies over `pill`, right behind that.
void RaiseIsland(HWND hwnd, const RECT& pill = {}) {
    RECT place;
    const HWND bar = IsRectEmpty(&pill) ? nullptr : ClipUi::BarOver(pill, place);
    if (!ClipUi::ClipUiActiveCached()) SetWindowPos(hwnd, bar ? bar : HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

// Windows' own surfaces belong above the island: Start, its menus, the taskbar. So does one that won't say what it is.
bool BelongsAbove(HWND hwnd) {
    static constexpr const wchar_t* kKinds[] = {
        L"Windows.UI.Core.CoreWindow",          // Start, search, the notification center
        L"Xaml_WindowedPopupClass",             // what opens from them
        L"Shell_TrayWnd",                       // the taskbar
        L"Shell_SecondaryTrayWnd",              // on the other screens
        L"TopLevelWindowForOverflowXamlIsland", // its hidden icons
        L"MultitaskingViewFrame",               // Task View
        L"ForegroundStaging",                   // on its way there
        L"#32768",                              // menus
        L"tooltips_class32",
        L"NarratorHelperWindow",
    };
    const std::wstring kind = WindowClass(hwnd);
    return kind.empty() || std::ranges::any_of(kKinds, [&](const wchar_t* known) { return EqualsNoCase(kind, known); });
}

// Whether another app's always-on-top window lies over `pill` (screen px). One that only grazes it doesn't count.
bool IsCovered(HWND island, const RECT& pill) {
    const auto area = [](const RECT& r) { return static_cast<int64_t>(r.right - r.left) * (r.bottom - r.top); };
    const int64_t enough = std::max<int64_t>(256, area(pill) / 8);
    int most = 1000;   // windows can change places meanwhile: don't loop forever
    for (HWND above = GetWindow(island, GW_HWNDPREV); above && most-- > 0; above = GetWindow(above, GW_HWNDPREV)) {
        if (!(GetWindowLongW(above, GWL_EXSTYLE) & WS_EX_TOPMOST)) return false;   // only those can be above it
        if (ProcessOf(above) == GetCurrentProcessId() || !IsWindowVisible(above) || IsIconic(above) || BelongsAbove(above)) continue;
        RECT other = {}, both = {};
        if (GetWindowRect(above, &other) && IntersectRect(&both, &pill, &other) && area(both) >= enough && !ClipUi::IsSnippingTool(above)) return true;
    }
    return false;
}

// In front again when something like a PowerToys bar was put over it. `pill`: where it is, or will be once it has
// grown.
void EnsureTopmost(HWND hwnd, const RECT& pill) {
    if (!IsWindowVisible(hwnd) || IsRectEmpty(&pill)) return;
    if (!(GetWindowLongW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) || IsCovered(hwnd, pill)) RaiseIsland(hwnd, pill);
}

void SetClickThrough(HWND hwnd, bool through) {
    const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    const LONG_PTR wanted = through ? style | WS_EX_TRANSPARENT : style & ~WS_EX_TRANSPARENT;
    if (wanted == style) return;
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, wanted);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}
