// System view
//
// All of it at once: a name, how busy it is, a line about it and a bar for each. Or one of them, with a large figure and a
// graph of the last minute. A bar grows into its graph as it opens, and from one to the next the graph bends and the figure counts.
// A battery changes too slowly for a graph: its bar only gets larger.
namespace System {

constexpr float kChangeSec = FigureUI::Change::kSec;   // from one to another

class View {
   public:
    explicit View(RenderCore& core) : core_(core) {}
    RenderCore& core_;
    void Draw(const Readings& st, D2D1_RECT_F rect, const Settings& settings, double now) {
        if (rect.right - rect.left <= 1.0f || rect.bottom - rect.top <= 1.0f) return;
        Want(now);
        const RenderCore::CardSpace card(core_.target_.Get(), rect);
        IslandUI::Ui& ui = core_.IslandUiFor(settings, 1.0f);

        const std::array<Stat, kStats> stats = Describe(st);
        const int count = StatCount(st);
        // The first numbers fade in over the dashes that were there, while the bars grow.
        const float known = loaded_.Ramp(st.valid ? 1.0f : 0.0f, 0.5f);
        const std::array<Stat, kStats> before = known < 1.0f && st.valid ? Describe({.battery = st.battery}) : stats;
        const bool here = seen_.Here();
        Choose(shown > count ? 0 : shown.Value(), here, now);
        const float open = Clamp(open_.To(tab_ > 0 ? 1.0f : 0.0f, 0.42f, 1.0f, 0.0005f), 0.0f, 1.0f);
        const float mix = MixAt(now);
        if (mix < 1.0f) KeepAnimating();

        // The page with all of them. The one that is open leaves it and grows, unless nothing is to move.
        const float all = 1.0f - SmoothStep01(open * 3.5f);
        const bool grows = open > 0.0f && !ReduceMotion();
        if (all > 0.0f) IslandUI::Text(ui, L"System", 15, DWRITE_FONT_WEIGHT_SEMI_BOLD, TitleBox(count), IslandUI::White(all));
        for (int i = 0; i < count; ++i) {
            const Stat& s = stats[static_cast<size_t>(i)];
            fill_[i].To(st.valid && s.level >= 0.0f ? Clamp(s.level, 0.0f, 1.0f) : 0.0f, 0.55f);
            const Box cell = CellOf(i, count);
            const float hover = PointerMotion::Hover(hover_[kCells + i], g_store.pointer.Hovered(HitKind::Stat) == kCells + i);
            const float press = PointerMotion::Press(press_[kCells + i], g_store.pointer.Pressed(HitKind::Stat) == kCells + i);
            // Its light grows along with the one that opens, and fades on the way.
            if (const float light = hover * (1.0f - SmoothStep01(open * 2.0f)); grows && i == stat_ - 1 && light > 0.003f) {
                core_.FillRound(Between(cell.Inset(-8.0f, -3.0f), Box{14.0f, 56.0f, 366.0f, 170.0f}, open), 12.0f, IslandUI::White(Fill::kCard * light));
            }
            if (all > 0.0f && !(grows && i == stat_ - 1)) DrawCell(ui, s, before[static_cast<size_t>(i)], st.valid ? known : 1.0f, cell, fill_[i], all, hover, press);
            if (tab_ == 0) core_.AddHit(HitKind::Stat, kCells + i, cell.Inset(-8.0f, -3.0f), 0, RenderCore::Outline{cell.Inset(-8.0f, -3.0f), 12.0f});
        }
        if (open > 0.0f) {
            const RenderCore::Fade fade(core_, st.valid ? SmoothStep01(known) : 1.0f);
            DrawOne(ui, st, stats, count, open, mix, now);
        }

        // The way back, on the page of one.
        const float hoverBack = PointerMotion::Hover(hover_[kBack], g_store.pointer.Hovered(HitKind::Stat) == kBack);
        const float pressBack = PointerMotion::Press(press_[kBack], g_store.pointer.Pressed(HitKind::Stat) == kBack);
        const D2D1_POINT_2F arrow{kLeft + 4.5f, 36.0f};
        if (const float late = SmoothStep01((open - 0.4f) * 1.8f); late > 0.003f) {
            const RenderCore::Fade fade(core_, late);
            DrawBackArrow(core_, arrow, hoverBack, pressBack);
        }
        if (tab_ > 0) core_.AddHit(HitKind::Stat, kBack, D2D1::RectF(arrow.x - 16.0f, 20.0f, TitleBox(count).right, 52.0f), 0, RenderCore::Round(arrow, 13.0f));

        // The switch.
        selected_.To(static_cast<float>(tab_), Springs::kPick);
        const D2D1_RECT_F sw = FigureUI::DrawSwitch(ui, kRight, 36.0f, count + 1, selected_,
            [&](int i) { return PointerMotion::Hover(hover_[i], g_store.pointer.Hovered(HitKind::Stat) == i); },
            [&](int i, D2D1_POINT_2F at, float ink) {
                const float size = 16.0f * (1.0f - PointerMotion::kSink * PointerMotion::Press(press_[i], g_store.pointer.Pressed(HitKind::Stat) == i));
                if (i == kBattery + 1) core_.glyphs_.DrawBattery(at, size + 2.0f, static_cast<float>(st.battery) / 100.0f, st.plugged, IslandUI::White(ink));
                else core_.glyphs_.DrawIcon(kIcons[i], at, size, IslandUI::White(ink));
            });
        for (int i = 0; i <= count; ++i) {
            const Box segment = Cell(sw, count + 1, 1, i);
            core_.AddHit(HitKind::Stat, i, segment.Inset(0.0f, -4.0f), 0, RenderCore::Round(segment.Centre(), segment.W() * 0.5f - 2.0f));
        }
    }

