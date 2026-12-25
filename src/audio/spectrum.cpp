// How loud each part of the sound is, for the bars beside the cover.

// KSDATAFORMAT_SUBTYPE_IEEE_FLOAT
constexpr GUID kSubTypeIeeeFloat = {0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};

// What an audio device sends: channels side by side, in one of a few formats.
class Samples {
   public:
    Samples(const BYTE* data, const WAVEFORMATEX& format) : data_(data), bytes_(format.wBitsPerSample / 8u), channels_(format.nChannels) {
        WORD kind = format.wFormatTag;
        // Then the format is in the id, which starts with the same number and ends as all of them do.
        if (kind == WAVE_FORMAT_EXTENSIBLE && format.cbSize >= sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX)) {
            GUID id = reinterpret_cast<const WAVEFORMATEXTENSIBLE&>(format).SubFormat;
            const DWORD number = std::exchange(id.Data1, kSubTypeIeeeFloat.Data1);
            kind = id == kSubTypeIeeeFloat ? static_cast<WORD>(number) : WORD{0};
        }
        float_ = kind == WAVE_FORMAT_IEEE_FLOAT;
        known_ = data && channels_ > 0 && format.wBitsPerSample % 8 == 0 && format.nBlockAlign == bytes_ * channels_ &&
                 (float_ ? bytes_ == 4 : kind == WAVE_FORMAT_PCM && bytes_ >= 2 && bytes_ <= 4);
    }
    explicit operator bool() const { return known_; }

    // All channels of one moment as one, from -1 to 1.
    float Mono(size_t frame) const {
        float sum = 0.0f;
        for (unsigned channel = 0; channel < channels_; ++channel) sum += One(data_ + (frame * channels_ + channel) * bytes_);
        return sum / static_cast<float>(channels_);
    }

   private:
    float One(const BYTE* at) const {
        if (float_) {
            float value;
            memcpy(&value, at, sizeof(value));
            return std::isfinite(value) ? value : 0.0f;
        }
        int32_t value = 0;   // the bytes that are there are the highest ones, also for 24 bits
        memcpy(reinterpret_cast<BYTE*>(&value) + 4 - bytes_, at, bytes_);
        return static_cast<float>(value) / 2147483648.0f;
    }
    const BYTE* data_;
    unsigned bytes_, channels_;
    bool float_ = false, known_ = false;
};

// Audio thread only.
class Spectrum {
   public:
    using Bands = std::array<float, kSpectrumBands>;   // each from 0 to 1

    Spectrum() {
        for (size_t i = 0; i < kWindow; ++i) {
            fade_[i] = 0.5f - 0.5f * std::cos(kTau * static_cast<float>(i) / (kWindow - 1));   // Hann
            for (size_t bit = 1, to = kWindow / 2; to > 0; bit <<= 1, to >>= 1) if (i & bit) order_[i] |= static_cast<uint16_t>(to);
        }
        for (size_t i = 0; i < turns_.size(); ++i) turns_[i] = std::polar(1.0f, -kTau * static_cast<float>(i) / kWindow);
    }

    const Bands& Now() const { return bands_; }
    // Whether the bands have changed. Sound in a format that it can't read counts as silence.
    bool Hear(const BYTE* data, UINT32 frames, const WAVEFORMATEX& format) {
        const Samples samples(data, format);
        if (!samples || frames == 0) {
            Silence();
            return true;
        }
        SetRate(static_cast<float>(format.nSamplesPerSec));
        bool changed = false;
        for (UINT32 frame = 0; frame < frames; ++frame) {
            heard_[at_] = samples.Mono(frame);
            at_ = (at_ + 1) % kWindow;
            if (at_ % (kWindow / 2) != 0) continue;
            Measure();
            changed = true;
        }
        return changed;
    }
    void Silence() {
        for (float& band : bands_) band *= 0.88f;
    }

   private:
    static constexpr size_t kWindow = 1024;   // samples at a time, 21 ms. Each half is used twice.
    using Wave = std::array<std::complex<float>, kWindow>;

