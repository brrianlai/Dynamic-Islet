// The waveform next to the title.
class WaveBars {
   public:
    explicit WaveBars(Canvas& canvas) : canvas_(canvas) {}

    // Audio bars: thin capsules that rise and fall independently with
    // the music (one frequency band each, low to high), tinted left to right with
    // two colours from the cover. Quiet bars shrink to round dots.
    // Paused, the bars settle to grey dots, and the cover's colours ease back on play.
    // `closed`: on the closed island.
    void Draw(bool playing, const CoverColours& colours, D2D1_RECT_F rect, bool closed = false) {
        const auto& [first, second] = colours;
        const bool here = specSeen_.Here();
        const float dt = g_frame.real;   // the music's own pace
        const float w = rect.right - rect.left;
        const float h = rect.bottom - rect.top;
        if (w < 4.0f || h < 2.0f) return;
        const float playTarget = playing ? 1.0f : 0.0f;
        spectrumPlay_ = !here ? playTarget
                                   : spectrumPlay_ + (playTarget - spectrumPlay_) * (1.0f - std::exp(-dt / 0.16f));
        if (std::fabs(playTarget - spectrumPlay_) < 0.002f) spectrumPlay_ = playTarget;
        const float play = SmoothStep01(spectrumPlay_);
        const D2D1_COLOR_F idle = D2D1::ColorF(0.56f, 0.56f, 0.58f, 0.55f);   // systemGray, dimmed
        bool moving = spectrumPlay_ != playTarget;

        const float gap = 2.2f;
        const int count = std::clamp(static_cast<int>((w + gap) / (2.6f + gap)), 3, kWaveBars);
        const float barW = (w - gap * static_cast<float>(count - 1)) / static_cast<float>(count);
        const float cy = (rect.top + rect.bottom) * 0.5f;
        for (int i = 0; i < count; ++i) {
            // Bands 1..~17 cover bass to upper mids, where music actually moves.
            const float f = count > 1 ? static_cast<float>(i) / static_cast<float>(count - 1) : 0.0f;
            const float bf = 1.0f + f * 16.0f;
            const int b0 = std::min(static_cast<int>(bf), kSpectrumBands - 2);
            const float frac = bf - static_cast<float>(b0);
            const float v = std::clamp(g_bands[b0].load(std::memory_order_relaxed) * (1.0f - frac) +
                                      g_bands[b0 + 1].load(std::memory_order_relaxed) * frac, 0.0f, 1.0f) * play;
            if (!here) {
                waveBarLevel_[i] = v;
            } else {
                // Eased rise, slow settle; slower still as the music stops, so the bars sink to rest.
                const float tau = v > waveBarLevel_[i] ? 0.10f : (playTarget > 0.0f ? 0.26f : 0.34f);
                waveBarLevel_[i] += (v - waveBarLevel_[i]) * (1.0f - std::exp(-dt / tau));
            }
            moving |= waveBarLevel_[i] > 0.002f;
            const float bh = std::max(barW, h * (0.14f + 0.86f * waveBarLevel_[i]));
            const float x = rect.left + static_cast<float>(i) * (barW + gap);
            const D2D1_RECT_F bar = D2D1::RectF(x, cy - bh * 0.5f, x + barW, cy + bh * 0.5f);
            const float ar = first.r + (second.r - first.r) * f;
            const float ag = first.g + (second.g - first.g) * f;
            const float ab = first.b + (second.b - first.b) * f;
            const D2D1_COLOR_F c = D2D1::ColorF(idle.r + (ar - idle.r) * play, idle.g + (ag - idle.g) * play,
                                                idle.b + (ab - idle.b) * play, idle.a + (1.0f - idle.a) * play);
            canvas_.FillRound(bar, barW * 0.5f, c);
        }
        // Keep the bars moving while they are on screen; paused and settled, stay still.
        if (playTarget > 0.0f || moving) closed ? KeepAnimatingSlowly() : KeepAnimatingGently();
    }

   private:
    Canvas& canvas_;
    static constexpr int kWaveBars = 16;
    float waveBarLevel_[kWaveBars] = {};
    float spectrumPlay_ = 0.0f;   // 1 playing, 0 paused; eases the bars' colour and height
    Presence     specSeen_;
};
