namespace {

constexpr wchar_t kWindowClass[] = L"DynamicIslet.Island";
// The window's own messages. The numbers only have to differ from anybody else's.
constexpr UINT WM_APP_NEW_EVENT = WM_APP + 0x443, WM_APP_LOCKKEY = WM_APP + 0x444, WM_APP_OTHER_KEY = WM_APP + 0x445;
constexpr UINT WM_APP_STATE_EVENTS = WM_APP + 0x449;
// A hot key can only be changed on its window's thread. LoadSettings runs on Windhawk's settings thread, so it posts
// hot key changes across.
constexpr UINT WM_APP_APPLY_HOTKEY = WM_APP + 0x447;
constexpr int ID_HIDE_SHOW_HOTKEY = 1;
constexpr int ID_ESCAPE_HOTKEY = 2;
constexpr int ID_TAB_HOTKEY = 3, ID_TAB_BACK_HOTKEY = 4, ID_PAGE_UP_HOTKEY = 5, ID_PAGE_DOWN_HOTKEY = 6, ID_SPACE_HOTKEY = 7;
constexpr int ID_OPEN_HOTKEY = 8;

// Keep the full WPARAM until dispatch so a large unknown ID cannot alias a registered key.
enum class Shortcut : WPARAM {
	HideShow = ID_HIDE_SHOW_HOTKEY, Escape = ID_ESCAPE_HOTKEY, Tab = ID_TAB_HOTKEY, BackTab = ID_TAB_BACK_HOTKEY,
	PageUp = ID_PAGE_UP_HOTKEY, PageDown = ID_PAGE_DOWN_HOTKEY, PlayPause = ID_SPACE_HOTKEY, Expand = ID_OPEN_HOTKEY
};
constexpr float kRenderPadX = 28.0f;
constexpr float kRenderPadY = 22.0f;

// The player's layout. Everything is at an offset from the content rect, and each control publishes its click area as
// it is drawn (see HitRegion).
namespace MediaLayout {
    constexpr float kExpandedWidth = kIslandWidth;
    constexpr float kExpandedHeight = kIslandHeight;

    // Rows: cover, scrubber, controls, each 22 apart, with the controls' glyphs ending kEdge above the bottom.
    constexpr float kScrubberY = 115.0f;
    constexpr float kScrubMargin = IslandSpacing::kEdge;
    constexpr float kScrubBarLeftInset = 48.0f;

    constexpr float kScrubHitHalfHeight = 14.0f;
    constexpr float kScrubHitPadX = 6.0f;

    // The controls: y from the content rect's top edge, x from its center. The click areas use the same values.
    constexpr float kControlsY = 153.0f;
    // Output, shuffle, back, play, next, repeat, lyrics: about 47 apart, and 60 either side of play.
    constexpr float kControlSpacing = 60.0f;
    constexpr float kNavButtonRadius = 16.0f;
    constexpr float kPlayButtonRadius = 22.0f;
    constexpr float kButtonHaloRadius = 24.0f;  // the same for every large button
    constexpr float kSmallHaloRadius = 18.0f;   // volume, shuffle, repeat, lyrics
    constexpr float kPressedHalo = 0.17f;
    // Extra room around each button that makes it easier to hit. Neighbors must never overlap: prev spans -82..-38,
    // play -28..+28, shuffle -126..-90.
    constexpr float kControlHitPad = 6.0f;
    // Shuffle is left of back, and repeat right of next.
    constexpr float kToggleOffset = 108.0f;
    constexpr float kToggleRadius = 14.0f;
    constexpr float kToggleHitPad = 4.0f;
    // The left end of the row, mirroring the lyrics button.
    constexpr float kOutputInsetLeft = IslandSpacing::kEdge;

    constexpr float kArtInsetX = IslandSpacing::kEdge;
    constexpr float kArtInsetY = IslandSpacing::kEdge;
    constexpr float kWaveWidth = 32.0f;
    constexpr float kArtSize = 64.0f;

    // Matches how DrawMusicIsland fades the player in: clamp((contentHeight - 60) / 60). At or below this height, it is
    // still the collapsed pill and must not be hit-tested.
    constexpr float kExpandedMinHeight = 60.0f;

    // Source switcher
    //
    // The playing app's icon is on the cover's bottom-right corner. With 2+ sources, hovering it opens a row of their
    // icons where the artist is.
    constexpr float kBadgeInsetX = 13.5f;       // badge center from the cover's right and bottom edges
    constexpr float kBadgeInsetY = 12.5f;
    constexpr float kBadgeRadius = 9.5f;
    constexpr float kBadgeHit = 28.0f;          // its corner of the cover
    constexpr float kDockHeight = 30.0f;
    constexpr float kDockSlot = 26.0f;
    constexpr float kDockGap = 2.0f;
    constexpr float kDockPad = 2.0f;
    constexpr float kDockIcon = 16.0f;
    constexpr int kDockMaxSlots = 3;            // 3 sources, or 2 sources + "+N"

    constexpr float DockWidth(int slots) {
        return slots <= 0 ? 0.0f
                          : kDockPad * 2.0f + slots * kDockSlot + (slots - 1) * kDockGap;
    }
    // From the row's left edge.
    constexpr float DockSlotCenter(float slot) {
        return kDockPad + slot * (kDockSlot + kDockGap) + kDockSlot * 0.5f;
    }
}

// Only with the Lyrics.Button setting on.
namespace LyricsPaneLayout {
    // At the right end of the controls. The speaker at the left end is as big.
    constexpr float kBtnInsetRight = IslandSpacing::kEdge;
    constexpr float kBtnRadius = 14.0f;
    constexpr float kBtnHitPad = 6.0f;

    // A small cover and the title, with the play buttons to the right.
    constexpr float kArtLeft = IslandSpacing::kEdge;
    constexpr float kArtTop = 17.0f;
    constexpr float kArtSize = 32.0f;
    constexpr float kHeaderTextLeft = kArtLeft + kArtSize + 11.0f;
    constexpr float kPlayScale = 0.78f;
    constexpr float kPlaySpacing = 38.0f;
    constexpr float kPlayInsetRight = IslandSpacing::kEdge + 9.0f + kPlaySpacing;   // the middle of the play button
    constexpr float kHeaderRightPad = kPlayInsetRight + kPlaySpacing + 20.0f;

    // The bottom row: the speaker, the times with the bar between them, and the lyrics button.
    constexpr float kRowY = 157.0f;
    constexpr float kBarInset = 100.0f;   // from the island's edge to the bar

    constexpr float kLyricsTop = 56.0f;
    constexpr float kLyricsBottom = 146.0f;   // where the fade ends
    constexpr float kLineTop = 6.0f;          // the current line, from the top of that
    constexpr float kLinePx = 17.0f;

}