    static constexpr float kLeft = IslandSpacing::kEdge, kRight = kIslandWidth - IslandSpacing::kEdge;
    static constexpr float kGraphTop = 112.0f, kGraphBottom = 165.0f, kHighest = kGraphBottom - kGraphTop - 5.0f;
    static constexpr float kBar = 4.0f, kLevelTop = 122.0f, kLevelBottom = 154.0f;
    static constexpr const char* kIcons[] = {FluentGlyphs::kGrid, FluentGlyphs::kProcessor, FluentGlyphs::kDesktop,
                                             FluentGlyphs::kMemory, FluentGlyphs::kHardDrive, FluentGlyphs::kGlobe};

    struct Stat {
        std::wstring name;
        D2D1_COLOR_F color;
        float level = -1.0f;         // 0..1; less than 0: there is none
        std::wstring value;          // among all of them: "34%". Empty until there is something to say
        std::wstring aside;          // beside it: "4.2 GHz"
        std::wstring large, unit, note;   // the same on a page of its own: "42", "Mbps", "Peak 96 Mbps"
        std::wstring above;          // over the note, quieter
        std::wstring state;          // the battery: which of the two its symbol goes beside
    };

    // "1.9 / 8 GB", "15.3 / 32 GB".
    static std::wstring UsedOf(double used, double total) { return std::format(L"{:.1f} / {:.0f} GB", used, total); }
    static std::array<Stat, kStats> Describe(const Readings& st) {
        std::array<Stat, kStats> out = {{{L"Processor", SystemColor::kBlue, st.cpu / 100.0f}, {L"Graphics", SystemColor::kPurple, st.gpu / 100.0f},
                                         {L"Memory", SystemColor::kYellow, st.mem / 100.0f}, {L"Disk", SystemColor::kOrange, st.disk / 100.0f},
                                         {L"Network", SystemColor::kCyan, st.net / 100.0f},
                                         {L"Battery", SystemColor::kGreen, static_cast<float>(st.battery) / 100.0f}}};
        if (!st.valid) return out;
        for (Stat& s : out) {
            s.value = s.large = s.level >= 0.0f ? std::format(L"{:.0f}%", s.level * 100.0f) : L"–";
        }
        const bool six = StatCount(st) == kStats;

        Stat& cpu = out[kCpu];
        if (!st.cpuName.empty()) cpu.name = st.cpuName;
        if (st.cpuGhz > 0.05f) cpu.aside = cpu.note = std::format(L"{:.1f} GHz", st.cpuGhz);

        Stat& gpu = out[kGpu];
        if (st.gpu < 0) {
            gpu.aside = gpu.note = L"No GPU";
        } else {
            if (!st.gpuName.empty()) gpu.name = st.gpuName;
            const bool memory = st.vramUsedGB >= 0 && st.vramTotalGB > 0;
            if (memory) gpu.note = UsedOf(st.vramUsedGB, st.vramTotalGB);
            if (st.gpuTempC > 0) {
                const std::wstring warm = std::format(L"{:.0f}°C", st.gpuTempC);
                gpu.note += (memory ? L" · " : L"") + warm;
                if (six) gpu.aside = warm;
            }
            if (gpu.aside.empty()) gpu.aside = gpu.note;
        }

        if (st.memTotalGB > 0) {
            out[kMem].aside = std::format(L"{:.1f} GB", st.memUsedGB);
            out[kMem].note = UsedOf(st.memUsedGB, st.memTotalGB);
        }
        Stat& disk = out[kDisk];
        disk.note = std::format(L"Read {} · Write {} MB/s", FormatMegabytes(st.diskReadBps), FormatMegabytes(st.diskWriteBps));
        float fastest = 0.0f;
        for (const Past& p : st.past) fastest = std::max(fastest, p.diskRate);
        disk.above = std::format(L"Peak {} MB/s", FormatMegabytes(fastest));
        if (st.diskTempC > -1000) {
            disk.aside = std::format(L"{}°C", st.diskTempC);
            disk.above += L" · " + disk.aside;
        }

        Stat& net = out[kNet];
        net.aside = FormatBitRate(st.netDownBps);
        const size_t space = net.aside.find(L' ');
        net.large = net.aside.substr(0, space), net.unit = net.aside.substr(space + 1);
        if (const double most = Busiest(st); most > 0.0) net.note = L"Peak " + FormatBitRate(most);

        Stat& battery = out[kBattery];
        battery.color = Glyphs::BatteryColor(st.battery, st.plugged, st.saver, SystemColor::kGreen);
        battery.state = st.charging ? L"Charging" : st.plugged ? (st.battery >= 100 ? L"Charged" : L"Plugged in") : st.saver ? L"Low power mode" : L"On battery";
        if (const int minutes = st.batterySecondsLeft / 60; minutes > 0 && !st.plugged) {
            battery.aside = minutes < 60 ? std::format(L"{}m", minutes) : minutes % 60 == 0 ? std::format(L"{}h", minutes / 60) : std::format(L"{}h {}m", minutes / 60, minutes % 60);
            battery.note = battery.aside + L" left";
            battery.above = battery.state;
        } else {
            battery.note = battery.state;
            if (st.plugged) battery.aside = battery.state;
        }
        return out;
    }

