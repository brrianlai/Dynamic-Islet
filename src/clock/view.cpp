// The clock tab.
namespace Clock {

class View {
   public:
    explicit View(RenderCore& core) : core_(core) {}
    RenderCore& core_;
    // Lock-screen style clock: the date in small semibold text over a large time,
    // centred as one block. Laid out on the 380 x 184 card and scaled to fit.
    void Draw(D2D1_RECT_F rect, const Settings& settings, const SYSTEMTIME& local) {
        const float w = rect.right - rect.left, h = rect.bottom - rect.top;
        if (w <= 1.0f || h <= 1.0f || !core_.dwriteFactory_) return;
        const RenderCore::CardSpace card(core_.target_.Get(), rect);
        IslandUI::Ui& ui = core_.IslandUiFor(settings, 1.0f);

        // The big clock has no AM/PM marker unless Clock.AmPm asks for it.
        const std::wstring timeText = ExpandedTime(local, settings);
        const std::wstring dateText = FormatIslandDate(local, settings.dateFormat, L"dddd, MMMM d");

        struct Run { ComPtr<IDWriteTextLayout> layout; float width = 0, baseline = 0, cap = 0; };
        auto make = [&](const std::wstring& s, float px, DWRITE_FONT_WEIGHT weight) {
            Run r;
            IDWriteTextFormat* f = ui.Font(px, weight);
            if (!f || s.empty()) return r;
            r.cap = px * core_.CapMetricsFor(f).cap;   // cap / figure height
            f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
            if (FAILED(core_.dwriteFactory_->CreateTextLayout(s.c_str(), UINT32(s.size()), f, 4096.0f, 400.0f, &r.layout)))
                return r;
            r.layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            DWRITE_TEXT_METRICS tm{};
            DWRITE_LINE_METRICS lm{};
            UINT32 lines = 0;
            if (SUCCEEDED(r.layout->GetMetrics(&tm))) r.width = tm.width;
            if (SUCCEEDED(r.layout->GetLineMetrics(&lm, 1, &lines)) && lines > 0) r.baseline = lm.baseline;
            return r;
        };

        constexpr float kMaxW = kIslandWidth - 2.0f * IslandSpacing::kEdge;
        float px = 80.0f;
        Run time;
        for (int pass = 0; pass < 2; ++pass) {
            time = make(timeText, px, DWRITE_FONT_WEIGHT_SEMI_BOLD);
            if (time.width <= kMaxW || time.width <= 0.0f) break;
            px *= kMaxW / time.width;   // seconds or a long locale format: shrink to fit
        }
        const float datePx = 15.0f;
        Run date = make(dateText, datePx, DWRITE_FONT_WEIGHT_SEMI_BOLD);

        // Date and figures with a gap between, centred as one block. "Date
        // first" puts the date on top; otherwise it
        // sits under the time.
        // Another time zone: "Tokyo  9:56 AM · Tomorrow, +14h", small, under the block. Several have a column each, with the
        // city over the time and how far off it is.
        const std::vector<There> others = Elsewhere(settings, local);
        const bool columns = others.size() > 1;
        const std::wstring zoneText = others.size() == 1 ? std::format(L"{}  {}  \u00B7  {}{}{}", others[0].city, others[0].time, others[0].day,
                                                                       others[0].offset.empty() ? L"" : L", ", others[0].offset) : std::wstring();
        constexpr float kColumns = 32.0f;   // how tall those are
        const float zonePx = 13.0f, zoneGap = others.empty() ? 0.0f : columns ? 14.0f : 16.0f;
        Run zone = zoneText.empty() ? Run{} : make(zoneText, zonePx, DWRITE_FONT_WEIGHT_MEDIUM);
        const float zoneCap = columns ? kColumns : zone.cap;

        const float dateCap = date.cap, timeCap = time.cap, gap = 20.0f;
        const float top = (kIslandHeight - (dateCap + gap + timeCap + zoneGap + zoneCap)) * 0.5f;
        const float dateCapTop = settings.dateFirst ? top : top + timeCap + gap;
        const float timeCapTop = settings.dateFirst ? top + dateCap + gap : top;

        const float tx = (kIslandWidth - time.width) * 0.5f;
        const float timeBaseline = timeCapTop + timeCap;
        if (ID2D1SolidColorBrush* b = ui.Color(IslandUI::White(0.85f)); b && date.layout) {
            TextCache::DrawLayout(core_.target_.Get(), D2D1::Point2F((kIslandWidth - date.width) * 0.5f, dateCapTop + dateCap - date.baseline),
                                    date.layout.Get(), b, D2D1_DRAW_TEXT_OPTIONS_NONE, &kLines[0]);
        }
        if (ID2D1SolidColorBrush* b = ui.Color(IslandUI::White(1.0f)); b && time.layout) {
            TextCache::DrawLayout(core_.target_.Get(), D2D1::Point2F(tx, timeBaseline - time.baseline), time.layout.Get(), b, D2D1_DRAW_TEXT_OPTIONS_NONE, &kLines[1]);
        }
        if (zone.layout) {
            const float zoneCapTop = top + dateCap + gap + timeCap + zoneGap;
            if (ID2D1SolidColorBrush* b = ui.Color(SystemColor::kSecondaryLabel)) {
                TextCache::DrawLayout(core_.target_.Get(), D2D1::Point2F((kIslandWidth - zone.width) * 0.5f, zoneCapTop + zoneCap - zone.baseline),
                                        zone.layout.Get(), b, D2D1_DRAW_TEXT_OPTIONS_NONE, &kLines[2]);
            }
        }
        if (columns) DrawColumns(ui, others, Box{IslandSpacing::kEdge, top + dateCap + gap + timeCap + zoneGap, kIslandWidth - IslandSpacing::kEdge, top + dateCap + gap + timeCap + zoneGap + kColumns});
    }

