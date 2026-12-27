// Menus
//
// What a menu holds, where its panels go, and how the pointer and the keys move through it. No windows and no drawing
// (tests/menu_test.cpp); menu_window.cpp shows it.

// At the left of a row: a path from FluentGlyphs, or one in units of its own, `across` of which fill the icon's place.
struct MenuIcon {
    const char* path = nullptr;
    float across = 0.0f;            // 0: the Fluent icons' grid
    MenuIcon() = default;
    MenuIcon(const char* path, float across = 0.0f) : path(path), across(across) {}
};

struct MenuItem {
    std::wstring label;
    std::wstring detail;            // at the right, quieter: the time left, a size
    MenuIcon icon;
    std::function<void()> run;
    std::vector<MenuItem> sub;
    bool checked = false;
    bool enabled = true;
    bool line = false;
    bool stays = false;             // stays open after it, for things pressed several times over
    bool choice = false;            // it can have a tick, so it has room for one
    bool fitsDetail = false;        // the menu is as wide as the detail now, not as the longest choice: a device's name
    bool Usable() const { return enabled && !line; }
};
using MenuItems = std::vector<MenuItem>;
MenuItem MenuLine() { return {.line = true}; }
// Something to turn on and off, or one of several to choose from. The menu stays open, to show the tick.
MenuItem MenuChoice(std::wstring label, bool checked, std::function<void()> run) {
    return {.label = std::move(label), .run = std::move(run), .checked = checked, .stays = true, .choice = true};
}

// The menu itself, or a submenu beside a row of the one before it.
struct MenuPanel {
    int id = 0;
    std::vector<int> path;          // the rows that lead to it from the first panel
    Box box;
    float dir = 1.0f;               // which way it came out: 1 to the right, -1 to the left
    int hot = -1;                   // the row under the pointer or picked with the keys
    bool leaving = false;
    double goneAt = 0.0;            // when one that is leaving is out of sight
};

class Menu {
   public:
    // In design pixels; everything is multiplied by the screen's scale.
    static constexpr float kRowH = 28.0f, kLineH = 7.0f, kPadY = 4.0f, kGap = 4.0f, kMinW = 176.0f, kMaxW = 380.0f;
    static constexpr float kTextL = 12.0f, kTickW = 22.0f, kTextR = 12.0f, kChevronW = 18.0f, kDetailGap = 18.0f, kMaxDetailW = 180.0f;
    static constexpr float kIconW = 24.0f, kIconSize = 16.0f;
    static constexpr float kIconDrop = 1.0f;   // to the middle of the words, which sits below that of their line
    static constexpr double kOpenDelay = 0.12, kAimDelay = 0.32, kLeaveTime = 0.30;

    // `measure` gives a label's width in screen pixels. `work` is the part of the screen menus may use.
    void Open(MenuItems items, D2D1_POINT_2F at, const Box& work, float scale, std::function<float(const std::wstring&)> measure) {
        items_ = std::move(items);
        work_ = work;
        scale_ = scale;
        measure_ = std::move(measure);
        at_ = at;
        panels_.clear();
        pending_ = {};
        level_ = 0;
        const D2D1_SIZE_F size = SizeOf(items_);
        const float x = at.x + size.width <= work.right ? at.x : at.x - size.width;
        const float y = at.y + size.height <= work.bottom ? at.y : at.y - size.height;
        AddPanel({}, Within(Box{x, y, x + size.width, y + size.height}), 1.0f);
    }
    // New labels and ticks in the same rows: none come or go while the menu is open.
    void Refresh(const MenuItems& items) {
        Renew(items_, items);
        for (MenuPanel& panel : panels_) {
            if (panel.hot >= 0 && !ItemsOf(panel.path)[static_cast<size_t>(panel.hot)].Usable()) panel.hot = -1;
        }
    }

    const std::vector<MenuPanel>& Panels() const { return panels_; }
    D2D1_POINT_2F OpenedAt() const { return at_; }
    float Scale() const { return scale_; }
    const MenuItems& ItemsOf(const std::vector<int>& path) const {
        const MenuItems* items = &items_;
        for (int i : path) items = &(*items)[static_cast<size_t>(i)].sub;
        return *items;
    }
    Box RowBox(const MenuPanel& panel, int row) const {
        const MenuItems& items = ItemsOf(panel.path);
        float y = panel.box.top + kPadY * scale_;
        for (int i = 0; i < row; ++i) y += HeightOf(items[static_cast<size_t>(i)]);
        return {panel.box.left, y, panel.box.right, y + HeightOf(items[static_cast<size_t>(row)])};
    }
    // Room for every panel that could open, so the window never has to change.
    Box Reach() const {
        Box all = panels_.front().box;
        AddReach(items_, panels_.front(), all);
        return all;
    }

