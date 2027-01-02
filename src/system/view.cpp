// System view
//
// All of it at once, with a bar for each, or one of them, with a large figure and a graph of the last minute. A bar
// unfolds into its graph as it opens. A battery changes too slowly for a graph: its bar only gets larger.
namespace System {


class View {
   public:
	explicit View(RenderCore& core) : core_(core), heading_(core, HitKind::Stat) {}
	RenderCore& core_;
	void Draw(const Readings& st, D2D1_RECT_F rect, const Settings& settings, double now) {
		if (rect.right - rect.left <= 1.0f || rect.bottom - rect.top <= 1.0f) return;
		Want(now);
		const RenderCore::CardSpace card(core_.target_.Get(), rect);
		IslandUI::Ui& ui = core_.IslandUiFor(settings, 1.0f);

		const std::vector<int> shows = PagesShown(settings.systemPages, StatsThere(st)), views = ViewsOf(shows);
		const bool here = seen_.Here();
		Arrange(shows, here, now);
		std::array<Stat, kStats> stats = Describe(st, layout_);
		if (st.battery >= 0) {
			if (battery_.state != stats[kBattery].state) {
				batteryFrom_ = battery_;
				pluggedFrom_ = plugged_;
			}
			battery_ = stats[kBattery];
			plugged_ = st.plugged;
		} else stats[kBattery] = battery_;   // it leaves with its last numbers
		NameDisk(st, stats[kDisk], here);
		// The names come first. The bars breathe until the first numbers fade in, and then they grow.
		named_.Ramp(st.named ? 1.0f : 0.0f, Fades::kIn.sec);
		const float known = loaded_.Ramp(st.valid ? 1.0f : 0.0f, Fades::kLight.sec);
		const std::array<Stat, kStats> before = known < 1.0f && st.valid ? Describe({.named = true, .battery = st.battery, .cpuName = st.cpuName, .gpuName = st.gpuName}, layout_) : stats;
		breath_ = known >= 1.0f || ReduceMotion() ? 0.0f : Breath(now) * (1.0f - known);
		Choose(ShownView(views), here, now);
		if (tab_ != kBattery + 1 || !here) batteryStatus_ = {};
		const float open = std::clamp(open_.To(tab_ > 0 ? 1.0f : 0.0f, Springs::kOpen, 0.0005f), 0.0f, 1.0f);
		const float mix = MixAt(now);
		if (mix < 1.0f) KeepAnimating();
		// Closing, the open one keeps it as it was.
		if (const float back = views.size() > 1 ? 1.0f : 0.0f; open <= 0.0f || !here) back_ = back;
		else if (tab_ > 0) back_.Travel(back, Springs::kChange);

		// The name of a stat's page, and what opens the others. The arrows go from one to the next. All of them have no heading.
		const bool others = views.size() > 1;
		const auto stat = static_cast<size_t>(stat_ - 1);
		heading_.Step(others && tab_ > 0, tab_ > 0 && shows.size() > 1 && !g_store.tabs.choosing);
		const float way = ReduceMotion() ? (tab_ > 0 ? 1.0f : 0.0f) : open, left = kLeft + kBackIndent * back_ * way;
		const float room = PageHeading::Room(kLeft + kBackIndent * back_, shows.size() > 1 ? PageHeading::kArrowsLeft : kRight + 8.0f);
		heading_.DrawChoice(left, std::min(room, IslandUI::WidthOf(ui, stats[stat].name, 15, DWRITE_FONT_WEIGHT_SEMI_BOLD)), kHeadingY,
							ReduceMotion() ? open : SmoothStep01(open * 4.0f - 3.0f));   // the name comes from its card
		const float page = heading_.PageShown();   // under the grid

		// All of them. The one that is open leaves this page and grows.
		const float all = (1.0f - SmoothStep01(open * 3.5f)) * page;
		const bool grows = open > 0.0f && !ReduceMotion();
		const float told = st.valid ? known : 1.0f, leaving = LayoutLeaving(now), arriving = LayoutArriving(now);
		std::array<Stat, kStats> other = leaving > 0.003f ? Describe(st, layoutBefore_) : stats;
		other[kBattery] = stats[kBattery];
		// The one that grows lies over the others.
		const Box grown = Between(CardOf(PlaceOf(stat_ - 1)), Box{14.0f, 56.0f, 366.0f, 170.0f}, open);
		float grownFill = 0.0f;
		std::optional<RenderCore::CutOut> under;
		if (grows && all > 0.003f) under.emplace(core_, grown, kRound);
		for (int i = 0; i < kStats; ++i) {
			const size_t at = static_cast<size_t>(i);
			const bool stays = std::ranges::contains(layout_, i);
			if (!stays && places_[i].seen <= 0.0f) continue;
			const TextCache::Row textRow(this, i);
			const Stat& s = stats[at];
			if (stays) fill_[i].To(st.valid && s.level >= 0.0f ? std::clamp(s.level, 0.0f, 1.0f) : 0.0f, Springs::kLevel);
			// The first numbers count up with their bars.
			if (!st.valid || !here) counting_[i] = !st.valid && !ReduceMotion();
			else if (std::fabs(fill_[i] - fill_[i].goal) < 0.004f) counting_[i] = false;
			const Box cell = PlaceOf(i);
			const float hover = PointerMotion::Hover(hover_[kCells + i], g_store.pointer.Hovered(HitKind::Stat) == kCells + i);
			const float press = PointerMotion::Press(press_[kCells + i], g_store.pointer.Pressed(HitKind::Stat) == kCells + i);
			if (i == stat_ - 1) grownFill = CardFill(hover, press);
			if (all > 0.0f && !(grows && i == stat_ - 1)) {
				const auto draw = [&](const Box& where, float alpha) { DrawCell(ui, s, before[at], told, where, i, alpha, hover, press); };
				// `laid`: the cell that it is made to fit.
				const auto aside = [&](const Stat& of, const Box& laid, const Box& where, float alpha) {
					DrawAside(ui, of, where, AsideOf(ui, of, laid), alpha * Told(told));
				};
				if (ReduceMotion()) {   // the two layouts fade into each other in place
					for (const auto& [layout, of, alpha] : {std::tuple{&layoutBefore_, &std::as_const(other[at]), all * leaving}, {&layout_, &s, all * arriving}}) {
						if (alpha <= 0.003f || !std::ranges::contains(*layout, i)) continue;
						const Box where = CellOf(i, *layout);
						draw(where, alpha);
						aside(*of, where, where, alpha);
					}
				} else if (const float alpha = all * CellAlpha(i); alpha > 0.003f) {
					D2D1_MATRIX_3X2_F space;
					core_.target_->GetTransform(&space);
					const TextCache::Ahead rest({(places_[i].top.goal - cell.top) * space._22}, true);
					draw(cell, alpha);
					// The line beside the value is shorter where there is less room.
					const Box laid = GoalOf(i), was = std::ranges::contains(layoutBefore_, i) ? CellOf(i, layoutBefore_) : laid;
					const bool same = s.aside == other[at].aside && AsideOf(ui, s, laid).px == AsideOf(ui, s, was).px;
					if (!same) aside(other[at], was, cell, alpha * leaving);
					aside(s, laid, cell, same ? alpha : alpha * arriving);
				}
			}
			if (tab_ == 0 && stays && !heading_.Choosing()) core_.AddHit(HitKind::Stat, kCells + i, CardOf(cell), 0, RenderCore::Whole(CardOf(cell), kRound));
		}
		under.reset();
		// Its card grows along with it, and fades on the way.
		if (const float card = page * places_[stat_ - 1].seen * (1.0f - SmoothStep01(open * 2.0f)); grows && card > 0.003f) core_.FillRound(grown, kRound, IslandUI::White(grownFill * card));
		if (open > 0.0f) {
			const RenderCore::Fade fade(core_, std::min<float>(places_[stat_ - 1].seen, 1.0f));
			DrawOne(ui, st, stats, room, page, open, mix, st.valid ? SmoothStep01(known) : 1.0f, now);
		}

		// With only one of them, there is nothing to go back to.
		if (const float late = SmoothStep01((open - 0.4f) * 1.8f); late > 0.003f) {
			const PageHeading::Touch touch = heading_.TouchOf(kBack);
			const RenderCore::Fade fade(core_, late * std::min<float>(back_, 1.0f));
			DrawBackArrow(core_, kArrow, touch.hover, touch.press);
		}
		if (tab_ > 0 && others) core_.AddHit(HitKind::Stat, kBack, Around(kArrow, 15.0f, 16.0f), 0, RenderCore::Round(kArrow, 12.0f));
		heading_.DrawArrows(kHeadingY);
		heading_.DrawGrid(ui, views, tab_, kHeadingY + 22.0f, [](int i) { return std::wstring(i ? kStatNames[i - 1].label : L"All"); }, [&](int i, D2D1_POINT_2F at, float size, float ink) {
			if (i == kBattery + 1) core_.glyphs_.DrawBattery(at, size + 2.0f, battery_.level, plugged_, IslandUI::White(ink));
			else core_.glyphs_.DrawIcon(kIcons[i], at, size, IslandUI::White(ink));
		});
	}

