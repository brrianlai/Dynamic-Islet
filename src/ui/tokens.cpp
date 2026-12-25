// Named values: what the views fill, tint and move with. Views use these instead of numbers of their own.

// White over the island's black, by what it is for. Over it, they are Apple's grays for a dark surface.
namespace Fill {
    constexpr float kCard = 0.11f;      // Gray 6: cards, chips, fields, arrows, the weather switch
    constexpr float kButton = 0.173f;   // Gray 5: round buttons and tiles, slider tracks
    constexpr float kHover = 0.08f;     // comes on top while pointed at
    constexpr float kLit = 0.23f;       // Gray 4: a tile or a day while pointed at
    constexpr float kLine = 0.196f;     // separators
}
namespace Ink {
    constexpr float kPrimary = 0.94f;   // text and icons; titles are plain white
    constexpr float kPill = 0.96f;      // the same on the closed island
    constexpr float kOnTint = 0.9f;     // black, over orange
    constexpr float kPressed = 0.14f;   // how much of itself a button's text loses while it is pressed
}
// Orange, by what it is for.
namespace Tint {
    constexpr float kSelected = 0.28f;  // behind what is on, picked or typed in
    constexpr float kTrack = 0.22f;     // the rest of a ring or bar
}

// The one large figure of a page: the temperature, the time on a timer or stopwatch.
constexpr float kFigurePx = 48.0f;
constexpr float kFigureUnitPx = 22.0f;   // the unit after it

// The open island, and the round corners of the cards in it.
constexpr float kIslandWidth = 380.0f, kIslandHeight = 184.0f;
constexpr float kCardRound = 18.0f;

// A month, on the calendar and where a reminder's day is picked: where it begins, and the size of its days and of the weekdays over them.
constexpr float kMonthLeft = 146.0f, kMonthDayPx = 11.5f, kWeekdayPx = 10.5f;

constexpr float kPillTextPx = 13.0f;   // the time and the weather on the closed island

// How things move: the spring's period in seconds, and its damping (1 = no overshoot).
struct Spring { float response, damping = 1.0f; };
namespace Springs {
    // SwiftUI's three, by how much they bounce (1 - damping): not at all, 0.15, and 0.3.
    constexpr Spring Smooth(float response) { return {response, 1.0f}; }
    constexpr Spring Snappy(float response) { return {response, 0.85f}; }
    constexpr Spring Bouncy(float response) { return {response, 0.70f}; }

    constexpr Spring kChange = Smooth(0.30f);  // a state that changes: on and off, ready, dimmed
    constexpr Spring kQuick = Smooth(0.20f);   // something small that comes or goes at once
    constexpr Spring kRest = Smooth(0.70f);    // what goes because nobody needs it any more: the tab dots
    constexpr Spring kFocus = Smooth(0.24f);   // what the keys are on. They step through things quickly
    constexpr Spring kMark = Smooth(0.40f);    // the day that is picked, the row of tab dots
    constexpr Spring kOpen = Smooth(0.42f);    // a page that opens out of a part of another: one of the system's, the lyrics
    constexpr Spring kLevel = Smooth(0.55f);   // a bar that glides to a new reading
    constexpr Spring kSwell = Snappy(0.32f);   // a control that opens or thickens under the pointer
    constexpr Spring kMenu = Snappy(0.34f);    // a menu that opens
    constexpr Spring kArrive = Snappy(0.45f);  // what the island shows next, a new cover
    constexpr Spring kLift = Snappy(0.30f);    // the island under the pointer, the speaker's waves
    constexpr Spring kPick = Snappy(0.36f);    // a marker that moves to what was picked, a title that rises
    constexpr Spring kPop = Bouncy(0.40f);     // an icon that arrives, the dot of an app that plays
    constexpr Spring kCross = Bouncy(0.36f);   // the speaker's cross
    constexpr Spring kPush = Bouncy(0.32f);    // the island, when something arrives
    constexpr Spring kCover = Bouncy(0.42f);   // the cover as the music plays on, and the app's badge on it

    // The island's own character.
    constexpr Spring kSlide{0.40f, 0.90f};     // pages, words and rows that move aside
    constexpr Spring kLyrics{0.50f, 0.90f};    // lines and songs
    constexpr Spring kGrow{0.44f, 0.74f};      // the island itself as it gets larger, and what moves along with that
    constexpr Spring kShrink{0.36f, 0.94f};    // the same as it gets smaller
    constexpr Spring kMove = Smooth(0.50f);    // the whole island, to another place on the screen
    constexpr Spring kFly{0.40f, 0.80f};       // the cover and the title into the player. They follow the island, and settle when it does
    constexpr Spring kSidePill{0.46f, 0.78f};  // the timer's pill as it comes out, which takes as long as the island
}

// How long things take to fade, in seconds, and how long they wait first. Drawn with FadeIn and FadeOut. What fades with something
// that moves goes by how far that has got, and needs none of these.
struct FadeTime { float sec, after = 0.0f; };
namespace Fades {
    constexpr FadeTime kGone{0.10f};           // out of the way at once, for what takes its place
    constexpr FadeTime kOut{0.16f};            // leaves; also an icon that arrives with a pop
    constexpr FadeTime kIn{0.22f};             // arrives, or one word turns into another in place
    constexpr FadeTime kFollow{0.22f, 0.05f};  // arrives where something else has just left
    constexpr FadeTime kAfter{0.24f, 0.10f};   // the same with words over words: the old ones are nearly gone by then
    constexpr FadeTime kSlowOut{0.24f}, kSlowIn{0.34f, 0.06f};   // a song's title, all of the lyrics, the island's content

    constexpr FadeTime kCover{0.32f};          // a new cover over the last
    constexpr FadeTime kLight{0.45f};          // a lyric line lights up, the first numbers come
    constexpr FadeTime kDim{0.40f};            // a line that has been sung
    constexpr FadeTime kRow{0.35f};            // reminders that are done
    constexpr FadeTime kHint{0.80f, 0.60f};    // a hint that was loud calms down
    constexpr FadeTime kIdle{1.20f};           // the whole island, once nobody is there
    constexpr FadeTime kBack{0.20f};           // and when they are back
}