   private:
    static constexpr char kLines[3] = {};   // the date, the time and the zone, to tell them apart (TextCache::DrawLayout)
    struct There { std::wstring city, time, day, offset; };   // offset: "+14h", empty when it is the same time
    static std::vector<There> Elsewhere(const Settings& settings, const SYSTEMTIME& local) {
        std::vector<There> out;
        for (const ZoneChoice& zone : settings.zones) {
            SYSTEMTIME there = {};
            if (!TimeInZone(zone.id, &there)) continue;
            const auto minutes = [](SYSTEMTIME t) {
                FILETIME f{};
                t.wSecond = t.wMilliseconds = 0;
                SystemTimeToFileTime(&t, &f);
                return (static_cast<int64_t>(f.dwHighDateTime) << 32 | f.dwLowDateTime) / 600000000LL;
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
    void DrawColumns(IslandUI::Ui& ui, const std::vector<There>& others, const Box& area) {
        constexpr float kGap = 10.0f, kTime = 13.0f, kSmall = 11.5f;
        for (size_t i = 0; i < others.size(); ++i) {
            const There& at = others[i];
            const Box cell = Cell(area, static_cast<int>(others.size()), 1, static_cast<int>(i), kGap);
            IslandUI::Text(ui, at.city, kSmall, DWRITE_FONT_WEIGHT_MEDIUM, cell.Top(16.0f), SystemColor::kSecondaryLabel, DWRITE_TEXT_ALIGNMENT_CENTER);
            // The time and, quieter, how far off it is, as one in the middle.
            const float time = IslandUI::WidthOf(ui, at.time, kTime, DWRITE_FONT_WEIGHT_SEMI_BOLD, true), off = IslandUI::WidthOf(ui, at.offset, kSmall, DWRITE_FONT_WEIGHT_MEDIUM);
            const float left = cell.Centre().x - 0.5f * (time + (off > 0.0f ? 5.0f + off : 0.0f));
            const Box line = cell.Bottom(17.0f);
            IslandUI::Text(ui, at.time, kTime, DWRITE_FONT_WEIGHT_SEMI_BOLD, Box{left, line.top, left + time + 1.0f, line.bottom}, IslandUI::White(0.85f), DWRITE_TEXT_ALIGNMENT_LEADING,
                           DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
            const float y = line.Centre().y + IslandUI::BaselineFromMiddle(ui, kTime, DWRITE_FONT_WEIGHT_SEMI_BOLD) - IslandUI::BaselineFromMiddle(ui, kSmall, DWRITE_FONT_WEIGHT_MEDIUM);
            IslandUI::Text(ui, at.offset, kSmall, DWRITE_FONT_WEIGHT_MEDIUM, Box{left + time + 5.0f, y - 8.0f, left + time + 6.0f + off, y + 8.0f}, SystemColor::kSecondaryLabel);
        }
    }

};

}  // namespace Clock