    static float TickRoom(const MenuItem& item) { return item.choice || item.checked ? kTickW : 0.0f; }

    // In every row of a menu that has an icon, so the labels stay on one edge.
    static float IconRoom(const MenuItems& items) {
        return std::ranges::any_of(items, [](const MenuItem& i) { return i.icon.path != nullptr; }) ? kIconW : 0.0f;
    }

    struct Spot { int level = -1, row = -1; };   // level -1: beside the menu. row -1: on a panel, but not on anything usable
    Spot At(D2D1_POINT_2F p) const {
        for (int level = static_cast<int>(panels_.size()) - 1; level >= 0; --level) {
            const MenuPanel& panel = panels_[static_cast<size_t>(level)];
            if (panel.leaving || !Inside(panel.box, p)) continue;
            const MenuItems& items = ItemsOf(panel.path);
            for (int i = 0; i < static_cast<int>(items.size()); ++i) {
                if (items[static_cast<size_t>(i)].Usable() && Inside(RowBox(panel, i), p)) return {level, i};
            }
            return {level, -1};
        }
        return {};
    }

    void PointerMoved(D2D1_POINT_2F p, double now) {
        const D2D1_POINT_2F from = std::exchange(pointer_, p);
        const Spot spot = At(p);
        const int deepest = Deepest();
        if (spot.level < 0) {
            // Off the menu: open panels stay, and only the last one loses its highlight.
            panels_[static_cast<size_t>(deepest)].hot = -1;
            pending_ = {};
            return;
        }
        level_ = spot.level;
        LightTheWay(spot.level);
        for (int l = spot.level + 1; l <= deepest; ++l) panels_[static_cast<size_t>(l)].hot = -1;
        panels_[static_cast<size_t>(spot.level)].hot = spot.row;
        const int openRow = OpenRow(spot.level);
        const bool opens = spot.row >= 0 && !ItemsOf(panels_[static_cast<size_t>(spot.level)].path)[static_cast<size_t>(spot.row)].sub.empty();
        if (spot.row == openRow || (openRow < 0 && !opens)) {
            pending_ = {};
            return;
        }
        if (pending_.level == spot.level && pending_.row == spot.row) return;
        // On its way to the open submenu, the pointer cuts across other rows: give it time.
        const float dx = p.x - from.x, dy = p.y - from.y;
        const bool aiming = openRow >= 0 && dx * panels_[static_cast<size_t>(spot.level) + 1].dir > 0.0f && std::fabs(dx) * 2.0f >= std::fabs(dy);
        pending_ = {spot.level, spot.row, now + (aiming ? kAimDelay : kOpenDelay)};
    }
    void PointerLeft() { PointerMoved({-1e6f, -1e6f}, 0.0); }

    // An item to run, or the end of the menu.
    struct Result { const MenuItem* chosen = nullptr; bool close = false; };
    Result Click(D2D1_POINT_2F p) {
        const Spot spot = At(p);
        if (spot.level < 0) return {.close = true};
        if (spot.row < 0) return {};
        return Pick(spot.level, spot.row, false);
    }
    // Opened with a key: on the row that is ticked, or the first one.
    void Begin() {
        MenuPanel& panel = panels_.front();
        auto at = std::ranges::find_if(items_, [](const MenuItem& i) { return i.Usable() && i.checked; });
        if (at == items_.end()) at = std::ranges::find_if(items_, &MenuItem::Usable);
        panel.hot = at == items_.end() ? -1 : static_cast<int>(at - items_.begin());
    }
    // `back`: with Shift, for Tab.
    Result Key(WPARAM key, bool back = false) {
        if (key == VK_TAB) key = back ? VK_UP : VK_DOWN;
        MenuPanel& panel = panels_[static_cast<size_t>(level_)];
        const MenuItems& items = ItemsOf(panel.path);
        const int count = static_cast<int>(items.size());
        pending_ = {};
        auto go = [&](int row, int by) {   // the next usable row, going round
            for (int n = 0; n < count; ++n, row += by) {
                row = (row + count) % count;
                if (items[static_cast<size_t>(row)].Usable()) {
                    if (row != panel.hot) CloseBelow(level_);
                    panel.hot = row;
                    return;
                }
            }
        };
        switch (key) {
            case VK_DOWN: go(panel.hot + 1, 1); break;
            case VK_UP: go(panel.hot < 0 ? count - 1 : panel.hot - 1, -1); break;
            case VK_HOME: go(0, 1); break;
            case VK_END: go(count - 1, -1); break;
            case VK_RIGHT:
                if (panel.hot >= 0 && !items[static_cast<size_t>(panel.hot)].sub.empty()) return Pick(level_, panel.hot, true);
                break;
            case VK_RETURN:
            case VK_SPACE:
                if (panel.hot >= 0) return Pick(level_, panel.hot, true);
                break;
            case VK_ESCAPE:
                if (level_ == 0) return {.close = true};
                [[fallthrough]];
            case VK_LEFT:
                if (level_ > 0) CloseBelow(--level_);
                break;
            default:   // a letter: the next row that starts with it
                for (int n = 1; n <= count; ++n) {
                    const int row = (std::max(panel.hot, -1) + n) % count;
                    const MenuItem& item = items[static_cast<size_t>(row)];
                    if (item.Usable() && !item.label.empty() && towupper(item.label[0]) == static_cast<wint_t>(key)) {
                        go(row, 1);
                        break;
                    }
                }
        }
        return {};
    }