    // From 50 Hz to 14 kHz, each band as much higher than the one before as it is above the one before that. A band has at
    // least the step of the transform that is closest to it.
    void SetRate(float rate) {
        if (rate < 8000.0f) rate = 48000.0f;
        if (std::exchange(rate_, rate) == rate) return;
        constexpr float kLowest = 50.0f;
        const float highest = std::min(14000.0f, rate * 0.45f), step = rate / kWindow;
        const float apart = std::pow(highest / kLowest, 1.0f / (kSpectrumBands - 1)), half = std::sqrt(apart);
        constexpr int kLast = kWindow / 2 - 1;
        for (int band = 0; band < kSpectrumBands; ++band) {
            const float middle = kLowest * std::pow(apart, static_cast<float>(band)) / step;
            const int closest = static_cast<int>(std::lround(middle));
            const int from = std::clamp(std::min(static_cast<int>(middle / half), closest), 1, kLast);
            const int to = std::clamp(std::max(static_cast<int>(std::ceil(middle * half)), closest + 1), from + 1, kLast + 1);
            steps_[static_cast<size_t>(band)] = {from, to};
        }
    }

    // The fast Fourier transform, in place.
    void Transform(Wave& wave) const {
        for (size_t i = 0; i < kWindow; ++i) if (order_[i] > i) std::swap(wave[i], wave[order_[i]]);
        for (size_t half = 1; half < kWindow; half *= 2) {
            for (size_t start = 0; start < kWindow; start += half * 2) {
                for (size_t i = 0; i < half; ++i) {
                    const std::complex<float> turn = turns_[i * (kWindow / 2 / half)];
                    std::complex<float>&low = wave[start + i], &high = wave[start + i + half];
                    // By hand: the library's product looks for infinities each time.
                    const std::complex<float> turned(high.real() * turn.real() - high.imag() * turn.imag(), high.real() * turn.imag() + high.imag() * turn.real());
                    high = low - turned;
                    low += turned;
                }
            }
        }
    }

    void Measure() {
        Wave wave;
        for (size_t i = 0; i < kWindow; ++i) wave[i] = heard_[(at_ + i) % kWindow] * fade_[i];
        Transform(wave);

        Bands loud;
        float loudest = 0.0f;
        for (size_t band = 0; band < loud.size(); ++band) {
            const auto [from, to] = steps_[band];
            float sum = 0.0f, most = 0.0f;
            for (int i = from; i < to; ++i) {
                const float power = std::norm(wave[static_cast<size_t>(i)]);
                sum += power;
                most = std::max(most, power);
            }
            // Halfway between the mean and the most, so a single clear note counts too. High sounds are quieter in music.
            const float lift = 1.0f + 2.2f * static_cast<float>(band) / (kSpectrumBands - 1);
            loud[band] = std::sqrt((sum / static_cast<float>(to - from) + most) / 2.0f) * (4.0f / kWindow) * lift;
            loudest = std::max(loudest, loud[band]);
        }
        // Quiet music fills the bars as well, within some two seconds. Next to nothing stays nothing.
        range_ = std::max(loudest, range_ * 0.9965f);
        const float audible = std::min(loudest * 400.0f, 1.0f);
        for (size_t band = 0; band < loud.size(); ++band) {
            const float now = std::sqrt(std::min(loud[band] / std::max(range_, 0.004f), 1.0f)) * audible;
            bands_[band] += (now > bands_[band] ? 0.65f : 0.14f) * (now - bands_[band]);   // up fast, down slowly
        }
    }

    std::array<float, kWindow> heard_{}, fade_{};
    size_t at_ = 0;   // the oldest, and where the next one goes
    std::array<uint16_t, kWindow> order_{};
    std::array<std::complex<float>, kWindow / 2> turns_{};
    std::array<std::pair<int, int>, kSpectrumBands> steps_{};   // of the transform, from and up to
    float rate_ = 0.0f, range_ = 0.04f;
    Bands bands_{};
};
