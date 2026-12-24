// Named values: what the views fill, tint and move with. Views use these instead of numbers of their own.

// White over the island's black, by what it is for.
namespace Fill {
    constexpr float kCard = 0.11f;      // cards, chips, fields, arrows, the weather switch
    constexpr float kButton = 0.15f;    // round buttons and tiles, slider tracks
    constexpr float kHover = 0.08f;     // comes on top while pointed at
    constexpr float kLine = 0.10f;      // separators
}
namespace Ink {
    constexpr float kPrimary = 0.94f;   // text and icons; titles are plain white
}
// Orange, by what it is for.
namespace Tint {
    constexpr float kSelected = 0.28f;  // behind what is on, picked or typed in
    constexpr float kTrack = 0.22f;     // the rest of a ring or bar
}

// The one large figure of a page: the temperature, the time on a timer or stopwatch.
constexpr float kFigurePx = 48.0f;

constexpr float kPillTextPx = 13.0f;   // the time and the weather on the closed island

// How things move: the spring's period in seconds, and its damping (1 = no overshoot).
struct Spring { float response, damping = 1.0f; };
namespace Springs {
    constexpr Spring kChange{0.30f};           // a state that changes: on and off, ready, dimmed
    constexpr Spring kSwell{0.32f, 0.86f};     // a control that opens or thickens under the pointer
    constexpr Spring kPick{0.36f, 0.80f};      // a marker that moves to what was picked, a title that rises
    constexpr Spring kPop{0.40f, 0.56f};       // an icon that arrives
    constexpr Spring kSlide{0.40f, 0.90f};     // pages, words and rows that move aside
    constexpr Spring kLyrics{0.50f, 0.90f};    // lines and songs
    constexpr Spring kGrow{0.44f, 0.74f};      // the island itself as it gets larger, and what moves along with that
}
