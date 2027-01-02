// What the click tests share: the made-up island, and ways to draw it, click it, and look at it.
// The timer, stopwatch and reminders are in the state the clicks change.
Tools::State& ToolsNow() { return StateStore::app.tools.Edit(); }

Settings g_testSettings;
Renderer* g_testRenderer = nullptr;
HWND g_testWindow = nullptr;
double g_testNow = 1000.0;

void Draw(AppState state, const Activity& main, const std::optional<Activity>& side) {
    state.tools = StateStore::app.tools;
    for (int i = 0; i < 5; ++i) {
        g_testNow += 0.02;
        g_testRenderer->Render(state, g_testSettings, main, side, side ? 1.0f : 0.0f, main.width, main.height, false, false, g_testNow);
    }
}
// The same without drawing, for what is in the state now.
void ShowNow(const Settings& settings) {
    g_onIsland = {.kinds = ChooseActivities(StateStore::app, settings, NowSeconds())};
    g_onIsland.item = ProviderFor(g_onIsland.kinds.front()).Item(StateStore::app);
    g_onIsland.alert = AlertToDismiss(g_onIsland.kinds.front(), StateStore::app);
    g_onIsland.live = Tools::LiveToolNow(*StateStore::app.tools);
}
void ShowPage(const Settings& settings) { g_store.hits.page = OpenPage{CurrentTab(settings), Tools::g_ui.page}; }
bool Click(int id) {
    for (const HitRegion& r : std::vector<HitRegion>(g_store.hits.regions)) {
        if (r.kind != HitKind::Tool || r.index != id) continue;
        const LPARAM at = MAKELPARAM(static_cast<int>((r.l + r.r) * 0.5f), static_cast<int>((r.t + r.b) * 0.5f));
        OverlayWndProc(g_testWindow, WM_LBUTTONDOWN, 0, at);
        OverlayWndProc(g_testWindow, WM_LBUTTONUP, 0, at);
        return true;
    }
    return false;
}
Settings OnScreen(int target) {
    Settings settings;
    settings.targetMonitor = target;
    return settings;
}

// How much of the closed island's picture changed since the last call. Nothing on it may change all at once.
struct FrameChange {
    std::vector<uint8_t> before;
    float Step() {
        const D2D1_SIZE_U stage = g_testRenderer->backBuffer_->GetPixelSize();
        const D2D1_SIZE_U size{stage.width, std::min(stage.height, 130u)};
        const auto properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, g_testRenderer->backBuffer_->GetPixelFormat());
        ComPtr<ID2D1Bitmap1> copy;
        g_testRenderer->target_->CreateBitmap(size, nullptr, 0, &properties, &copy);
        const D2D1_RECT_U part{0, 0, size.width, size.height};
        copy->CopyFromBitmap(nullptr, g_testRenderer->backBuffer_.Get(), &part);
        D2D1_MAPPED_RECT mapped = {};
        copy->Map(D2D1_MAP_OPTIONS_READ, &mapped);
        std::vector<uint8_t> pixels;
        pixels.reserve(size.width * size.height / 2);
        for (UINT y = 0; y < size.height; y += 2) {
            for (UINT x = 0; x < size.width; x += 2) pixels.push_back(mapped.bits[y * mapped.pitch + x * 4 + 1]), pixels.push_back(mapped.bits[y * mapped.pitch + x * 4 + 3]);
        }
        copy->Unmap();
        int64_t changed = 0;
        if (before.size() == pixels.size()) for (size_t i = 0; i < pixels.size(); ++i) changed += std::abs(int(pixels[i]) - int(before[i]));
        before = std::move(pixels);
        return static_cast<float>(changed / 1000.0);
    }
};
// The brightness and the alpha of each pixel of the closed island, or of `rows` from the top, from `left` on.
template <typename See>
void SeePixels(UINT left, const See& see, UINT rows = 130u) {
    const D2D1_SIZE_U stage = g_testRenderer->backBuffer_->GetPixelSize();
    const D2D1_SIZE_U size{stage.width, std::min(stage.height, rows)};
    const auto properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, g_testRenderer->backBuffer_->GetPixelFormat());
    ComPtr<ID2D1Bitmap1> copy;
    g_testRenderer->target_->CreateBitmap(size, nullptr, 0, &properties, &copy);
    const D2D1_RECT_U part{0, 0, size.width, size.height};
    copy->CopyFromBitmap(nullptr, g_testRenderer->backBuffer_.Get(), &part);
    D2D1_MAPPED_RECT mapped = {};
    copy->Map(D2D1_MAP_OPTIONS_READ, &mapped);
    for (UINT y = 0; y < size.height; ++y) {
        for (UINT x = left; x < size.width; ++x) {
            const BYTE* p = mapped.bits + y * mapped.pitch + x * 4;
            see(std::max({p[0], p[1], p[2]}), p[3]);
        }
    }
    copy->Unmap();
}
// How many pixels are lit.
int Lit(UINT left = 0) {
    int lit = 0;
    SeePixels(left, [&](BYTE bright, BYTE alpha) { lit += alpha > 250 && bright > 100; });
    return lit;
}
// All of the light together. Unlike the number of lit pixels, it stays the same when text lands between two pixels.
float Light() {
    float light = 0.0f;
    SeePixels(0, [&](BYTE bright, BYTE) { light += static_cast<float>(bright) / 255.0f; });
    return light;
}
// In the right half: the battery, where nothing else is.
int LitOnTheRight() { return Lit(g_testRenderer->backBuffer_->GetPixelSize().width / 2 + 20); }
