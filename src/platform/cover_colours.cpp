// The colours of a cover
//
// Pixels are counted in a grid of 16 steps of red, green and blue, the vivid ones for more. Among the three fullest cells
// the most vivid wins, so a large beige background doesn't beat a smaller bright figure.
namespace CoverColourCells {

struct Cell {
    uint32_t weight = 0, r = 0, g = 0, b = 0, saturation = 0;   // sums, each pixel by its weight
    float Vividness() const { return static_cast<float>(saturation) / static_cast<float>(weight); }
    D2D1_COLOR_F Average() const {
        const float by = 1.0f / (255.0f * static_cast<float>(weight));
        return {static_cast<float>(r) * by, static_cast<float>(g) * by, static_cast<float>(b) * by, 1.0f};
    }
    void Add(const Cell& o) {
        weight += o.weight;
        r += o.r;
        g += o.g;
        b += o.b;
        saturation += o.saturation;
    }
};
constexpr int kSteps = 16;
using Grid = std::vector<Cell>;
size_t At(int r, int g, int b) { return static_cast<size_t>((r * kSteps + g) * kSteps + b); }

Grid Count(const BitmapPixels& pixels) {
    Grid grid(kSteps * kSteps * kSteps);
    for (size_t i = 0; i + 3 < pixels.bgra.size(); i += 4) {
        const uint32_t b = pixels.bgra[i], g = pixels.bgra[i + 1], r = pixels.bgra[i + 2], a = pixels.bgra[i + 3];
        const uint32_t saturation = std::max({r, g, b}) - std::min({r, g, b}), brightness = (54 * r + 183 * g + 19 * b) / 256;
        // Clear pixels, near black, near white and near grey ones say nothing.
        if (a < 32 || brightness < 36 || brightness > 220 || saturation < 28) continue;
        const uint32_t weight = 1 + saturation / 32;
        grid[At(int(r / kSteps), int(g / kSteps), int(b / kSteps))].Add({weight, r * weight, g * weight, b * weight, saturation * weight});
    }
    return grid;
}
// A colour on the edge between cells is split among them, so the ones around it count as well.
Cell WithNeighbours(const Grid& grid, size_t index) {
    const int at = static_cast<int>(index), r = at / (kSteps * kSteps), g = at / kSteps % kSteps, b = at % kSteps;
    Cell sum;
    for (int i = std::max(r - 1, 0); i <= std::min(r + 1, kSteps - 1); ++i)
        for (int j = std::max(g - 1, 0); j <= std::min(g + 1, kSteps - 1); ++j)
            for (int k = std::max(b - 1, 0); k <= std::min(b + 1, kSteps - 1); ++k) sum.Add(grid[At(i, j, k)]);
    return sum;
}

}  // namespace CoverColourCells

// A cover without any, such as a black and white one, keeps the usual two.
CoverColours SampleCoverColours(const BitmapPixels& pixels) {
    using namespace CoverColourCells;
    const Grid grid = Count(pixels);
    std::vector<size_t> fullest;
    for (size_t i = 0; i < grid.size(); ++i) if (grid[i].weight > 0) fullest.push_back(i);
    if (fullest.empty()) return {};
    const size_t top = std::min<size_t>(3, fullest.size());
    std::partial_sort(fullest.begin(), fullest.begin() + top, fullest.end(),
                      [&](size_t a, size_t b) { return std::pair(grid[b].weight, a) < std::pair(grid[a].weight, b); });
    fullest.resize(top);
    const size_t best = *std::max_element(fullest.begin(), fullest.end(),
                                          [&](size_t a, size_t b) { return grid[a].Vividness() < grid[b].Vividness(); });
    const D2D1_COLOR_F first = WithNeighbours(grid, best).Average();

    // The waveform runs to a second one: another of the three if it is clearly different, or a lighter shade.
    D2D1_COLOR_F second = {first.r + (1.0f - first.r) * 0.45f, first.g + (1.0f - first.g) * 0.45f, first.b + (1.0f - first.b) * 0.45f, 1.0f};
    for (size_t i : fullest) {
        const D2D1_COLOR_F c = grid[i].Average();
        if (i == best || std::fabs(c.r - first.r) + std::fabs(c.g - first.g) + std::fabs(c.b - first.b) <= 0.35f) continue;
        second = c;
        break;
    }
    return {ReadableOn(first, SystemColor::kBackground), ReadableOn(second, SystemColor::kBackground)};
}
