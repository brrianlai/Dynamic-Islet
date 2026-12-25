// The speaker glyph, from Fluent speaker_2 and speaker_mute drawn in pieces: the body, an inner and an outer
// wave, and the cross. The waves follow the volume (none at 0%, the inner one below 50%, both from 50%) and give
// way to the cross when muted, each on its own spring. The player's speaker button and the Sound tile use it.
struct SpeakerIcon {
    static constexpr const char* kBody = "M 15 -4.25 L 15 -19.746 C 15 -20.825 13.726 -21.397 12.919 -20.68 L 8.428 -16.686 C 8.291 -16.564 8.113 -16.497 7.93 -16.497 L 4.25 -16.497 C 3.007 -16.497 2 -15.49 2 -14.247 L 2 -9.749 C 2 -8.506 3.007 -7.499 4.25 -7.499 L 7.93 -7.499 C 8.113 -7.499 8.291 -7.432 8.428 -7.31 L 12.919 -3.316 C 13.726 -2.6 15 -3.172 15 -4.25 Z";
    static constexpr const char* kWaveOuter = "M 18.992 -5.898 C 19.324 -5.651 19.794 -5.721 20.041 -6.054 C 21.272 -7.716 22 -9.774 22 -12.001 C 22 -14.227 21.272 -16.285 20.041 -17.947 C 19.794 -18.28 19.324 -18.35 18.992 -18.103 C 18.659 -17.857 18.589 -17.387 18.835 -17.054 C 19.881 -15.642 20.5 -13.894 20.5 -12.001 C 20.5 -10.107 19.881 -8.359 18.835 -6.947 C 18.589 -6.614 18.659 -6.144 18.992 -5.898 Z";
    static constexpr const char* kWaveInner = "M 17.143 -8.37 C 17.507 -8.173 17.962 -8.308 18.16 -8.672 C 18.696 -9.663 19 -10.797 19 -12.001 C 19 -13.204 18.696 -14.338 18.16 -15.329 C 17.962 -15.693 17.507 -15.828 17.143 -15.631 C 16.779 -15.434 16.643 -14.979 16.84 -14.615 C 17.261 -13.838 17.5 -12.948 17.5 -12.001 C 17.5 -11.053 17.261 -10.163 16.84 -9.386 C 16.643 -9.022 16.779 -8.567 17.143 -8.37 Z";
    static constexpr const char* kCross = "M 16.22 -9.22 C 16.513 -8.927 16.987 -8.927 17.28 -9.22 L 19 -10.94 L 20.72 -9.22 C 21.013 -8.927 21.487 -8.927 21.78 -9.22 C 22.073 -9.513 22.073 -9.988 21.78 -10.281 L 20.061 -12.001 L 21.78 -13.72 C 22.073 -14.013 22.073 -14.488 21.78 -14.781 C 21.487 -15.074 21.013 -15.074 20.72 -14.781 L 19 -13.061 L 17.28 -14.781 C 16.987 -15.074 16.513 -15.074 16.22 -14.781 C 15.927 -14.488 15.927 -14.013 16.22 -13.72 L 17.939 -12.001 L 16.22 -10.281 C 15.927 -9.988 15.927 -9.513 16.22 -9.22 Z";
    ComPtr<ID2D1PathGeometry> body, waveIn, waveOut, cross;
    // They snap only after a long absence. A short one (the output menu holds frames while it is open) still animates,
    // so a device switch changes the waves smoothly.
    Animated inner{0.0f, 2.0}, outer{0.0f, 2.0}, mute{0.0f, 2.0};

    void Update(float level, bool muted) {
        inner.To(level > 0.005f ? 1.0f : 0.0f, Springs::kLift);
        outer.To(level >= 0.5f ? 1.0f : 0.0f, Springs::kLift);
        mute.To(muted ? 1.0f : 0.0f, Springs::kCross);   // overshoots a little: the cross pops
    }
    // Centered on c (the 24-unit grid's center), `scale` px per grid unit.
    void Draw(RenderCore& core, D2D1_POINT_2F c, float scale, float alpha, const D2D1_COLOR_F& ink = IslandUI::White(1.0f)) {
        if (!body) body = core.glyphs_.BuildGridGlyph(kBody, 1.0f);
        if (!waveIn) waveIn = core.glyphs_.BuildGridGlyph(kWaveInner, 1.0f);
        if (!waveOut) waveOut = core.glyphs_.BuildGridGlyph(kWaveOuter, 1.0f);
        if (!cross) cross = core.glyphs_.BuildGridGlyph(kCross, 1.0f);
        core.glyphs_.FillTransportGlyph(body.Get(), c, scale, alpha, ink);
        const float t = static_cast<float>(mute);
        const float tc = std::clamp(t, 0.0f, 1.0f);
        // The waves and the cross sit right of the body; each scales about its own middle (grid x 19).
        const float pieceX = c.x + 7.0f * scale;
        auto piece = [&](ID2D1Geometry* g, float s, float a) {
            if (!g || a < 0.004f) return;
            const Transformed placed(core.target_.Get(), D2D1::Matrix3x2F::Scale(s, s, D2D1::Point2F(pieceX, c.y)));
            core.glyphs_.FillTransportGlyph(g, c, scale, a, ink);
        };
        const float wi = std::clamp(static_cast<float>(inner), 0.0f, 1.0f) * (1.0f - tc);
        const float wo = std::clamp(static_cast<float>(outer), 0.0f, 1.0f) * (1.0f - tc);
        piece(waveIn.Get(), 0.55f + 0.45f * wi, alpha * wi);
        piece(waveOut.Get(), 0.55f + 0.45f * wo, alpha * wo);
        piece(cross.Get(), std::max(0.0f, 0.4f + 0.6f * t), alpha * tc);
    }
};
