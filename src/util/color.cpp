// How bright a colour is to the eye, from 0 to 1 (WCAG's relative luminance).
float Luminance(D2D1_COLOR_F c) {
    const auto linear = [](float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); };
    return 0.2126f * linear(c.r) + 0.7152f * linear(c.g) + 0.0722f * linear(c.b);
}

// A cover's colour, light enough to be seen on the dark island: at least 3 to 1, as WCAG asks for graphics. It keeps its
// hue; a dull one gets some more colour, and one that is nearly white loses a little of its light.
D2D1_COLOR_F ReadableOn(D2D1_COLOR_F colour, D2D1_COLOR_F background) {
    const float most = std::max({colour.r, colour.g, colour.b}), least = std::min({colour.r, colour.g, colour.b}), range = most - least;
    float light = (most + least) / 2.0f;
    float vivid = range <= 0.0f ? 0.0f : range / (1.0f - std::abs(2.0f * light - 1.0f));   // as in HSL
    if (vivid > 0.01f) vivid = std::max(vivid, 0.35f);
    light = std::min(light, 0.85f);

    // Where each channel is between the least (-1) and the most (+1) stays the same: that is the hue.
    const auto at = [&](float channel) { return range <= 0.0f ? 0.0f : 2.0f * (channel - least) / range - 1.0f; };
    const auto lit = [&](float l) {
        const float reach = vivid * std::min(l, 1.0f - l);
        return D2D1_COLOR_F{l + reach * at(colour.r), l + reach * at(colour.g), l + reach * at(colour.b), colour.a};
    };
    const float wanted = 3.0f * (Luminance(background) + 0.05f) - 0.05f;
    while (light < 0.95f && Luminance(lit(light)) < wanted) light += 0.02f;
    return lit(light);
}