   private:
    static double Busiest(const Readings& st) {
        double most = 0.0;
        for (const Past& p : st.past) most = std::max(most, static_cast<double>(p.level[kNet]));
        return most;
    }

    // Where one of them is among the others. With a battery there are six, all alike; without, the first two are wider.
    static Box CellOf(int i, int count) {
        const bool six = count == kStats;
        const Box row = Box{kLeft, i < (six ? 3 : 2) ? 62.0f : 115.0f, kRight, i < (six ? 3 : 2) ? 110.0f : 163.0f};
        return six ? Cell(row, 3, 1, i % 3, 18.0f) : i < 2 ? Cell(row, 2, 1, i, 18.0f) : Cell(row, 3, 1, i - 2, 18.0f);
    }
    static Box TitleBox(int count) { return {kLeft, 26.0f, kRight - FigureUI::SwitchSegment(count + 1) * static_cast<float>(count + 1) - 10.0f, 46.0f}; }
    // Its lines and bar, from the top of the cell.
    static constexpr float kNameAt = 8.0f, kValueAt = 28.0f, kBarAt = 42.0f;

    // How far a bar is filled. An open graph turns gray from there on.
    static float BarEnd(float width, float level) { return level > 0.004f ? std::max(kBar, width * level) : 0.0f; }
    void Bar(const Box& bar, const D2D1_COLOR_F& color, float level, float alpha, float hover = 0.0f) {
        core_.FillRound(bar, bar.H() * 0.5f, IslandUI::White((Fill::kButton + Fill::kHover * hover) * alpha));
        if (level > 0.004f) core_.FillRound(bar.Left(BarEnd(bar.W(), level)), bar.H() * 0.5f, SystemColor::A(color, alpha));
    }
    // The same, but its fill stays a rounded box at a low charge, cut off by the end of the bar.
    void Level(const Box& bar, const D2D1_COLOR_F& color, float level, float alpha) {
        const float round = std::min(bar.H() * 0.5f, 10.0f);
        core_.FillRound(bar, round, IslandUI::White(Fill::kButton * alpha));
        if (level > 0.004f) core_.FillRound(bar.Left(std::max(2.0f * std::min(round, 5.0f), bar.W() * level)), std::min(round, std::max(5.0f, bar.W() * level * 0.5f)), SystemColor::A(color, alpha));
    }
    // The line beside the value ends at the right of the cell. How large it is, so that it fits, and the room it has.
    struct AsideSize { float px, room; };
    static AsideSize AsideOf(IslandUI::Ui& ui, const Stat& s, const Box& cell) {
        const float room = cell.W() - IslandUI::WidthOf(ui, s.value, 20, DWRITE_FONT_WEIGHT_SEMI_BOLD, true) - 4.0f;
        return {IslandUI::WidthOf(ui, s.aside, 11, DWRITE_FONT_WEIGHT_NORMAL, true) > room ? 10.0f : 11.0f, room};
    }
    void DrawAside(IslandUI::Ui& ui, const Stat& s, const Box& cell, float alpha) {
        if (s.aside.empty() || alpha <= 0.003f) return;
        const AsideSize size = AsideOf(ui, s, cell);
        const float y = cell.top + kValueAt + IslandUI::BaselineFromMiddle(ui, 20, DWRITE_FONT_WEIGHT_SEMI_BOLD) -
                        IslandUI::BaselineFromMiddle(ui, size.px, DWRITE_FONT_WEIGHT_NORMAL);
        IslandUI::Text(ui, s.aside, size.px, DWRITE_FONT_WEIGHT_NORMAL, D2D1::RectF(cell.right - size.room, y - 8.0f, cell.right, y + 8.0f),
                       SystemColor::A(SystemColor::kSecondaryLabel, alpha), DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
    }
    // `was`: what it said before the first numbers, which give way to them as `known` goes to 1.
    void DrawCell(IslandUI::Ui& ui, const Stat& s, const Stat& was, float known, const Box& cell, float level, float alpha, float hover, float press) {
        const float light = hover * (1.0f - 0.4f * press);
        if (light > 0.003f) core_.FillRound(cell.Inset(-8.0f, -3.0f), 12.0f, IslandUI::White(Fill::kCard * light * alpha));
        const auto name = [&](const Stat& of, float seen) {
            if (seen > 0.003f) IslandUI::Text(ui, of.name, 11.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, Around({cell.Centre().x, cell.top + kNameAt}, cell.W() * 0.5f, 8.0f), SystemColor::A(s.color, seen));
        };
        const auto value = [&](const Stat& of, float seen) {
            if (seen > 0.003f) IslandUI::Text(ui, of.value, 20, DWRITE_FONT_WEIGHT_SEMI_BOLD, Around({cell.Centre().x, cell.top + kValueAt}, cell.W() * 0.5f, 14.0f), IslandUI::White(seen),
                                              DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
        };
        const float goes = alpha * (1.0f - SmoothStep01(known * 2.0f)), comes = alpha * SmoothStep01(known * 1.6f - 0.6f);
        if (s.name == was.name) name(s, alpha);
        else name(was, goes), name(s, comes);
        if (s.value == was.value) value(s, alpha);
        else value(was, goes), value(s, comes);
        DrawAside(ui, s, cell, comes);
        Bar({cell.left, cell.top + kBarAt, cell.right, cell.top + kBarAt + kBar}, s.color, level, alpha, hover);
    }

    // What was picked changed. From all of them one grows, and from one to another they change places.
    void Choose(int tab, bool here, double now) {
        if (tab == tab_) return;
        if (tab > 0 && stat_ != tab) {
            if (here && open_ > 0.05f) {
                turn_.Turn(stat_, tab, MixAt(now));
                frame_ = MixAt(now) < 1.0f ? drawnFor_ : 0.0f;   // at rest there is no speed to keep
                graphBefore_ = graphLast_, cellBefore_ = cellLast_, fillBefore_ = levelLast_;
                swapAt_ = now, figureFrom_ = figure_, unitTurns_ = true, graphFrom_ = graph_, cellFrom_ = cell_, fillFrom_ = level_;
            } else swapAt_ = -10.0;
            stat_ = tab;
        }
        tab_ = tab;
    }
    float MixAt(double now) const { return Clamp(MotionSince(swapAt_, now) / kChangeSec, 0.0f, 1.0f); }

   public:
    // The last minute, ending two readings ago: the curve up to a point also depends on the two that follow, and must not
    // change once it shows. Until there is a minute of it, what there is takes the whole width.
    FigureUI::GraphShape GraphOf(const Readings& st, int stat, double now) {
        FigureUI::GraphShape out;
        const double end = now - 2.3, span = st.past.empty() ? 4.0 : std::clamp(end - st.past.front().at, 4.0, kMinute);
        if (stat == kNet) netTop_.To(static_cast<float>(std::max(Busiest(st), 125000.0)), 0.6f, 1.0f, 100.0f);
        const auto high = [&](float level) { return 1.0f + (kHighest - 1.0f) * Clamp(stat == kNet ? level / std::max<float>(netTop_, 1.0f) : level / 100.0f, 0.0f, 1.0f); };
        std::vector<D2D1_POINT_2F> line;
        for (const Past& p : st.past) line.push_back({1.0f - static_cast<float>((end - p.at) / span), high(p.level[static_cast<size_t>(stat)])});
        if (line.empty()) return out;
        out.alpha = 1.0f, out.areaAlpha = 0.28f;
        const double steps = (end - span) / span * FigureUI::GraphShape::kSteps;
        if (span >= kMinute) out.shift = static_cast<float>(steps - std::floor(steps));
        out.line = out.area = FigureUI::CurveThrough(line, 1.0f, out.shift);
        if (!ReduceMotion()) {
            if (span < 0.5 * kMinute) KeepAnimatingGently();
            else DrawAgainAt(now + 1.0 / 30.0);
        }
        return out;
    }

    FigureUI::UnitPlace unitAt_;
    FigureUI::Decimals decimals_;
    std::wstring figure_, figureFrom_;  // as it was drawn last, and when it changed

   private:
    // One of them opening from its place among the others, or taking over from another. All of it from 0 to 1.
    struct Opening {
        Opening(float open, float mix, const FigureUI::Handover& turn, const Stat& stat, const Stat* before) : s(stat), old(before), still(ReduceMotion()), mix(mix) {
            moved = FigureUI::Change::MovedAt(mix);
            leaving = turn.Leaving(mix);
            arriving = old ? turn.Arriving(mix) : 1.0f;
            grown = still ? 1.0f : open;
            seen = still ? open : 1.0f;
            late = SmoothStep01((open - 0.5f) * 2.0f);
            early = still ? 0.0f : 1.0f - SmoothStep01(open * 3.0f);
        }
        const Stat& s;
        const Stat* old;         // the one it takes over from, if any
        bool still;
        float mix, moved;        // how far it has taken over
        float leaving, arriving;   // the old text and the new
        float grown, seen;       // it grows, or only fades in
        float late, early;       // what is only on the open one, and what is only among the others
        Box cell;                // where it comes from and goes back to
        float fill = 0.0f;       // of the bar there
    };
    static float Between(float a, float b, float t) { return a + (b - a) * t; }
    static Box Between(const Box& a, const Box& b, float t) {
        return {Between(a.left, b.left, t), Between(a.top, b.top, t), Between(a.right, b.right, t), Between(a.bottom, b.bottom, t)};
    }
    // Text of a size of its own, drawn smaller about the left end of its middle line.
    template <class Draw>
    void At(D2D1_POINT_2F spot, float scale, const Draw& draw) {
        const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(scale, scale) * D2D1::Matrix3x2F::Translation(spot.x, spot.y));
        draw();
    }

    void DrawOne(IslandUI::Ui& ui, const Readings& st, const std::array<Stat, kStats>& stats, int count, float open, float mix, double now) {
        Opening o(open, mix, turn_, stats[static_cast<size_t>(stat_ - 1)], mix < 1.0f ? &stats[static_cast<size_t>(turn_.before - 1)] : nullptr);
        o.cell = CellOf(stat_ - 1, count);
        o.fill = fill_[stat_ - 1];
        if (o.old) {
            const float onward = 1.0f + FigureUI::Change::Onward(mix, frame_);
            o.cell = Between(Between(cellBefore_, cellFrom_, onward), o.cell, o.moved);
            o.fill = Between(Between(fillBefore_, fillFrom_, onward), o.fill, o.moved);
        }
        cellLast_ = std::exchange(cell_, o.cell), levelLast_ = std::exchange(level_, o.fill), drawnFor_ = g_frame.dt;
        DrawName(ui, o, TitleBox(count).W() - kBackIndent);
        const float unitEnd = DrawFigure(ui, o);
        if (o.old) DrawNote(ui, o, *o.old, st.plugged, unitEnd, o.leaving);
        DrawNote(ui, o, o.s, st.plugged, unitEnd, o.arriving);
        DrawOpenGraph(ui, st, o, count, now);
    }

    // The font has a cut of its own for small text, with wider gaps, so scaling alone would jump as it lands. Both cuts are
    // drawn to one width on the way, and the one gives way to the other.
    void DrawName(IslandUI::Ui& ui, const Opening& o, float room) {
        constexpr float kSmallPx = 11.5f, kLargePx = 15.0f;
        const float px = Between(kSmallPx, kLargePx, o.grown);
        const D2D1_POINT_2F spot{Between(o.cell.left, kLeft + kBackIndent, o.grown), Between(o.cell.top + kNameAt, 36.0f, o.grown)};
        const auto name = [&](const Stat& of, float alpha) {
            const auto widthAt = [&](float size, float most) { return std::max(1.0f, std::min(most, IslandUI::WidthOf(ui, of.name, size, DWRITE_FONT_WEIGHT_SEMI_BOLD))); };
            const float small = widthAt(kSmallPx, o.cell.W()), large = widthAt(kLargePx, room), width = Between(small, large, o.grown);
            const auto cut = [&](float size, float own, float most, float strength) {
                if (strength <= 0.003f) return;
                const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(width / own, px / size) * D2D1::Matrix3x2F::Translation(spot.x, spot.y));
                IslandUI::Text(ui, of.name, size, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(0.0f, -10.0f, most, 10.0f),
                               SystemColor::A(IslandUI::Mix(of.color, IslandUI::White(1.0f), SmoothStep01(o.grown)), alpha * strength * o.seen));
            };
            cut(kSmallPx, small, o.cell.W(), std::min(1.0f, 2.0f * (1.0f - o.grown)));
            cut(kLargePx, large, room, std::min(1.0f, 2.0f * o.grown));
        };
        if (o.old) name(*o.old, o.leaving);
        name(o.s, o.arriving);
    }