	static constexpr float kLeft = IslandSpacing::kEdge, kRight = kIslandWidth - IslandSpacing::kEdge;
	static constexpr float kHeadingY = 36.0f;
	static constexpr D2D1_POINT_2F kArrow{kLeft + 4.5f, kHeadingY};
	static constexpr int kPoints = 25;   // that can be pointed at along the graph, one every 2.5 seconds
	static constexpr float kGraphTop = 112.0f, kGraphBottom = 165.0f, kHighest = kGraphBottom - kGraphTop - 5.0f;
	static constexpr float kBar = FigureUI::Unfolding::kBar, kLevelTop = 122.0f, kLevelBottom = 154.0f;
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
		bool lookedUp = false;       // the name is that of the hardware
		std::wstring nameFrom;       // what it was called before, and how far its name has taken over
		float nameMix = 1.0f;
	};

	// The only drive needs no name.
	static std::wstring DiskName(const Readings& st, const std::wstring& drive) { return st.severalDrives || drive != st.drive ? L"Disk " + drive : L"Disk"; }
	// "1.9 / 8 GB", "15.3 / 32 GB".
	static std::wstring UsedOf(double used, double total) { return std::format(L"{:.1f} / {:.0f} GB", used, total); }
	// `layout`: those that show, as in CellOf.
	static std::array<Stat, kStats> Describe(const Readings& st, const std::vector<int>& layout = {}) {
		std::array<Stat, kStats> out = {{{L"CPU", Accent::kCpu, st.cpu / 100.0f}, {L"GPU", Accent::kGpu, st.gpu / 100.0f},
										 {L"Memory", Accent::kMemory, st.mem / 100.0f}, {L"Disk", Accent::kDisk, st.disk / 100.0f},
										 {L"Network", Accent::kNetwork, st.net / 100.0f},
										 {L"Battery", Accent::kBattery, static_cast<float>(st.battery) / 100.0f}}};
		out[kCpu].lookedUp = out[kGpu].lookedUp = true;
		if (!st.cpuName.empty()) out[kCpu].name = st.cpuName;
		if (!st.gpuName.empty()) out[kGpu].name = st.gpuName;
		if (!st.valid) return out;
		for (Stat& s : out) {
			s.value = s.large = s.level >= 0.0f ? std::format(L"{:.0f}%", s.level * 100.0f) : L"–";
		}

		Stat& cpu = out[kCpu];
		if (st.cpuGhz > 0.05f) cpu.aside = cpu.note = std::format(L"{:.1f} GHz", st.cpuGhz);

		Stat& gpu = out[kGpu];
		if (st.gpu < 0) {
			gpu.aside = gpu.note = L"No GPU";
		} else {
			const bool memory = st.vramUsedGB >= 0 && st.vramTotalGB > 0;
			if (memory) gpu.note = UsedOf(st.vramUsedGB, st.vramTotalGB);
			if (st.gpuTempC) {
				const std::wstring warm = std::format(L"{:.0f}°C", *st.gpuTempC);
				gpu.note += (memory ? L" · " : L"") + warm;
				if (layout.size() == kStats) gpu.aside = warm;   // three beside each other: there is no room for more
			}
			if (gpu.aside.empty()) gpu.aside = gpu.note;
		}

		if (st.memTotalGB > 0) {
			out[kMem].aside = std::format(L"{:.1f} GB", st.memUsedGB);
			out[kMem].note = UsedOf(st.memUsedGB, st.memTotalGB);
		}
		Stat& disk = out[kDisk];
		disk.note = std::format(L"Read {} · Write {} MB/s", FormatMegabytes(st.diskReadBps), FormatMegabytes(st.diskWriteBps));
		disk.name = DiskName(st, st.drive);
		disk.above = std::format(L"Peak {} MB/s", FormatMegabytes(DiskPeak(st)));
		if (st.diskTempC) {
			disk.aside = std::format(L"{}°C", *st.diskTempC);
			disk.above += L" · " + disk.aside;
		}

		Stat& net = out[kNet];
		net.aside = FormatBitRate(st.netDownBps);
		SplitRate(net, net.aside);
		net.note = UploadNote(st.netUpBps);
		if (const float most = Most(st, Download); most > 0.0f) net.above = L"Peak " + FormatBitRate(most);

		Stat& battery = out[kBattery];
		battery.color = st.plugged ? Accent::kBattery : Glyphs::BatteryColor(st.battery, false, st.saver, Accent::kBattery);
		battery.state = st.charging ? L"Charging" : st.plugged ? (st.battery >= 100 ? L"Charged" : L"Plugged in") : st.saver ? L"Low power mode" : L"On battery";
		if (const int minutes = st.batterySecondsLeft / 60; minutes > 0 && !st.plugged) {
			battery.aside = FormatSpan(minutes);
			battery.note = battery.aside + L" left";
			battery.above = battery.state;
		} else {
			battery.note = battery.state;
			if (st.plugged) battery.aside = battery.state;
		}
		return out;
	}

