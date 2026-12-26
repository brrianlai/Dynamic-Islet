struct MarqueeLayoutCache {
    std::wstring text;
    IDWriteTextFormat* format = nullptr;
    int fontsMade = 0;         // a font made again can sit where the old one was
    float wrapWidth = 0.0f;
    ComPtr<IDWriteTextLayout> layout;
    DWRITE_TEXT_METRICS metrics{};
    double startedAt = -1.0;   // when its rest and glide began
    float offset = 0.0f;       // where it was when last drawn: this far to the left,
    float scrolls = 0.0f;      // 1 if it is too long and goes round, 0 if all of it fits
    float moved = 0.0f;        // 1 once it has left its start
    bool forward = false;      // it is on its way to the start that comes round, not back to the first
};

// From IdleStrip::Measure. The loop uses totalWidth to size the island; IdleStrip::Draw uses the widths of the parts.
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

// Every digit as a 0, the widest one: the pill keeps its width as the time changes.
std::wstring WidestDigitForm(std::wstring text) {
    for (wchar_t& c : text) {
        if (c >= L'0' && c <= L'9') {
            c = L'0';
        }
    }
    return text;
}

// A scrolling text's rest before it sets off, and the title's pace (px a second).
constexpr double kMarqueeHold = 3.0;
constexpr float kTitleSpeed = 28.0f;