    // Opens or closes the submenu the pointer has settled on, and forgets panels that have gone.
    void Step(double now) {
        if (pending_.level >= 0 && now >= pending_.at) {
            const Pending want = std::exchange(pending_, {});
            CloseBelow(want.level);
            if (want.row >= 0) OpenSub(want.level, want.row);
        }
        for (MenuPanel& panel : panels_) {
            if (panel.leaving && panel.goneAt == 0.0) panel.goneAt = now + kLeaveTime / SpeedSet();
        }
        std::erase_if(panels_, [&](const MenuPanel& panel) { return panel.leaving && now >= panel.goneAt; });
    }
    bool Lit(const MenuPanel& panel, int row) const {
        return row == panel.hot || (!panel.leaving && row == OpenRow(static_cast<int>(&panel - panels_.data())));
    }

   private:
    static bool Inside(const Box& b, D2D1_POINT_2F p) { return p.x >= b.left && p.x < b.right && p.y >= b.top && p.y < b.bottom; }
    // If rows would come or go, the ones that are still there are found by their label.
    static void Renew(MenuItems& items, const MenuItems& now) {
        const bool same = std::ranges::equal(items, now, {}, &MenuItem::line, &MenuItem::line);
        for (size_t i = 0; i < items.size(); ++i) {
            const auto to = same ? now.begin() + static_cast<ptrdiff_t>(i) : std::ranges::find(now, items[i].label, &MenuItem::label);
            if (items[i].line || to == now.end()) continue;
            MenuItems sub = std::move(items[i].sub);
            Renew(sub, to->sub);
            items[i] = *to;
            items[i].sub = std::move(sub);
        }
    }
    // Of the longest that it can say there: what can be picked in its submenu. A longer one than the room fades out.
    float DetailWidth(const MenuItem& item) const {
        float w = measure_(item.detail);
        if (!item.fitsDetail && std::ranges::contains(item.sub, item.detail, &MenuItem::label)) {
            for (const MenuItem& other : item.sub) if (other.choice) w = std::max(w, measure_(other.label));
        }
        return std::min(w, kMaxDetailW * scale_);
    }
    float HeightOf(const MenuItem& item) const { return (item.line ? kLineH : kRowH) * scale_; }
    D2D1_SIZE_F SizeOf(const MenuItems& items) const {
        float w = kMinW * scale_, h = 2.0f * kPadY * scale_;
        for (const MenuItem& item : items) {
            h += HeightOf(item);
            if (item.line) continue;
            float row = (kTextL + IconRoom(items) + TickRoom(item) + kTextR) * scale_ + measure_(item.label);
            if (!item.detail.empty()) row += kDetailGap * scale_ + DetailWidth(item);
            if (!item.sub.empty()) row += kChevronW * scale_;
            w = std::max(w, row);
        }
        return {std::ceil(std::min(w, kMaxW * scale_)), std::ceil(h)};
    }
    // Moved, if need be, to lie on the screen.
    Box Within(const Box& b) const {
        const float x = std::max(work_.left - b.left, std::min(0.0f, work_.right - b.right));
        const float y = std::max(work_.top - b.top, std::min(0.0f, work_.bottom - b.bottom));
        return b.Moved(x, y);
    }
    // How far the menu and its submenus go, all to one side.
    float Span(const MenuItems& items) const {
        float beyond = 0.0f;
        for (const MenuItem& item : items) if (!item.sub.empty()) beyond = std::max(beyond, kGap * scale_ + Span(item.sub));
        return SizeOf(items).width + beyond;
    }
    // A submenu: beside its row, on the side its parent went if there is room. The other side is better if the submenus
    // that come after it only fit there.
    MenuPanel Beside(const MenuPanel& parent, int row, const MenuItems& items) const {
        const D2D1_SIZE_F size = SizeOf(items);
        const float gap = kGap * scale_;
        const float span = Span(items);
        const auto fits = [&](bool right, float width) { return right ? parent.box.right + gap + width <= work_.right : parent.box.left - gap - width >= work_.left; };
        const bool onward = parent.dir > 0.0f;
        const bool goRight = fits(onward, span) ? onward : fits(!onward, span) ? !onward : fits(onward, size.width) ? onward : fits(!onward, size.width) ? !onward : true;
        const float x = goRight ? parent.box.right + gap : parent.box.left - gap - size.width;
        const float y = RowBox(parent, row).top - kPadY * scale_;
        MenuPanel panel;
        panel.path = parent.path;
        panel.path.push_back(row);
        panel.box = Within(Box{x, y, x + size.width, y + size.height});
        panel.dir = goRight ? 1.0f : -1.0f;
        return panel;
    }
    void AddReach(const MenuItems& items, const MenuPanel& panel, Box& all) const {
        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            const MenuItems& sub = items[static_cast<size_t>(i)].sub;
            if (sub.empty()) continue;
            const MenuPanel child = Beside(panel, i, sub);
            all = {std::min(all.left, child.box.left), std::min(all.top, child.box.top),
                   std::max(all.right, child.box.right), std::max(all.bottom, child.box.bottom)};
            AddReach(sub, child, all);
        }
    }
    void AddPanel(std::vector<int> path, const Box& box, float dir) {
        MenuPanel panel;
        panel.id = nextId_++;
        panel.path = std::move(path);
        panel.box = box;
        panel.dir = dir;
        panels_.push_back(std::move(panel));
    }

    // Panels on their way out come after the ones that are open.
    int Deepest() const {
        int last = 0;
        while (last + 1 < static_cast<int>(panels_.size()) && !panels_[static_cast<size_t>(last) + 1].leaving) ++last;
        return last;
    }
    int OpenRow(int level) const { return level < Deepest() ? panels_[static_cast<size_t>(level) + 1].path.back() : -1; }
    void LightTheWay(int level) {
        for (int l = 0; l < level; ++l) panels_[static_cast<size_t>(l)].hot = OpenRow(l);
    }
    void CloseBelow(int level) {
        for (size_t l = static_cast<size_t>(level) + 1; l < panels_.size(); ++l) panels_[l].leaving = true;   // Step says until when
    }
    void OpenSub(int level, int row) {
        const MenuPanel& parent = panels_[static_cast<size_t>(level)];
        const MenuItems& sub = ItemsOf(parent.path)[static_cast<size_t>(row)].sub;
        if (sub.empty() || OpenRow(level) == row) return;
        CloseBelow(level);
        MenuPanel panel = Beside(parent, row, sub);
        panel.id = nextId_++;
        // Coming back before it had gone: it carries on from where it was.
        for (size_t l = static_cast<size_t>(level) + 1; l < panels_.size(); ++l) {
            if (panels_[l].path == panel.path) {
                panel = std::move(panels_[l]);
                panel.leaving = false;
                panel.goneAt = 0.0;
                panel.hot = -1;
                panels_.erase(panels_.begin() + static_cast<ptrdiff_t>(l));
                break;
            }
        }
        panels_.insert(panels_.begin() + level + 1, std::move(panel));
    }
    Result Pick(int level, int row, bool withKeys) {
        const MenuItem& item = ItemsOf(panels_[static_cast<size_t>(level)].path)[static_cast<size_t>(row)];
        if (item.sub.empty()) return {.chosen = &item};
        pending_ = {};
        OpenSub(level, row);
        if (withKeys) {
            level_ = level + 1;
            MenuPanel& panel = panels_[static_cast<size_t>(level_)];
            const auto first = std::ranges::find_if(item.sub, &MenuItem::Usable);
            panel.hot = first == item.sub.end() ? -1 : static_cast<int>(first - item.sub.begin());
        }
        return {};
    }

    struct Pending { int level = -1, row = -1; double at = 0.0; };
    MenuItems items_;
    std::vector<MenuPanel> panels_;
    Pending pending_;
    Box work_;
    D2D1_POINT_2F at_{}, pointer_{};
    float scale_ = 1.0f;
    int level_ = 0;   // the panel the keys work in
    int nextId_ = 1;
    std::function<float(const std::wstring&)> measure_;
};

// Shows a menu at a point on the screen (menu_window.cpp). `build` is called again after an item that stays, so the
// labels keep up; `closed` once the menu begins to close.
void OpenMenu(POINT at, std::function<MenuItems()> build, std::function<void()> closed = {});