	// "23%" on its way from 0, as far as its bar has come.
	std::wstring CountedUp(const std::wstring& text, int stat) const {
		const Animated& fill = fill_[stat];
		if (!counting_[stat] || fill.goal <= 0.004f) return text;
		const std::wstring counted = FigureUI::Counted(L"0", text, fill.value / fill.goal);
		return counted.empty() ? text : counted + text.substr(FigureUI::NumberEnd(text));
	}

   private:
	// "26 Mbps" into its number and its unit.
	static void SplitRate(Stat& net, const std::wstring& rate) {
		const size_t space = rate.find(L' ');
		net.large = rate.substr(0, space), net.unit = rate.substr(space + 1);
	}
	static std::wstring UploadNote(double bytesPerSec) { return L"\u2191 " + FormatBitRate(bytesPerSec); }
	static float Download(const Past& p) { return p.level[kNet]; }
	static float Upload(const Past& p) { return p.netUp; }
	// The highest of the last minute.
	template <class RateOf>
	static float Most(const Readings& st, const RateOf& of) {
		float most = 0.0f;
		for (const Past& p : st.past) most = std::max(most, of(p));
		return most;
	}

	// Once a frame. With the pointer on the graph, it is the drive that was the busiest there.
	void NameDisk(const Readings& st, Stat& disk, bool here) {
		if (!here) pointedDrive_.reset();
		if (pointedDrive_) disk.name = DiskName(st, *pointedDrive_);
		if (!here) diskName_ = disk.name, diskNameMix_ = 1.0f;
		else if (disk.name != diskName_) {
			const float from = disk.name == diskNameFrom_ ? 1.0f - diskNameMix_ : 0.0f;   // back on the way
			diskNameFrom_ = std::exchange(diskName_, disk.name);
			diskNameMix_ = from;
		}
		disk.nameFrom = diskNameFrom_;
		disk.nameMix = diskNameMix_.Ramp(1.0f, Fades::kIn.sec);
	}
	// `draw(name)`. What the two names begin with stays as it is.
	template <class DrawOne>
	void InName(const Stat& s, const DrawOne& draw) {
		if (s.nameMix >= 1.0f) return draw(s.name);
		{
			const RenderCore::Fade fade(core_, 1.0f - s.nameMix);
			draw(s.nameFrom);
		}
		const RenderCore::FadeOver fade(core_, s.nameMix);
		draw(s.name);
	}

	// What is in a card, and the card around it.
	static constexpr float kCardHeight = 67.0f, kCardGap = 6.0f, kPadX = 9.0f, kPadY = 9.0f, kRound = 16.0f, kCellHeight = kCardHeight - 2.0f * kPadY;
	static Box CardOf(const Box& cell) { return cell.Inset(-kPadX, -kPadY); }
	static float CardFill(float hover, float press) { return Fill::kCard + Fill::kHover * hover * (1.0f - 0.4f * press); }
	// Where one of them is among those in `layout`: in two rows, the first with one less if they can't be equal.
	static Box CellOf(int stat, const std::vector<int>& layout) {
		const int count = static_cast<int>(layout.size()), first = std::max(1, count / 2);
		const int at = static_cast<int>(std::ranges::find(layout, stat) - layout.begin());
		const bool above = at < first;
		const float top = (kIslandHeight - kCardGap) * 0.5f + (above ? -kCardHeight : kCardGap);
		return Cell(Box{kLeft, top, kRight, top + kCardHeight}, above ? first : count - first, 1, above ? at : at - first, kCardGap).Inset(kPadX, kPadY);
	}

	// One comes or goes: the others glide to their new places, and it fades. With animations off, all of it fades.
	void Arrange(const std::vector<int>& layout, bool here, double now) {
		if (layout != layout_) {
			for (int i = 0; i < kStats; ++i) {
				const bool passes = std::ranges::contains(layout, i) != std::ranges::contains(layout_, i);
				places_[i].passes = passes || (places_[i].passes && CellAlpha(i) < 0.999f);
			}
			layoutFrom_ = LayoutArriving(now);
			layoutBefore_ = std::exchange(layout_, layout);
			layoutAt_ = here ? now : -10.0;
		}
		if (LayoutArriving(now) < 1.0f) KeepAnimating();
		for (int i = 0; i < kStats; ++i) {
			Place& at = places_[i];
			const bool shows = std::ranges::contains(layout_, i);
			const Box to = shows ? CellOf(i, layout_) : GoalOf(i);
			if (at.seen <= 0.0f) at.left = to.left, at.top = to.top, at.width = to.W();
			at.left.To(to.left, Springs::kSlide, 0.02f);
			at.top.To(to.top, Springs::kSlide, 0.02f);
			at.width.To(to.W(), Springs::kSlide, 0.02f);
			at.seen.To(shows ? 1.0f : 0.0f, Springs::kChange);
		}
	}
	float LayoutArriving(double now) const { return FadeIn(MotionSince(layoutAt_, now), Fades::kFollow); }
	float LayoutLeaving(double now) const { return layoutFrom_ * FadeOut(MotionSince(layoutAt_, now), Fades::kOut); }
	Box PlaceOf(int i) const {
		const Place& at = places_[i];
		return {at.left, at.top, at.left + at.width, at.top + kCellHeight};
	}
	// Where it is going, or was last.
	Box GoalOf(int i) const {
		const Place& at = places_[i];
		return {at.left.goal, at.top.goal, at.left.goal + at.width.goal, at.top.goal + kCellHeight};
	}
	// One that comes or goes isn't over a neighbor that is still in its place, or already there.
	float CellAlpha(int i) const {
		const float seen = std::clamp<float>(places_[i].seen, 0.0f, 1.0f);
		if (!places_[i].passes) return seen;
		constexpr float kClearsAcross = 20.0f, kClearsDown = 12.0f;   // the cards may overlap while it fades, but not what is in them
		const Box cell = PlaceOf(i);
		float clear = 1.0f;
		for (const int other : layout_) {
			if (other == i) continue;
			const Box to = PlaceOf(other);
			const float across = std::max(to.left - cell.right, cell.left - to.right), down = std::max(to.top - cell.bottom, cell.top - to.bottom);
			clear = std::min(clear, SmoothStep01(std::max(across / kClearsAcross, down / kClearsDown)));
		}
		return seen * clear;
	}
	// How much there is to see of the first numbers.
	static float Told(float known) { return SmoothStep01(known * 1.6f - 0.6f); }
	// From the top of the cell.
	static constexpr float kNameAt = 6.5f, kValueAt = 27.5f, kBarAt = 44.0f;
	static constexpr float kValuePx = 17.0f, kNamePx = 11.0f;   // the figure and the name as they are among the others