    // The figure, and what goes with it: the sign and the unit. Returns where that ends.
    float DrawFigure(IslandUI::Ui& ui, const Opening& o) {
        const std::wstring& goal = o.s.large;
        const auto signOf = [](const std::wstring& text) { return text.substr(FigureUI::NumberEnd(text)); };
        const auto width = [&](const std::wstring& text) { return IslandUI::WidthOf(ui, text, kFigurePx, DWRITE_FONT_WEIGHT_SEMI_BOLD, true); };
        const std::wstring last = goal.substr(0, FigureUI::NumberEnd(goal)), sign = signOf(goal);
        const bool longer = o.old && width(last) > width(figureFrom_.substr(0, FigureUI::NumberEnd(figureFrom_))) + 1.0f;
        const auto movedAt = [&](float mix) { return FigureUI::Change::MovedAt(FigureUI::WaitsForUnit(mix, longer, kChangeSec)); };
        std::wstring counted;   // the figure on its way, if it counts
        if (o.old && !o.still) counted = FigureUI::Counted(figureFrom_, goal, movedAt(o.mix));
        else if (!o.old && o.grown < 1.0f && o.s.value != goal) counted = FigureUI::Counted(o.s.value, goal, o.grown);
        // Decimals that only one of the two has come and go on their own.
        const std::wstring wholeFrom = FigureUI::Decimals::Whole(figureFrom_), wholeTo = FigureUI::Decimals::Whole(goal);
        const bool wider = o.old && width(wholeTo) > width(wholeFrom) + 1.0f;
        const auto wholeAt = [&](float sec) { return FigureUI::Counted(wholeFrom, wholeTo, FigureUI::Change::MovedAt(FigureUI::WaitsForUnit(o.mix + sec / kChangeSec, wider, kChangeSec))); };
        if (unitTurns_ && o.old) decimals_.Changes();
        const bool apart = decimals_.Step(figureFrom_, goal, o.old && !counted.empty(), width, wholeAt);
        if (apart) counted = wholeAt(0.0f);
        const std::wstring digits = counted.empty() ? last : counted;
        figure_ = digits + (apart ? decimals_.Now() : L"") + sign;

        const float length = width(digits);
        if (std::exchange(unitTurns_, false) && o.old) unitAt_.Changes(sign == signOf(o.old->large) && o.s.unit == o.old->unit);
        if (o.still) unitAt_.Put(width(last));
        else if (apart) unitAt_.Step(width(last), [&](float sec) { return decimals_.LengthAt(sec, width(wholeAt(sec)), width); });
        else if (o.old || unitAt_.Comes() < 1.0f) unitAt_.Step(width(last), [&](float sec) { return counted.empty() ? length : width(FigureUI::Counted(figureFrom_, goal, movedAt(o.mix + sec / kChangeSec))); });
        else unitAt_.Put(length);

        const float unitY = IslandUI::BaselineFromMiddle(ui, kFigurePx, DWRITE_FONT_WEIGHT_SEMI_BOLD) - IslandUI::BaselineFromMiddle(ui, kFigureUnitPx, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        const auto large = [&](const std::wstring& text, float x, float alpha) {
            if (alpha <= 0.003f) return;
            IslandUI::Text(ui, text, kFigurePx, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(x, -37.0f, x + 340.0f, 37.0f), IslandUI::White(alpha * o.seen),
                           DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
        };
        const auto unit = [&](const std::wstring& text, float at, float alpha) {
            if (text.empty()) return 0.0f;
            if (alpha > 0.003f) {
                IslandUI::Text(ui, text, kFigureUnitPx, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(at + 4.0f, unitY - 20.0f, at + 204.0f, unitY + 20.0f),
                               IslandUI::White(alpha * o.seen));
            }
            return 4.0f + IslandUI::WidthOf(ui, text, kFigureUnitPx, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        };
        const float at = unitAt_.At(), comes = o.still ? o.arriving : unitAt_.Comes(), goes = o.still ? o.leaving : unitAt_.Goes();
        float end = 0.0f;
        At({Between(o.cell.left, kLeft - 2.0f, o.grown), Between(o.cell.top + kValueAt, 79.0f, o.grown)}, Between(20.0f / kFigurePx, 1.0f, o.grown), [&] {
            const bool swaps = o.old && counted.empty();
            if (swaps) large(o.old->large, 0.0f, o.leaving);
            large(digits, 0.0f, swaps ? o.arriving : 1.0f);
            if (apart) {
                large(decimals_.Before(), decimals_.Place().Before(), decimals_.Place().Goes());
                large(decimals_.Now(), decimals_.Place().At(), decimals_.Place().Comes());
            }
            if (o.old) {
                large(signOf(o.old->large), unitAt_.Before(), goes);
                unit(o.old->unit, unitAt_.Before(), goes);
            }
            // Among the others it can have another sign than here.
            const std::wstring small = signOf(o.s.value);
            if (small != sign) large(small, at, o.early);
            large(sign, at, comes * (small == sign ? 1.0f : o.late));
            end = at + (sign.empty() ? 0.0f : width(sign)) + unit(o.s.unit, at, comes * o.late);
        });
        return end;
    }

    // At the right, on the line of the figure and above it. It comes from beside the small value and grows on the way. What
    // it says there and here can differ; then the one fades into the other as both move.
    void DrawNote(IslandUI::Ui& ui, const Opening& o, const Stat& of, bool plugged, float unitEnd, float alpha) {
        constexpr float kPx = 13.0f;
        if (alpha <= 0.003f) return;
        const AsideSize small = AsideOf(ui, of, o.cell);
        const float px = Between(small.px, kPx, o.grown), right = Between(o.cell.right, kRight, o.grown);
        const float base = Between(o.cell.top + kValueAt + IslandUI::BaselineFromMiddle(ui, 20, DWRITE_FONT_WEIGHT_SEMI_BOLD),
                                   79.0f + IslandUI::BaselineFromMiddle(ui, kFigurePx, DWRITE_FONT_WEIGHT_SEMI_BOLD), o.grown);
        // The same words are drawn to one width, so that the light cut turns into the bold one in place.
        const bool same = of.aside == of.note;
        const float light = std::max(1.0f, IslandUI::WidthOf(ui, of.aside, small.px, DWRITE_FONT_WEIGHT_NORMAL, true));
        const float bold = std::max(1.0f, IslandUI::WidthOf(ui, of.note, kPx, DWRITE_FONT_WEIGHT_SEMI_BOLD, true)), width = Between(light, bold, o.grown);
        const auto placed = [&](float own, float size) {
            return D2D1::Matrix3x2F::Scale(same ? width / own : px / size, px / size) * D2D1::Matrix3x2F::Translation(right, base);
        };
        const float comes = o.still ? o.late : SmoothStep01((o.grown - 0.15f) / 0.55f), goes = o.still ? 0.0f : 1.0f - comes;
        if (goes > 0.003f && !of.aside.empty()) {
            const Transformed there(core_.target_.Get(), placed(light, small.px));
            const float y = -IslandUI::BaselineFromMiddle(ui, small.px, DWRITE_FONT_WEIGHT_NORMAL);
            IslandUI::Text(ui, of.aside, small.px, DWRITE_FONT_WEIGHT_NORMAL, Box{-std::max(small.room, light + 1.0f), y - 8.0f, 0.0f, y + 8.0f},
                           SystemColor::A(SystemColor::kSecondaryLabel, alpha * goes), DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
        }
        alpha *= comes;
        if (alpha <= 0.003f) return;
        const Transformed here(core_.target_.Get(), placed(bold, kPx));
        const float y = -IslandUI::BaselineFromMiddle(ui, kPx, DWRITE_FONT_WEIGHT_SEMI_BOLD);
        const float room = Between(same ? bold + 1.0f : small.room * kPx / px, kRight - kLeft - unitEnd - 10.0f, o.grown);
        const Box line{-room, y - 9.0f, 0.0f, y + 9.0f};
        IslandUI::Text(ui, of.note, kPx, DWRITE_FONT_WEIGHT_SEMI_BOLD, line, IslandUI::White(alpha),
                       DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
        const float late = alpha * o.late;   // there is nothing like it among the others
        IslandUI::Text(ui, of.above, 12, DWRITE_FONT_WEIGHT_MEDIUM, line.Moved(0.0f, -18.0f), SystemColor::A(SystemColor::kSecondaryLabel, late),
                       DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
        if (of.state.empty()) return;
        const bool above = of.state == of.above;
        const float length = above ? IslandUI::WidthOf(ui, of.state, 12, DWRITE_FONT_WEIGHT_MEDIUM, true) : IslandUI::WidthOf(ui, of.state, 13, DWRITE_FONT_WEIGHT_SEMI_BOLD, true);
        core_.glyphs_.DrawBattery({-length - 14.0f, line.Centre().y - (above ? 18.0f : 0.0f)}, 19.0f, of.level, plugged, SystemColor::A(of.color, late));
    }

    // The graph, between two lines. It starts out as the bar. The battery has a large bar instead.
    void DrawOpenGraph(IslandUI::Ui& ui, const Readings& st, const Opening& o, int count, double now) {
        const auto isLevel = [](const Stat& of) { return !of.state.empty(); };
        const float level = isLevel(o.s) ? o.arriving : o.old && isLevel(*o.old) ? o.leaving : 0.0f;
        for (const float y : {kGraphTop - 1.0f, kGraphBottom}) {
            if (ID2D1SolidColorBrush* b = core_.AcquireBrush(IslandUI::White(Fill::kLine * o.late * (1.0f - level)))) {
                core_.target_->FillRectangle(D2D1::RectF(kLeft, y - 0.35f, kRight, y + 0.35f), b);
            }
        }
        if (level > 0.0f) {
            const Box cell = CellOf(kBattery, count), from{cell.left, cell.top + kBarAt, cell.right, cell.top + kBarAt + kBar};
            Level(Between(from, Box{kLeft, kLevelTop, kRight, kLevelBottom}, o.old ? 1.0f : o.grown), (isLevel(o.s) ? o.s : *o.old).color, fill_[kBattery], level * o.seen);
        }

        graphLast_ = graph_;
        graph_ = isLevel(o.s) ? FigureUI::GraphShape{} : GraphOf(st, stat_ - 1, now);
        graph_.colors.fill(o.s.color);
        if (o.old) graph_ = FigureUI::Between(FigureUI::Further(graphFrom_, graphBefore_, FigureUI::Change::Onward(o.mix, frame_)), graph_, o.moved, SmoothStep01(o.mix * 1.6f), o.still);
        const Box small{o.cell.left, o.cell.top + kBarAt, o.cell.right, o.cell.top + kBarAt + kBar};
        const Box band = Between(small, Box{kLeft, kGraphTop, kRight, kGraphBottom}, o.grown);
        FigureUI::GraphShape shape = graph_;
        if (o.grown < 1.0f && !isLevel(o.s)) {
            // Small it lies flat along the middle of the bar, which takes its place there: the line fades as one, from end to end.
            const float line = SmoothStep01(o.grown * 4.0f);
            for (size_t i = 0; i < shape.line.size(); ++i) {
                shape.line[i] = Between(kBar * 0.5f, shape.line[i], o.grown);
                shape.area[i] = Between(kBar * 0.5f, shape.area[i], o.grown);
            }
            shape.areaAlpha *= o.grown;
            shape.alpha *= line;
            Bar({band.left, band.bottom - kBar, band.right, band.bottom}, o.s.color, o.fill, 1.0f - line);
        }
        shape.alpha *= o.seen;
        if (o.grown >= 1.0f || isLevel(o.s)) return FigureUI::DrawGraph(ui, shape, band);
        // On its way it turns gray past the level, like the bar that it becomes.
        const float gray = 1.0f - SmoothStep01((o.grown - 0.12f) / 0.88f), out = 4.0f, end = band.left + BarEnd(band.W(), o.fill);
        FigureUI::GraphShape past = shape;
        for (D2D1_COLOR_F& color : past.colors) color = IslandUI::Mix(color, IslandUI::White(Fill::kButton), gray);
        const auto part = [&](const FigureUI::GraphShape& of, float from, float to) {
            core_.target_->PushAxisAlignedClip(D2D1::RectF(from, band.top - kGraphBottom, to, band.bottom + out), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            FigureUI::DrawGraph(ui, of, band);
            core_.target_->PopAxisAlignedClip();
        };
        part(shape, band.left - out, end);
        part(past, end, band.right + out);
    }

    Presence seen_;
    int tab_ = 0;                       // what is on: 0 all of them
    int stat_ = 1;                      // the one that is open or was last
    FigureUI::Handover turn_;           // from the one it took over from
    double swapAt_ = -10.0;
    float drawnFor_ = 0.0f, frame_ = 0.0f;     // how long the last frame was, and what it was when another one was picked on the way
    Box cell_{}, cellFrom_{};           // where the open one grew from, as it was drawn last and when another one was picked
    float level_ = 0.0f, fillFrom_ = 0.0f;   // of the bar there
    Animated open_, selected_, netTop_, loaded_;
    bool unitTurns_ = false;   // another one was picked, with a figure and unit of its own
    Animated hover_[kBack + 1], press_[kBack + 1];
    Animated fill_[kStats];             // carried on from where they were, so the bars slide to their new places as the tab opens
    // The same one frame earlier: how fast they were going.
    Box cellLast_{}, cellBefore_{};
    float levelLast_ = 0.0f, fillBefore_ = 0.0f;
    FigureUI::GraphShape graphLast_, graphBefore_;
    FigureUI::GraphShape graph_, graphFrom_;
};

}  // namespace System
