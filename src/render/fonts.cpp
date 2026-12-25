// The fonts of the pill and the player, and how wide their texts are.
class Fonts {
   public:
    // Keyed on the string alone. EnsureTextFormats invalidates both caches
    // whenever it rebuilds the formats, so a cached width can never outlive the
    // font size it was measured at. Comparing the IDWriteTextFormat pointer
    // would not be enough, since a rebuilt format can land on the freed address.
    struct TextWidthCache {
        std::wstring key;
        float width = 0.0f;
        bool valid = false;
    };
    TextWidthCache idleClockWidthCache_;
    TextWidthCache idleDateWidthCache_;
    TextWidthCache pillTitleWidthCache_;
    TextWidthCache idleWeatherWidthCache_;
    TextWidthCache idleRainWidthCache_;
    TextWidthCache idleBatteryWidthCache_;
    TextWidthCache idleWeatherIconWidthCache_;

    float MeasureTextWidthCached(const std::wstring& text, IDWriteTextFormat* fmt,
                                 TextWidthCache& cache) {
        if (cache.valid && cache.key == text) {
            return cache.width;
        }

        float width = 0.0f;
        if (fmt && dwriteFactory_ && !text.empty()) {
            ComPtr<IDWriteTextLayout> layout;
            // Effectively unbounded wrap width: the idle formats are NO_WRAP, and
            // we want the natural advance, not a wrapped block.
            if (SUCCEEDED(dwriteFactory_->CreateTextLayout(
                    text.c_str(), static_cast<UINT32>(text.size()), fmt,
                    4096.0f, IdleStripLayout::kHeight, &layout)) &&
                layout) {
                DWRITE_TEXT_METRICS tm = {};
                if (SUCCEEDED(layout->GetMetrics(&tm))) {
                    width = std::max(tm.width, tm.widthIncludingTrailingWhitespace);
                }
            }
        }

        cache.key = text;
        cache.width = width;
        cache.valid = true;
        return width;
    }

    float lastFontScale_ = 0.0f, lastFontSize_ = 0.0f;   // with the monitor's scaling, and without
    std::wstring lastFontFamily_;
    // Ascent and cap height of the face a format resolves to, as fractions of the
    // em, so text can be centred on its capitals whatever font is in use.
    struct CapMetrics { float ascent = 0.92f, cap = 0.70f; };
    CapMetrics CapMetricsFor(IDWriteTextFormat* format) {
        CapMetrics m;
        if (!format || !dwriteFactory_) return m;
        ComPtr<IDWriteFontCollection> fonts;
        format->GetFontCollection(&fonts);
        if (!fonts) dwriteFactory_->GetSystemFontCollection(&fonts, FALSE);
        WCHAR name[128] = {};
        UINT32 index = 0;
        BOOL exists = FALSE;
        ComPtr<IDWriteFontFamily> family;
        ComPtr<IDWriteFont> font;
        if (!fonts || FAILED(format->GetFontFamilyName(name, 128)) ||
            FAILED(fonts->FindFamilyName(name, &index, &exists)) || !exists ||
            FAILED(fonts->GetFontFamily(index, &family)) ||
            FAILED(family->GetFirstMatchingFont(format->GetFontWeight(), format->GetFontStretch(), format->GetFontStyle(), &font)))
            return m;
        DWRITE_FONT_METRICS fm{};
        font->GetMetrics(&fm);
        if (fm.designUnitsPerEm == 0) return m;
        m.ascent = float(fm.ascent) / fm.designUnitsPerEm;
        m.cap = float(fm.capHeight) / fm.designUnitsPerEm;
        return m;
    }

    void EnsureTextFormats(const Settings& settings) {
        const float scale = SizeScale(settings);
        const std::wstring& fontFamily = settings.fontFamily;
        if (std::abs(scale - lastFontScale_) < 0.001f && settings.baseSizeScale == lastFontSize_ && fontFamily == lastFontFamily_) {
            return;
        }

        // Every format below is about to be recreated at a new size, so any
        // width measured against the old ones is stale.
        idleClockWidthCache_.valid = false;
        idleDateWidthCache_.valid = false;
        pillTitleWidthCache_.valid = false;
        idleWeatherWidthCache_.valid = false;
        idleWeatherIconWidthCache_.valid = false;
        idleRainWidthCache_.valid = false;
        idleBatteryWidthCache_.valid = false;

        textFormat_ = nullptr;
        mediaTitleFormat_ = nullptr;
        mediaArtistFormat_ = nullptr;
        idleTextFormat_ = nullptr;

        // Same rule as IslandUI::Ui::Font: the Segoe UI Variable cut for the size,
        // or the font chosen in settings.
        auto createFormat = [&](DWRITE_FONT_WEIGHT weight, float size,
                                ComPtr<IDWriteTextFormat>& out) {
            out = IslandUI::MakeFormat(dwriteFactory_.Get(), IslandUI::FaceFor(size * settings.baseSizeScale, fontFamily), size, weight);
        };

        createFormat(DWRITE_FONT_WEIGHT_SEMI_BOLD, 14.0f, textFormat_);
        // Player title and artist, sized for the expanded player.
        createFormat(DWRITE_FONT_WEIGHT_SEMI_BOLD, 15.0f, mediaTitleFormat_);
        createFormat(DWRITE_FONT_WEIGHT_NORMAL, 14.0f, mediaArtistFormat_);
        createFormat(DWRITE_FONT_WEIGHT_SEMI_BOLD, kPillTextPx, idleTextFormat_);

        if (textFormat_) {
            textFormat_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
        if (idleTextFormat_) {
            idleTextFormat_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            idleTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            idleTextFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }

        ++fontsMade_;

        lastFontScale_ = scale;
        lastFontSize_ = settings.baseSizeScale;
        lastFontFamily_ = fontFamily;
    }

    int fontsMade_ = 0;       // goes up when the text formats are made again: layouts that hold one are out of date
    ComPtr<IDWriteFactory> dwriteFactory_;
    ComPtr<IDWriteTextFormat> textFormat_;
    ComPtr<IDWriteTextFormat> mediaTitleFormat_;
    ComPtr<IDWriteTextFormat> mediaArtistFormat_;
    ComPtr<IDWriteTextFormat> idleTextFormat_;
};