	// The hardware's names fade in once they are known. The others always are.
	float NameSeen(const Stat& s) const { return s.lookedUp ? std::clamp<float>(named_, 0.0f, 1.0f) : 1.0f; }
	// How much brighter the empty bars are while there is nothing to show, as they breathe in and out. It begins at rest,
	// and comes back to it after a while, in case no numbers ever come.
	float Breath(double now) {
		constexpr double kEvery = 1.6;
		constexpr float kDeep = 0.45f;
		if (!waits_.Here()) waitsSince_ = now;
		if (now - waitsSince_ >= 6.0 * kEvery) return 0.0f;
		KeepAnimatingGently();
		return kDeep * std::sin(kTau * static_cast<float>(std::fmod(now - waitsSince_, kEvery) / kEvery));
	}
	void Bar(const Box& bar, const D2D1_COLOR_F& color, float level, float alpha, float hover = 0.0f) {
		core_.FillRound(bar, bar.H() * 0.5f, IslandUI::White((Fill::kButton * (1.0f + breath_) + Fill::kHover * hover) * alpha));
		if (level > 0.004f) core_.FillRound(bar.Left(FigureUI::Unfolding::BarEnd(bar.W(), level)), bar.H() * 0.5f, SystemColor::A(color, alpha));
	}
	// At a low charge, its fill stays a rounded box, cut off by the end of the bar.
	void Level(const Box& bar, const D2D1_COLOR_F& color, float level, float alpha) {
		const float round = std::min(bar.H() * 0.5f, 10.0f);
		core_.FillRound(bar, round, IslandUI::White(Fill::kButton * alpha));
		if (level > 0.004f) core_.FillRound(bar.Left(std::max(2.0f * std::min(round, 5.0f), bar.W() * level)), std::min(round, std::max(5.0f, bar.W() * level * 0.5f)), SystemColor::A(color, alpha));
	}
	// The line beside the value ends at the right of the cell. Its size, so that it fits, and its room.
	struct AsideSize { float px, room; };
	static AsideSize AsideOf(IslandUI::Ui& ui, const Stat& s, const Box& cell) {
		const float room = cell.W() - IslandUI::WidthOf(ui, s.value, kValuePx, DWRITE_FONT_WEIGHT_SEMI_BOLD, true) - 4.0f;
		float px = 11.0f;   // smaller beside a 100%
		while (px > 9.0f && IslandUI::WidthOf(ui, s.aside, px, DWRITE_FONT_WEIGHT_NORMAL, true) > room) px -= 1.0f;
		return {px, room};
	}
	void DrawAside(IslandUI::Ui& ui, const Stat& s, const Box& cell, const AsideSize& size, float alpha) {
		if (s.aside.empty() || alpha <= 0.003f) return;
		const float y = cell.top + kValueAt + IslandUI::BaselineFromMiddle(ui, kValuePx, DWRITE_FONT_WEIGHT_SEMI_BOLD) -
						IslandUI::BaselineFromMiddle(ui, size.px, DWRITE_FONT_WEIGHT_NORMAL);
		IslandUI::Text(ui, s.aside, size.px, DWRITE_FONT_WEIGHT_NORMAL, D2D1::RectF(cell.right - size.room, y - 8.0f, cell.right, y + 8.0f),
					   SystemColor::A(SystemColor::kSecondaryLabel, alpha), DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
	}
	// `was`: what it said before the first numbers, which give way to them as `known` goes to 1.
	void DrawCell(IslandUI::Ui& ui, const Stat& s, const Stat& was, float known, const Box& cell, int stat, float alpha, float hover, float press) {
		core_.FillRound(CardOf(cell), kRound, IslandUI::White(CardFill(hover, press) * alpha));
		const auto name = [&](const Stat& of, float seen) {
			if (seen <= 0.003f) return;
			InName(of, [&](const std::wstring& text) {
				IslandUI::Text(ui, text, kNamePx, DWRITE_FONT_WEIGHT_SEMI_BOLD, Around({cell.Center().x, cell.top + kNameAt}, cell.W() * 0.5f, 8.0f), SystemColor::A(s.color, seen));
			});
		};
		const auto value = [&](const std::wstring& text, float seen) {
			if (seen > 0.003f) IslandUI::Text(ui, text, kValuePx, DWRITE_FONT_WEIGHT_SEMI_BOLD, Around({cell.Center().x, cell.top + kValueAt}, cell.W() * 0.5f, 14.0f), IslandUI::White(seen),
											  DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
		};
		const float goes = alpha * (1.0f - SmoothStep01(known * 2.0f)), comes = alpha * (counting_[stat] ? SmoothStep01(known * 2.0f) : Told(known));
		name(s, alpha * NameSeen(s));
		if (s.value == was.value) value(s.value, alpha);
		else value(was.value, goes), value(CountedUp(s.value, stat), comes);
		Bar({cell.left, cell.top + kBarAt, cell.right, cell.top + kBarAt + kBar}, s.color, fill_[stat], alpha, hover);
	}

	// From all of them, one grows, and from one to another they change places.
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
	float MixAt(double now) const { return std::clamp(MotionSince(swapAt_, now) / FigureUI::Change::kSec, 0.0f, 1.0f); }

   public:
	// That of the drive that shows, and not of one that was the busiest before.
	static float DiskPeak(const Readings& st) {
		return Most(st, [&](const Past& p) { return p.drive == st.drive ? p.diskRate : 0.0f; });
	}
	// The last minute, ending two readings ago: the curve up to a point also depends on the two that follow, and must not
	// change once it shows. It begins at the first reading. Nothing is read out of sight: it stays level until the next.
	FigureUI::GraphShape GraphOf(const Readings& st, int stat, double now) {
		return GraphOf(st, now, [stat](const Past& p) { return p.level[static_cast<size_t>(stat)]; }, stat == kNet);
	}
	// `rate`: in bytes a second, on the scale that download and upload share, and not in %.
	template <class LevelOf>
	FigureUI::GraphShape GraphOf(const Readings& st, double now, const LevelOf& levelOf, bool rate) {
		FigureUI::GraphShape out;
		const double end = GraphEnd(now);
		const auto high = [&](float level) { return 1.0f + (kHighest - 1.0f) * std::clamp(rate ? level / std::max<float>(netTop_, 1.0f) : level / 100.0f, 0.0f, 1.0f); };
		// After a while out of sight they are all too old, and it begins anew.
		const auto from = LineFrom(st.past, now);
		if (from == st.past.end()) return out;
		const auto placeOf = [&](double at) { return 1.0f - static_cast<float>((end - at) / kMinute); };
		out.begin = std::clamp(placeOf(from->at), 0.0f, 1.0f);
		std::vector<D2D1_POINT_2F> line{{placeOf(from->at - 1.0), high(levelOf(*from))}};   // out of sight, for how the curve sets off
		const Past* before = nullptr;
		for (const Past& p : std::ranges::subrange(from, st.past.end())) {
			if (before && p.at - before->at > 3.0) for (const double ahead : {2.0, 1.0}) line.push_back({placeOf(p.at - ahead), high(levelOf(*before))});
			line.push_back({placeOf(p.at), high(levelOf(p))});
			before = &p;
		}
		out.alpha = 1.0f, out.areaAlpha = 0.28f;
		const double steps = end / kMinute * FigureUI::GraphShape::kSteps;
		out.shift = static_cast<float>(steps - std::floor(steps));
		out.line = out.area = FigureUI::CurveThrough(line, 1.0f, out.shift);
		if (!ReduceMotion()) DrawAgainAt(now + 1.0 / 30.0);
		return out;
	}

	// Where the lines that mark every 15 seconds cross the graph. They move along with it.
	static std::vector<float> TimeLinesAt(double now) {
		constexpr double kEvery = 15.0;
		const double end = GraphEnd(now);
		std::vector<float> out;
		for (double at = std::ceil((end - kMinute) / kEvery) * kEvery; at <= end; at += kEvery) {
			out.push_back(kRight - (kRight - kLeft) * static_cast<float>((end - at) / kMinute));
		}
		return out;
	}

	// A line on the screen's pixels, with soft edges: how strong it is in each column from `first` on. Edges like these,
	// over 3 pixels or more, keep it as bright between two pixels as on one. A thin sharp line would flicker as it moves.
	struct SoftLine {
		static constexpr int kMost = 16;
		int first = 0, count = 0;
		std::array<float, kMost> strength{};
	};
	// `middle` and `thick` in pixels: it is as strong as a sharp line that thick.
	static SoftLine SoftLineAt(float middle, float thick) {
		const float width = std::clamp(2.0f * thick, 3.0f, SoftLine::kMost - 1.0f), half = width * 0.5f;
		SoftLine out;
		out.first = static_cast<int>(std::floor(middle - half));
		out.count = std::min(static_cast<int>(std::ceil(middle + half)) - out.first, SoftLine::kMost);
		for (int i = 0; i < out.count; ++i) {
			const float off = static_cast<float>(out.first + i) + 0.5f - middle;
			if (std::fabs(off) >= half) continue;
			const float wave = std::cos(std::numbers::pi_v<float> * off / width);
			out.strength[static_cast<size_t>(i)] = std::min(1.0f, 2.0f * thick / width * wave * wave);
		}
		return out;
	}

	FigureUI::LargeNumber number_;
	std::wstring figure_, figureFrom_;  // as drawn last, and when it changed
	Animated column_ = kRight;          // where the dot on the graph is
	std::wstring diskName_, diskNameFrom_;   // another drive is the busiest: its name fades in over the last
	Animated diskNameMix_ = 1.0f;

   private:
	// The time at its right end.
	static double GraphEnd(double now) { return now - 2.3; }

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
	// Drawn smaller about the left end of its middle line.
	template <class Draw>
	void At(D2D1_POINT_2F spot, float scale, const Draw& draw) {
		const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(scale, scale) * D2D1::Matrix3x2F::Translation(spot.x, spot.y));
		const TextCache::Zoomed words(TextCache::FromNearest(scale, kValuePx / kFigurePx, 1.0f), TextCache::Zoomed::Words::kGrow);
		draw();
	}

	void DrawOne(IslandUI::Ui& ui, const Readings& st, const std::array<Stat, kStats>& stats, float titleRoom, float page, float open, float mix, float told, double now) {
		const TextCache::Row textRow(this, stat_ - 1);   // the same one as among the others
		const Stat& latest = stats[static_cast<size_t>(stat_ - 1)];
		const Stat then = StepPointing(st, latest, open, now);
		Opening o(open, mix, turn_, then, mix < 1.0f ? &stats[static_cast<size_t>(turn_.before - 1)] : nullptr);
		o.cell = PlaceOf(stat_ - 1);
		o.fill = fill_[stat_ - 1];
		if (o.old) {
			const float onward = 1.0f + FigureUI::Change::Onward(mix, frame_);
			o.cell = Between(Between(cellBefore_, cellFrom_, onward), o.cell, o.moved);
			o.fill = std::lerp(std::lerp(fillBefore_, fillFrom_, onward), o.fill, o.moved);
		}
		cellLast_ = std::exchange(cell_, o.cell), levelLast_ = std::exchange(level_, o.fill), drawnFor_ = g_frame.dt;
		DrawName(ui, o, titleRoom);
		if (page <= 0.003f) return;
		const RenderCore::Fade fade(core_, page);
		DrawOpenGraph(ui, st, o, now);   // under the text: the time lines reach up behind it
		const RenderCore::Fade numbers(core_, told);
		const float unitEnd = DrawFigure(ui, o);
		if (o.old) DrawNote(ui, o, *o.old, st.plugged, unitEnd, o.leaving);
		// The battery status and its remaining-time line have to move together when the status changes rows.
		if (tab_ == kBattery + 1 && !o.s.state.empty() && batteryStatus_.Step(o.s.state)) {
			batteryStatus_.Draw(13.0f, [&](const std::wstring& state, float alpha, float dy) {
				const bool current = state == o.s.state;
				const Transformed roll(core_.target_.Get(), D2D1::Matrix3x2F::Translation(0.0f, dy));
				DrawNote(ui, o, current ? o.s : batteryFrom_, current ? plugged_ : pluggedFrom_, unitEnd, o.arriving * alpha);
			});
		} else if (stat_ - 1 == kNet) {   // the upload stays, as it was there, and how long ago that is takes the line above it
			Stat rate = then;
			rate.above.clear();
			DrawNote(ui, o, rate, false, unitEnd, o.arriving);
			const float ago = SmoothStep01(pointing_ * 2.0f - 1.0f), peak = 1.0f - SmoothStep01(pointing_ * 2.0f);
			DrawNote(ui, o, {.above = latest.above}, false, unitEnd, o.arriving * peak);
			DrawNote(ui, o, {.above = ago_}, false, unitEnd, o.arriving * ago);
		} else {
			DrawNote(ui, o, latest, st.plugged, unitEnd, o.arriving * (1.0f - SmoothStep01(pointing_ * 2.0f)));
			DrawNote(ui, o, {.note = ago_}, false, unitEnd, o.arriving * SmoothStep01(pointing_ * 2.0f - 1.0f));
		}
	}

	// What it was at the place on the graph that the pointer is on. Otherwise, what it is.
	Stat StepPointing(const Readings& st, const Stat& latest, float open, double now) {
		const bool graph = tab_ > 0 && latest.level >= 0.0f && latest.state.empty() && !st.past.empty() && !heading_.Choosing() && open > 0.5f;
		const auto timeOf = [&](int point) { return GraphEnd(now) - kMinute * (kPoints - 1 - point) / (kPoints - 1); };
		const auto xOf = [](int point) { return kLeft + (kRight - kLeft) * static_cast<float>(point) / (kPoints - 1); };
		const int point = g_store.pointer.Hovered(HitKind::Stat) - PageHit::kPoint;
		// The reading there. Nothing is read while the tab is out of sight, which leaves a gap.
		const auto readAt = [&](int point) -> const Past* {
			constexpr double kNear = 1.5;
			const Past& nearest = *std::ranges::min_element(st.past, {}, [&](const Past& p) { return std::fabs(p.at - timeOf(point)); });
			return std::fabs(nearest.at - timeOf(point)) <= kNear ? &nearest : nullptr;
		};
		const Past* past = graph && point >= 0 && point < kPoints ? readAt(point) : nullptr;
		const bool on = past != nullptr;
		if (on && pointing_ <= 0.01f) column_ = xOf(point);   // out of sight: nothing to come from
		else if (on) column_.To(xOf(point), Springs::kPick, 0.02f);
		pointing_.To(on ? 1.0f : 0.0f, Springs::kQuick);
		for (int i = 0; graph && i < kPoints; ++i) {
			if (!readAt(i)) continue;
			const float half = (kRight - kLeft) * 0.5f / (kPoints - 1);
			core_.AddHit(HitKind::Stat, PageHit::kPoint + i, D2D1::RectF(xOf(i) - half, 102.0f, xOf(i) + half, 172.0f));
		}
		pointedDrive_.reset();
		if (!on) return latest;
		const bool last = point == kPoints - 1;   // the graph ends a little earlier than now
		ago_ = last ? L"Now" : std::format(L"{}s ago", std::lround(now - timeOf(point)));
		if (last) return latest;
		Stat then = latest;
		const float level = past->level[static_cast<size_t>(stat_ - 1)];
		if (stat_ - 1 == kDisk) pointedDrive_ = past->drive;
		if (stat_ - 1 == kNet) SplitRate(then, FormatBitRate(level)), then.note = UploadNote(past->netUp);
		else then.large = std::format(L"{:.0f}%", level);
		return then;
	}

	// The font has a cut of its own for small text, so scaling alone would jump as it lands. Both cuts are drawn to one
	// width on the way, and cross-fade.
	void DrawName(IslandUI::Ui& ui, const Opening& o, float room) {
		constexpr float kSmallPx = kNamePx, kLargePx = 15.0f;
		const float px = std::lerp(kSmallPx, kLargePx, o.grown);
		const D2D1_POINT_2F spot{std::lerp(o.cell.left, kLeft + kBackIndent * back_, o.grown), std::lerp(o.cell.top + kNameAt, 36.0f, o.grown)};
		const auto name = [&](const Stat& of, const std::wstring& text, float alpha) {
			const auto widthAt = [&](float size, float most) { return std::max(1.0f, std::min(most, IslandUI::WidthOf(ui, text, size, DWRITE_FONT_WEIGHT_SEMI_BOLD))); };
			const float small = widthAt(kSmallPx, o.cell.W()), large = widthAt(kLargePx, room), width = std::lerp(small, large, o.grown);
			const auto cut = [&](float size, float own, float most, float strength) {
				if (strength <= 0.003f) return;
				const Transformed placed(core_.target_.Get(), D2D1::Matrix3x2F::Scale(width / own, px / size) * D2D1::Matrix3x2F::Translation(spot.x, spot.y));
				const TextCache::Zoomed words(px / size, TextCache::Zoomed::Words::kGrow);
				IslandUI::Text(ui, text, size, DWRITE_FONT_WEIGHT_SEMI_BOLD, D2D1::RectF(0.0f, -10.0f, most, 10.0f),
							   SystemColor::A(IslandUI::Mix(of.color, IslandUI::White(1.0f), SmoothStep01(o.grown)), alpha * strength * o.seen * NameSeen(of)));
			};
			cut(kSmallPx, small, o.cell.W(), std::min(1.0f, 2.0f * (1.0f - o.grown)));
			cut(kLargePx, large, room, std::min(1.0f, 2.0f * o.grown));
		};
		if (o.old) InName(*o.old, [&](const std::wstring& text) { name(*o.old, text, o.leaving); });
		InName(o.s, [&](const std::wstring& text) { name(o.s, text, o.arriving); });
	}

	// The figure, its sign, and its unit. Returns where that ends.
	float DrawFigure(IslandUI::Ui& ui, const Opening& o) {
		const std::wstring& goal = o.s.large;
		const auto signOf = [](const std::wstring& text) { return text.substr(FigureUI::NumberEnd(text)); };
		const auto width = [&](const std::wstring& text) { return IslandUI::WidthOf(ui, text, kFigurePx, DWRITE_FONT_WEIGHT_SEMI_BOLD, true); };
		const std::wstring last = goal.substr(0, FigureUI::NumberEnd(goal)), sign = signOf(goal);
		std::wstring counted;   // on its way, if it counts
		if (o.old && !o.still) counted = FigureUI::LargeNumber::On(figureFrom_, goal, o.mix, width);
		else if (!o.old && o.grown < 1.0f && o.s.value != goal) counted = FigureUI::Counted(o.s.value, goal, o.grown);
		else if (!o.old && !o.still && counting_[stat_ - 1]) counted = CountedUp(last, stat_ - 1);
		if (std::exchange(unitTurns_, false) && o.old) number_.Changes(sign == signOf(o.old->large) && o.s.unit == o.old->unit);
		// The unit is there at once without motion, and while nothing changes.
		std::optional<float> put;
		if (o.still) put = width(last);
		else if (!o.old && number_.unit.Comes() >= 1.0f) put = width(counted.empty() ? last : counted);
		const std::wstring whole = number_.Step(figureFrom_, goal, o.mix, o.old && !counted.empty(), width(last), put, width);
		// Decimals that only one of the two has come and go on their own.
		const bool apart = number_.decimals.Apart();
		if (apart) counted = whole;
		const std::wstring digits = counted.empty() ? last : counted;
		figure_ = digits + (apart ? number_.decimals.Now() : L"") + sign;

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
		const FigureUI::UnitPlace& place = number_.unit;
		const float at = place.At(), comes = o.still ? o.arriving : place.Comes(), goes = o.still ? o.leaving : place.Goes();
		float end = 0.0f;
		At({std::lerp(o.cell.left, kLeft - 2.0f, o.grown), std::lerp(o.cell.top + kValueAt, 79.0f, o.grown)}, std::lerp(kValuePx / kFigurePx, 1.0f, o.grown), [&] {
			const bool swaps = o.old && counted.empty();
			if (swaps) large(o.old->large, 0.0f, o.leaving);
			large(digits, 0.0f, swaps ? o.arriving : 1.0f);
			number_.decimals.Draw(large);
			if (o.old) {
				large(signOf(o.old->large), place.Before(), goes);
				unit(o.old->unit, place.Before(), goes);
			}
			// Among the others, it can have another sign than here.
			const std::wstring small = signOf(o.s.value);
			if (small != sign) large(small, at, o.early);
			large(sign, at, comes * (small == sign ? 1.0f : o.late));
			end = at + (sign.empty() ? 0.0f : width(sign)) + unit(o.s.unit, at, comes * o.late);
		});
		return end;
	}

	// At the right, on the line of the figure and above it. It grows from beside the small value. If the words differ,
	// the old ones go before the new ones come.
	void DrawNote(IslandUI::Ui& ui, const Opening& o, const Stat& of, bool plugged, float unitEnd, float alpha) {
		constexpr float kPx = 13.0f;
		if (alpha <= 0.003f) return;
		const AsideSize small = AsideOf(ui, of, o.cell);
		const float px = std::lerp(small.px, kPx, o.grown), right = std::lerp(o.cell.right, kRight, o.grown);
		const float base = std::lerp(o.cell.top + kValueAt + IslandUI::BaselineFromMiddle(ui, kValuePx, DWRITE_FONT_WEIGHT_SEMI_BOLD),
								   79.0f + IslandUI::BaselineFromMiddle(ui, kFigurePx, DWRITE_FONT_WEIGHT_SEMI_BOLD), o.grown);
		// The same words are drawn to one width, so that the light cut turns into the bold one in place.
		const bool same = of.aside == of.note;
		const float light = std::max(1.0f, IslandUI::WidthOf(ui, of.aside, small.px, DWRITE_FONT_WEIGHT_NORMAL, true));
		const float bold = std::max(1.0f, IslandUI::WidthOf(ui, of.note, kPx, DWRITE_FONT_WEIGHT_SEMI_BOLD, true)), width = std::lerp(light, bold, o.grown);
		const auto placed = [&](float own, float size) {
			return D2D1::Matrix3x2F::Scale(same ? width / own : px / size, px / size) * D2D1::Matrix3x2F::Translation(right, base);
		};
		const float turned = SmoothStep01((o.grown - 0.15f) / 0.55f);
		const float comes = o.still ? o.late : same ? turned : SmoothStep01((o.grown - 0.3f) / 0.4f);
		const float goes = o.still ? 0.0f : same ? 1.0f - turned : 1.0f - SmoothStep01(o.grown / 0.3f);
		if (goes > 0.003f && !of.aside.empty()) {
			const Transformed there(core_.target_.Get(), placed(light, small.px));
			const TextCache::Zoomed words(px / small.px, TextCache::Zoomed::Words::kGrow);
			const float y = -IslandUI::BaselineFromMiddle(ui, small.px, DWRITE_FONT_WEIGHT_NORMAL);
			IslandUI::Text(ui, of.aside, small.px, DWRITE_FONT_WEIGHT_NORMAL, Box{-std::max(small.room, light + 1.0f), y - 8.0f, 0.0f, y + 8.0f},
						   SystemColor::A(SystemColor::kSecondaryLabel, alpha * goes), DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
		}
		alpha *= comes;
		if (alpha <= 0.003f) return;
		const Transformed here(core_.target_.Get(), placed(bold, kPx));
		const TextCache::Zoomed words(px / kPx, TextCache::Zoomed::Words::kGrow);
		const float y = -IslandUI::BaselineFromMiddle(ui, kPx, DWRITE_FONT_WEIGHT_SEMI_BOLD);
		const float room = std::lerp(same ? bold + 1.0f : small.room * kPx / px, kRight - kLeft - unitEnd - 10.0f, o.grown);
		const Box line{-room, y - 9.0f, 0.0f, y + 9.0f};
		IslandUI::Text(ui, of.note, kPx, DWRITE_FONT_WEIGHT_SEMI_BOLD, line, IslandUI::White(alpha),
					   DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
		const float late = alpha * o.late;   // there is nothing like it among the others
		IslandUI::Text(ui, of.above, 12, DWRITE_FONT_WEIGHT_MEDIUM, line.Moved(0.0f, -18.0f), SystemColor::A(SystemColor::kSecondaryLabel, late),
					   DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, false, true);
		if (of.state.empty()) return;
		const bool above = of.state == of.above;
		const float length = above ? IslandUI::WidthOf(ui, of.state, 12, DWRITE_FONT_WEIGHT_MEDIUM, true) : IslandUI::WidthOf(ui, of.state, 13, DWRITE_FONT_WEIGHT_SEMI_BOLD, true);
		core_.glyphs_.DrawBattery({-length - 14.0f, line.Center().y - (above ? 18.0f : 0.0f)}, 19.0f, of.level, plugged, SystemColor::A(of.color, late));
	}

	// It unfolds from the bar. The battery has a large bar instead.
	void DrawOpenGraph(IslandUI::Ui& ui, const Readings& st, const Opening& o, double now) {
		const auto isLevel = [](const Stat& of) { return !of.state.empty(); };
		const float level = isLevel(o.s) ? o.arriving : o.old && isLevel(*o.old) ? o.leaving : 0.0f;
		if (ID2D1SolidColorBrush* b = core_.AcquireBrush(IslandUI::White(Fill::kLine * o.late * (1.0f - level)))) {
			core_.target_->FillRectangle(D2D1::RectF(kLeft, kGraphBottom - 0.35f, kRight, kGraphBottom + 0.35f), b);
		}
		if (level > 0.0f) {
			const Box cell = PlaceOf(kBattery), from{cell.left, cell.top + kBarAt, cell.right, cell.top + kBarAt + kBar};
			Level(Between(from, Box{kLeft, kLevelTop, kRight, kLevelBottom}, o.old ? 1.0f : o.grown), (isLevel(o.s) ? o.s : *o.old).color, fill_[kBattery], level * o.seen);
		}

		// The upload has no bar to come from: it fades in once the graph is there.
		const bool isNet = stat_ - 1 == kNet, wasNet = o.old && turn_.before - 1 == kNet;
		const float upload = isNet || wasNet ? o.late * o.seen * (isNet ? o.arriving : o.leaving) : 0.0f;
		if (isNet || wasNet) netTop_.To(std::max({125000.0f, Most(st, Download), Most(st, Upload)}), 0.6f, 1.0f, 100.0f);
		if (upload > 0.003f) {
			upload_ = GraphOf(st, now, Upload, true);
			upload_.areaAlpha = 0.0f;
			upload_.colors.fill(IslandUI::White(Ink::kPrimary));
		}

		graphLast_ = graph_;
		graph_ = isLevel(o.s) ? FigureUI::GraphShape{} : GraphOf(st, stat_ - 1, now);
		graph_.colors.fill(o.s.color);
		if (o.old) graph_ = FigureUI::Between(FigureUI::Further(graphFrom_, graphBefore_, FigureUI::Change::Onward(o.mix, frame_)), graph_, o.moved, SmoothStep01(o.mix * 1.6f), o.still);
		const Box small{o.cell.left, o.cell.top + kBarAt, o.cell.right, o.cell.top + kBarAt + kBar};
		const Box band = Between(small, Box{kLeft, kGraphTop, kRight, kGraphBottom}, o.grown);
		// The pointer is often still on the bar that opens: its light goes along with that of the cell.
		const float light = hover_[kCells + stat_ - 1].value * (1.0f - SmoothStep01(o.grown * 2.0f));
		const FigureUI::Unfolding shape{isLevel(o.s) ? 1.0f : o.grown, o.fill, Fill::kButton + Fill::kHover * light};
		const float dot = std::clamp<float>(pointing_, 0.0f, 1.0f) * o.late * (1.0f - level) * std::min(1.0f, graph_.alpha), at = (column_ - kLeft) / (kRight - kLeft);
		const D2D1_POINT_2F spot{std::lerp(band.left, band.right, at), band.bottom - std::lerp(kBar * 0.5f, FigureUI::HeightAt(graph_, at), shape.Bend())};
		if (dot > 0.003f) core_.FillCircle(spot, 4.5f * dot, SystemColor::A(graph_.colors[0], dot * o.seen));
		std::optional<RenderCore::CutOut> gap, uploadGap;   // keep the dots clear of the lines
		if (dot > 0.003f) gap.emplace(core_, Around(spot, 7.0f * dot), 7.0f * dot);
		if (dot * upload > 0.003f) {
			const D2D1_POINT_2F on{spot.x, band.bottom - FigureUI::HeightAt(upload_, at)};
			core_.FillCircle(on, 4.5f * dot, SystemColor::A(upload_.colors[0], dot * upload));
			uploadGap.emplace(core_, Around(on, 7.0f * dot), 7.0f * dot);
		}
		FigureUI::DrawUnfolding(ui, graph_, band, shape, o.seen, [&] {
			DrawTimeLines(st, o.late * (1.0f - level) * o.seen, now);
			if (upload > 0.003f) FigureUI::DrawUnfolding(ui, upload_, band, {.level = 1.0f}, upload, [] {});
		});
	}

	// From the line at the foot of the graph to a little above it, fading on the way up, and toward both ends. They only
	// touch that line: where the two overlapped, there would be a brighter dot.
	void DrawTimeLines(const Readings& st, float alpha, double now) {
		constexpr float kTop = 85.0f, kFoot = kGraphBottom - 0.35f, kEnds = 14.0f, kThick = 0.7f;
		if (alpha <= 0.003f || st.past.empty()) return;
		const D2D1_GRADIENT_STOP stops[] = {{0.0f, IslandUI::White(Fill::kTimeLine)}, {1.0f, IslandUI::White(0.0f)}};
		ID2D1LinearGradientBrush* brush = core_.UseLinearGradient(timeLine_, stops, 2, {0.0f, kFoot}, {0.0f, kTop});
		if (!brush) return;
		D2D1_MATRIX_3X2_F place;
		core_.target_->GetTransform(&place);
		if (place._11 <= 0.0f) return;
		const auto columnAt = [&](int pixel) { return (static_cast<float>(pixel) - place._31) / place._11; };
		for (const float x : TimeLinesAt(now)) {
			const float seen = alpha * std::clamp(std::min(x - kLeft, kRight - x) / kEnds, 0.0f, 1.0f);
			const SoftLine line = SoftLineAt(x * place._11 + place._31, kThick * place._11);
			for (int i = 0; i < line.count; ++i) {
				brush->SetOpacity(seen * line.strength[static_cast<size_t>(i)]);
				core_.target_->FillRectangle(D2D1::RectF(columnAt(line.first + i), kTop, columnAt(line.first + i + 1), kFoot), brush);
			}
		}
	}

	Presence seen_;
	int tab_ = 0;                       // 0 all of them
	int stat_ = 1;                      // the one that is open or was last
	FigureUI::Handover turn_;           // from the one it took over from
	double swapAt_ = -10.0;
	float drawnFor_ = 0.0f, frame_ = 0.0f;     // how long the last frame was, and what it was when another one was picked on the way
	Box cell_{}, cellFrom_{};           // where the open one grew from, as drawn last and when another one was picked
	float level_ = 0.0f, fillFrom_ = 0.0f;   // of the bar there
	Animated open_, netTop_, loaded_, named_;
	Presence waits_;                    // for the first numbers
	double waitsSince_ = 0.0;
	float breath_ = 0.0f;
	PageHeading heading_;
	Animated pointing_;        // the pointer is on the graph, and the dot with it
	std::wstring ago_;
	std::optional<std::wstring> pointedDrive_;   // the one the disk's reading there is of
	struct Place {
		Animated left, top, width, seen;
		bool passes = false;            // it has come or gone, and the others may still make way
	};
	Place places_[kStats];
	std::vector<int> layout_, layoutBefore_;   // those that show, and showed before one came or went
	double layoutAt_ = -10.0;           // when it did
	float layoutFrom_ = 1.0f;           // how much there was to see of the layout before
	Animated back_;                     // the arrow, and the room for it
	Stat battery_, batteryFrom_;        // as it was last, and before its status changed
	RollingText batteryStatus_;
	bool plugged_ = false, pluggedFrom_ = false;
	bool unitTurns_ = false;   // another one was picked, with a figure and unit of its own
	Animated hover_[kBack + 1], press_[kBack + 1];
	std::array<bool, kStats> counting_{};   // up from 0, with the first numbers
	Animated fill_[kStats];             // carried on from where they were, so the bars slide to their new places
	// One frame earlier: how fast they were going.
	Box cellLast_{}, cellBefore_{};
	float levelLast_ = 0.0f, fillBefore_ = 0.0f;
	FigureUI::GraphShape graphLast_, graphBefore_;
	FigureUI::GraphShape graph_, graphFrom_, upload_;
	RenderCore::LinearGradientSlot timeLine_;   // fades on the way up
};

}
