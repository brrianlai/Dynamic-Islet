struct MarqueeLayoutCache {
    std::wstring text;
    IDWriteTextFormat* format = nullptr;
    int fontsMade = 0;         // a font made again can sit where the old one was
    float wrapWidth = 0.0f;
    ComPtr<IDWriteTextLayout> layout;
    DWRITE_TEXT_METRICS metrics{};
    double startedAt = -1.0;   // when this text began its rest-glide cycle
    float offset = 0.0f;       // where it was when last drawn: this far to the left,
    float scrolls = 0.0f;      // 1 with an end that runs out of its room and a start that comes round, 0 all there
    float moved = 0.0f;        // 1 once it has left its start
    bool forward = false;      // between the two it goes on to the start that comes round, not back to the first
};

// Measured geometry of the collapsed idle strip, produced by
// IdleStrip::Measure. The loop uses totalWidth to size the
// island; IdleStrip::Draw uses the per-slot widths to place the clock and
// the weather reading inside it.
struct IdleStripMetrics {
    float clockWidth = 0.0f;
    float dateWidth = 0.0f;
    float dateShown[2] = {};       // 0..1, how much of its room it has before the clock, and after it
    float weatherWidth = 0.0f;     // icon + gap + temperature
    float weatherIconWidth = 0.0f;
    float weatherTempWidth = 0.0f;
    float rainWidth = 0.0f;        // of the rain that is coming, beside it
    float batteryWidth = 0.0f;     // the same with its charge
    float batteryTextWidth = 0.0f;
    float weatherShown = 0.0f;     // 0..1, how much of that room it has
    float rainShown = 0.0f;
    float batteryShown = 0.0f;
    float totalWidth = IdleStripLayout::kMinWidth;
};

// Substitutes '0' for every decimal digit before measuring.
//
// Proportional faces give '1' a visibly narrower advance than '0', so measuring
// the live clock would change the pill's width as the time changed. With
// seconds on, that is a resize and reposition every second, and a visible
// twitch. Normalising to the widest digit makes the width stable
// for a given digit count, and since '0' is never narrower than the digit it
// replaces, the real string is guaranteed to fit the box we reserve.
std::wstring WidestDigitForm(std::wstring text) {
    for (wchar_t& c : text) {
        if (c >= L'0' && c <= L'9') {
            c = L'0';
        }
    }
    return text;
}

// A scrolling text rests this long before it sets off, and the title goes at this pace (px a second).
constexpr double kMarqueeHold = 3.0;
constexpr float kTitleSpeed = 28.0f;
