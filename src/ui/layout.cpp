// Layout
//
// A view starts with the box it was given and takes pieces off it, or shares it out in rows and columns. What is drawn
// and what can be clicked come from the same box, so they can't drift apart. Plain sums, no drawing
// (tests/tools_test.cpp).
struct Box : D2D1_RECT_F {
    constexpr Box() : D2D1_RECT_F{} {}
    constexpr Box(float l, float t, float r, float b) : D2D1_RECT_F{l, t, r, b} {}
    constexpr Box(const D2D1_RECT_F& r) : D2D1_RECT_F(r) {}

    constexpr float W() const { return right - left; }
    constexpr float H() const { return bottom - top; }
    constexpr D2D1_POINT_2F Centre() const { return {(left + right) * 0.5f, (top + bottom) * 0.5f}; }

    // The strip along one edge, leaving this box as it is.
    constexpr Box Left(float w) const { return {left, top, left + w, bottom}; }
    constexpr Box Right(float w) const { return {right - w, top, right, bottom}; }
    constexpr Box Top(float h) const { return {left, top, right, top + h}; }
    constexpr Box Bottom(float h) const { return {left, bottom - h, right, bottom}; }
    // The same, but this box gives the strip up, and `gap` more.
    constexpr Box CutRight(float w, float gap = 0.0f) { const Box b = Right(w); right -= w + gap; return b; }

    constexpr Box Inset(float x, float y) const { return {left + x, top + y, right - x, bottom - y}; }   // less than 0: bigger
    constexpr Box Moved(float x, float y) const { return {left + x, top + y, right + x, bottom + y}; }
    // One of this size in the middle.
    constexpr Box Middle(float w, float h) const {
        const D2D1_POINT_2F c = Centre();
        return {c.x - w * 0.5f, c.y - h * 0.5f, c.x + w * 0.5f, c.y + h * 0.5f};
    }
    constexpr Box Scaled(float by) const { return Middle(W() * by, H() * by); }
    constexpr Box MiddleRow(float h) const { return Middle(W(), h); }
};
constexpr Box Around(D2D1_POINT_2F c, float halfW, float halfH) { return {c.x - halfW, c.y - halfH, c.x + halfW, c.y + halfH}; }
// Part of the way from one to the other.
constexpr Box Between(const Box& a, const Box& b, float t) {
    return {std::lerp(a.left, b.left, t), std::lerp(a.top, b.top, t), std::lerp(a.right, b.right, t), std::lerp(a.bottom, b.bottom, t)};
}
constexpr Box Around(D2D1_POINT_2F c, float half) { return Around(c, half, half); }

// How wide a column is (or how tall a row): so many pixels, or a share of what the fixed ones leave.
struct Size { float px = 0.0f, share = 0.0f; };
constexpr Size Fixed(float px) { return {px, 0.0f}; }
constexpr Size Share(float parts = 1.0f) { return {0.0f, parts}; }

template <size_t N>
constexpr std::array<Box, N> Split(const Box& area, const Size (&sizes)[N], float gap, bool across) {
    float room = (across ? area.W() : area.H()) - gap * static_cast<float>(N - 1), shares = 0.0f;
    for (const Size& s : sizes) {
        room -= s.px;
        shares += s.share;
    }
    std::array<Box, N> out;
    float at = across ? area.left : area.top;
    for (size_t i = 0; i < N; ++i) {
        const float size = sizes[i].px + (shares > 0.0f ? room * sizes[i].share / shares : 0.0f);
        out[i] = across ? Box{at, area.top, at + size, area.bottom} : Box{area.left, at, area.right, at + size};
        at += size + gap;
    }
    return out;
}
template <size_t N>
constexpr std::array<Box, N> Columns(const Box& area, const Size (&sizes)[N], float gap = 0.0f) { return Split(area, sizes, gap, true); }
template <size_t N>
constexpr std::array<Box, N> Rows(const Box& area, const Size (&sizes)[N], float gap = 0.0f) { return Split(area, sizes, gap, false); }

// The i-th of equal cells, counted row by row.
constexpr Box Cell(const Box& area, int columns, int rows, int i, float gap = 0.0f) {
    const float w = (area.W() - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
    const float h = (area.H() - gap * static_cast<float>(rows - 1)) / static_cast<float>(rows);
    const int column = i % columns, row = i / columns;
    const float x = area.left + static_cast<float>(column) * (w + gap), y = area.top + static_cast<float>(row) * (h + gap);
    return {x, y, x + w, y + h};
}
