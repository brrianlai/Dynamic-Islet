// Tests for src/media/window_choice.cpp (see build/build.py --test).
int g_failures = 0;
#define CHECK(cond) \
    do { if (!(cond)) { ++g_failures; std::printf("  FAILED %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)

HWND H(int n) { return reinterpret_cast<HWND>(static_cast<INT_PTR>(n)); }

void TheWindowNamingTheSongWins() {
    CHECK(Media::ChooseMediaWindow({{H(1), L"News - Edge", true}, {H(2), L"My Song - YouTube - Edge"}}, L"My song", L"Me", H(1)) == H(2));
    CHECK(Media::ChooseMediaWindow({{H(1), L"News", true}, {H(2), L"My\u00A0 So\u200Bng"}}, L"My Song", L"Me", nullptr) == H(2));
}
void AnotherTabInFrontStillFindsTheWindowItPlayedIn() {
    // The minimized window has moved on to another tab; a second one is open in front of it.
    const std::vector<Media::MediaWindow> windows = {{H(1), L"News - Edge", true}, {H(3), L"Docs - Edge"}, {H(2), L"Mail - Edge"}};
    CHECK(ChooseMediaWindow(windows, L"My Song", L"Me", H(2)) == H(2));
}
void AClosedWindowIsForgotten() {
    CHECK(Media::ChooseMediaWindow({{H(1), L"News", true}}, L"My Song", L"Me", H(9)) == H(1));
}
void PrivatePlaybackPrefersAPrivateWindow() {
    const std::vector<Media::MediaWindow> windows = {{H(1), L"News - Edge", true}, {H(3), L"Mail - Edge"}, {H(2), L"Video - [InPrivate] - Edge"}};
    CHECK(ChooseMediaWindow(windows, L"A site is playing media", L"", nullptr) == H(2));
}
void WithNothingToGoOnItIsNotTheOneInFront() {
    CHECK(Media::ChooseMediaWindow({{H(1), L"News", true}, {H(2), L"Mail"}}, L"My Song", L"Me", nullptr) == H(2));
    CHECK(Media::ChooseMediaWindow({}, L"My Song", L"Me", H(2)) == nullptr);
}
void AStoreFrameCountsOnlyByItsTitle() {
    CHECK(Media::ChooseMediaWindow({{H(1), L"Settings", false, true}}, L"My Song", L"Me", nullptr) == nullptr);
    CHECK(Media::ChooseMediaWindow({{H(1), L"Settings", false, true}, {H(2), L"My Song", false, true}}, L"My Song", L"Me", nullptr) == H(2));
}

int main() {
    TheWindowNamingTheSongWins();
    AnotherTabInFrontStillFindsTheWindowItPlayedIn();
    AClosedWindowIsForgotten();
    PrivatePlaybackPrefersAPrivateWindow();
    WithNothingToGoOnItIsNotTheOneInFront();
    AStoreFrameCountsOnlyByItsTitle();
    if (g_failures == 0) std::puts("all window choice tests passed");
    return g_failures ? 1 : 0;
}
