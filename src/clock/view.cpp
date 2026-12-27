namespace Clock {

class View {
   public:
    explicit View(RenderCore& core) : core_(core) {}
    RenderCore& core_;
    // The date over a large time, centered as one block. Laid out on the 380 x 184 card and scaled to fit.
    void Draw(D2D1_RECT_F rect, const Settings& settings, const SYSTEMTIME& local) {
        const float w = rect.right - rect.left, h = rect.bottom - rect.top;
        if (w <= 1.0f || h <= 1.0f || !core_.dwriteFactory_) return;
        const RenderCore::CardSpace card(core_.target_.Get(), rect);
        IslandUI::Ui& ui = core_.IslandUiFor(settings, 1.0f);

        const std::vector<GlidingText> lines = LayOut(ui, settings, local);
        // On its way, the time is in parts, each with its own place to go to.
        std::vector<GlidingText> parts;
        for (const GlidingText& line : lines) {
            if (line.key == kTime) parts.append_range(PartsOf(ui, line));
            else parts.push_back(line);
        }
        std::tuple chosen{TimeStyle(settings), settings.secondsExpanded, settings.amPmExpanded, settings.dateFormat, settings.dateFirst, settings.zones};
        const bool rewritten = std::get<0>(chosen) != std::get<0>(chosen_);
        for (GlidingText& part : parts) part.rolls = rewritten && IsElsewhere(part.key);
        const bool changed = std::exchange(chosen_, chosen) != chosen;
        if (parts_.Step(std::move(parts), changed)) {
            parts_.Draw(core_.target_.Get(), [&](const GlidingText& text, D2D1_POINT_2F at, float px, float alpha) { DrawWords(ui, text, at, px, alpha); });
        } else {
            for (const GlidingText& line : lines) DrawWords(ui, line, line.at, line.px, 1.0f);
        }
    }

   private:
    // The three columns of time zones have a city, a time, and an offset each. A part of the time is a digit, counted from the
    // right of its number, or what is between two numbers, before them, or after them.
    enum : int { kDate, kZone, kTime, kColumn, kBefore = kColumn + 3 * kMostZones, kAfter, kNumber, kEachNumber = 8, kKeys = kNumber + 4 * kEachNumber };
    static bool IsElsewhere(int key) { return key == kZone || (key >= kColumn && key < kBefore && (key - kColumn) % 3 == 1); }   // the time in another zone
    static constexpr char kLines[kKeys] = {};   // tells them apart (TextCache::DrawLayout)
    struct There { std::wstring city, time, day, offset; };   // offset: "+14h", empty when it is the same time
    static std::vector<There> Elsewhere(const Settings& settings, const SYSTEMTIME& local) {
        std::vector<There> out;
        for (const ZoneChoice& zone : settings.zones) {
            SYSTEMTIME there = {};
            if (!TimeInZone(zone.id, &there)) continue;
            const auto minutes = [](SYSTEMTIME t) {
                t.wSecond = t.wMilliseconds = 0;
                return TicksOf(t) / kTicksPerMinute;
            };
            const int64_t ahead = minutes(there) - minutes(local), away = std::abs(ahead);
            std::wstring offset = ahead == 0 ? L"" : std::format(L"{}{}h", ahead < 0 ? L"\u2212" : L"+", away / 60);
            if (away % 60) offset += std::format(L"{}m", away % 60);
            const int days = (there.wYear * 400 + there.wMonth * 32 + there.wDay) - (local.wYear * 400 + local.wMonth * 32 + local.wDay);
            out.push_back({zone.city, FormatIslandTime(there, settings.clockFollowSystem, settings.use24HourClock, false),
                           days > 0 ? L"Tomorrow" : days < 0 ? L"Yesterday" : L"Today", std::move(offset)});
        }
        return out;
    }
    // The date, the time, and the other time zones, centered as one block. `at`: the middle of each, on its baseline.
    static std::vector<GlidingText> LayOut(IslandUI::Ui& ui, const Settings& settings, const SYSTEMTIME& local) {
        constexpr float kMaxW = kIslandWidth - 2.0f * IslandSpacing::kEdge, kMiddle = 0.5f * kIslandWidth, kGap = 20.0f, kColumns = 32.0f;   // the last: their height
        GlidingText time{.key = kTime, .text = ExpandedTime(local, settings), .px = 80.0f, .ink = IslandUI::White(1.0f), .ticks = settings.secondsExpanded};   // so that it stays in place
        GlidingText date{.key = kDate, .text = FormatIslandDate(local, settings.dateFormat, L"dddd, MMMM d"), .px = 15.0f, .ink = IslandUI::White(0.85f),
                         .longest = {kIslandWidth, 30.0f}};   // it doesn't cross the time
        // Seconds or a long locale format: it shrinks to fit.
        if (const float width = WidthOf(ui, time); width > kMaxW) time.px *= kMaxW / width;
        const auto capOf = [&](const GlidingText& text) { return text.text.empty() ? 0.0f : IslandUI::CapHeight(ui, text.px, text.weight); };

        // One zone gets a line: "Tokyo  9:56 AM · Tomorrow, +14h". Several get a column each.
        const std::vector<There> others = Elsewhere(settings, local);
        const bool columns = others.size() > 1;
        GlidingText zone{.key = kZone, .px = 13.0f, .weight = DWRITE_FONT_WEIGHT_MEDIUM, .ink = SystemColor::kSecondaryLabel};
        if (others.size() == 1) {
            zone.text = std::format(L"{}  {}  \u00B7  {}{}{}", others[0].city, others[0].time, others[0].day, others[0].offset.empty() ? L"" : L", ", others[0].offset);
        }
        const float zoneGap = others.empty() ? 0.0f : columns ? 14.0f : 16.0f, zoneCap = columns ? kColumns : capOf(zone);

        const float dateCap = capOf(date), timeCap = capOf(time), top = (kIslandHeight - (dateCap + kGap + timeCap + zoneGap + zoneCap)) * 0.5f;
        const float under = top + dateCap + kGap + timeCap + zoneGap;
        date.at = {kMiddle, settings.dateFirst ? top + dateCap : top + timeCap + kGap + dateCap};
        time.at = {kMiddle, settings.dateFirst ? top + dateCap + kGap + timeCap : top + timeCap};
        zone.at = {kMiddle, under + zoneCap};
        std::vector<GlidingText> out{date, time};
        if (!zone.text.empty()) out.push_back(zone);
        if (columns) AddColumns(ui, others, Box{IslandSpacing::kEdge, under, kIslandWidth - IslandSpacing::kEdge, under + kColumns}, out);
        return out;
    }
    static void AddColumns(IslandUI::Ui& ui, const std::vector<There>& others, const Box& area, std::vector<GlidingText>& out) {
        constexpr float kSmall = 11.5f, kGap = 10.0f;
        for (size_t i = 0; i < others.size(); ++i) {
            const int key = kColumn + 3 * static_cast<int>(i);
            const Box cell = Cell(area, static_cast<int>(others.size()), 1, static_cast<int>(i), kGap);
            GlidingText city{.key = key, .text = others[i].city, .px = kSmall, .weight = DWRITE_FONT_WEIGHT_MEDIUM, .ink = SystemColor::kSecondaryLabel, .room = cell.W()};
            GlidingText time{.key = key + 1, .text = others[i].time, .px = 13.0f, .ink = IslandUI::White(0.85f), .ticks = true};
            GlidingText offset{.key = key + 2, .text = others[i].offset, .px = kSmall, .weight = DWRITE_FONT_WEIGHT_MEDIUM, .ink = SystemColor::kSecondaryLabel};
            const float wide = WidthOf(ui, time), off = WidthOf(ui, offset), left = cell.Center().x - 0.5f * (wide + (off > 0.0f ? 5.0f + off : 0.0f));
            city.at = {cell.Center().x, cell.top + 8.0f + IslandUI::BaselineFromMiddle(ui, city.px, city.weight)};
            time.at = {left + 0.5f * wide, cell.bottom - 8.5f + IslandUI::BaselineFromMiddle(ui, time.px, time.weight)};
            offset.at = {left + wide + 5.0f + 0.5f * off, time.at.y};
            for (GlidingText* text : {&city, &time, &offset}) out.push_back(std::move(*text));
        }
    }
    static IDWriteTextLayout* LayoutOf(IslandUI::Ui& ui, const GlidingText& text) {
        return TextCache::Get(ui.dw, text.text, IslandUI::LineFont(ui, text.px, text.weight), TextCache::kNoEnd, 400.0f, text.ticks);
    }
    static float WidthOf(IslandUI::Ui& ui, const GlidingText& text) { return IslandUI::LineWidth(LayoutOf(ui, text)); }
    static std::vector<GlidingText> PartsOf(IslandUI::Ui& ui, const GlidingText& time) {
        std::vector<GlidingText> out;
        IDWriteTextLayout* layout = LayoutOf(ui, time);
        if (!layout) return out;
        const float left = time.at.x - 0.5f * IslandUI::LineWidth(layout);
        const auto xOf = [&](size_t i) {
            DWRITE_HIT_TEST_METRICS m{};
            float x = 0.0f, y = 0.0f;
            layout->HitTestTextPosition(static_cast<UINT32>(i), FALSE, &x, &y, &m);
            return left + x;
        };
        const auto add = [&](int key, size_t from, size_t to) {
            GlidingText part = time;
            part.key = std::min(key, kKeys - 1);
            part.text = time.text.substr(from, to - from);
            part.at.x = 0.5f * (xOf(from) + xOf(to));
            out.push_back(std::move(part));
        };
        const auto digit = [](wchar_t c) { return c >= L'0' && c <= L'9'; };
        int number = 0;
        for (size_t i = 0, end = 0; i < time.text.size(); i = end) {
            const bool digits = digit(time.text[i]);
            while (end < time.text.size() && digit(time.text[end]) == digits) ++end;
            if (digits) {
                for (size_t k = i; k < end; ++k) add(kNumber + number * kEachNumber + static_cast<int>(end - 1 - k), k, k + 1);
                ++number;
            } else {
                add(number == 0 ? kBefore : end == time.text.size() ? kAfter : kNumber + number * kEachNumber - 1, i, end);
            }
        }
        return out;
    }
    void DrawWords(IslandUI::Ui& ui, const GlidingText& text, D2D1_POINT_2F at, float px, float alpha) {
        IDWriteTextLayout* layout = LayoutOf(ui, text);
        if (!layout) return;
        const D2D1_COLOR_F ink = SystemColor::A(text.ink, alpha);
        const float width = IslandUI::LineWidth(layout), zoom = px / text.px;
        const Transformed zoomed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(zoom, zoom, at));
        if (width > text.room) {
            const float middle = at.y - IslandUI::BaselineFromMiddle(ui, text.px, text.weight);
            return IslandUI::Text(ui, text.text, text.px, text.weight, Around({at.x, middle}, 0.5f * text.room, text.px), ink);
        }
        TextCache::DrawLayout(core_.target_.Get(), {at.x - 0.5f * width, at.y - TextCache::BaselineOf(layout)}, layout, ui.Color(ink), D2D1_DRAW_TEXT_OPTIONS_NONE, &kLines[text.key]);
    }

    GlidingTexts parts_;
    std::tuple<int, bool, bool, std::wstring, bool, std::vector<ZoneChoice>> chosen_;
};

}
