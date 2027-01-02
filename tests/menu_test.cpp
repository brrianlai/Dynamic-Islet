// Tests for the island's own menu: where panels go, and the pointer and keys in them (see build/build.py --test).

const Box kScreen{0.0f, 0.0f, 1000.0f, 800.0f};
float Wide(const std::wstring& s) { return static_cast<float>(s.size()) * 7.0f; }
MenuItems Sample() {
    MenuItems deep = {{.label = L"Ten"}, {.label = L"Twenty"}};
    return {{.label = L"Alpha"}, {.label = L"Beta", .enabled = false}, MenuLine(),
            {.label = L"Gamma", .sub = {{.label = L"Header", .enabled = false}, {.label = L"One"}, {.label = L"Deep", .sub = deep}}},
            {.label = L"Delta", .sub = {{.label = L"Two"}}}, {.label = L"Again"}};
}
Menu Opened(float x, float y) {
    Menu menu;
    menu.Open(Sample(), {x, y}, kScreen, 1.0f, Wide);
    return menu;
}
D2D1_POINT_2F Row(const Menu& menu, int level, int row) { return menu.RowBox(menu.Panels()[size_t(level)], row).Center(); }
int Open(const Menu& menu) {
    return static_cast<int>(std::count_if(menu.Panels().begin(), menu.Panels().end(), [](const MenuPanel& p) { return !p.leaving; }));
}
void Settle(Menu& menu, double now) {
    menu.Step(now);
    menu.Step(now + 1.0);
}
bool On(const Box& b) { return b.left >= kScreen.left && b.top >= kScreen.top && b.right <= kScreen.right && b.bottom <= kScreen.bottom; }

void PanelsStayOnTheScreen() {
    for (const D2D1_POINT_2F at : {D2D1_POINT_2F{100, 100}, {990, 10}, {10, 790}, {990, 790}, {500, 400}}) {
        Menu menu = Opened(at.x, at.y);
        CHECK(On(menu.Panels()[0].box) && On(menu.Reach()));
        menu.Click(Row(menu, 0, 3));
        menu.Click(Row(menu, 1, 2));
        CHECK(Open(menu) == 3);
        for (const MenuPanel& p : menu.Panels()) {
            CHECK(On(p.box));
            const Box all = menu.Reach();
            CHECK(p.box.left >= all.left && p.box.right <= all.right && p.box.top >= all.top && p.box.bottom <= all.bottom);
        }
        CHECK(menu.Panels()[1].dir == (at.x > 400 ? -1.0f : 1.0f));   // from the middle, only one of the two would fit at the right
        CHECK(menu.Panels()[1].box.right <= menu.Panels()[0].box.left || menu.Panels()[1].box.left >= menu.Panels()[0].box.right);
    }
}
// Six rows and two lines, as in the right-click menu over the player: no taller than the open island.
void TheMenuIsCompact() {
    Menu menu;
    menu.Open({{.label = L"A"}, {.label = L"B"}, {.label = L"C"}, MenuLine(), {.label = L"D"}, {.label = L"E"}, MenuLine(), {.label = L"F"}},
              {100, 100}, kScreen, 1.0f, Wide);
    CHECK(menu.Panels()[0].box.H() == 190.0f);
}
// An icon makes room for itself in every row of its menu, and in no other.
void IconsMakeRoom() {
    const std::wstring label(30, L'a');
    Menu plain, pictured;
    plain.Open({{.label = label}, {.label = L"B"}}, {100, 100}, kScreen, 1.0f, Wide);
    pictured.Open({{.label = label}, {.label = L"B", .icon = "M 0 0 Z", .sub = {{.label = label}}}}, {100, 100}, kScreen, 1.0f, Wide);
    CHECK(pictured.Panels()[0].box.W() >= plain.Panels()[0].box.W() + Menu::kIconW);
    CHECK(Menu::IconRoom(pictured.ItemsOf({1})) == 0.0f);
}
void HoveringOpensASubmenu() {
    Menu menu = Opened(100, 100);
    menu.PointerMoved(Row(menu, 0, 3), 1.0);
    menu.Step(1.05);
    CHECK(Open(menu) == 1);   // not at once
    menu.Step(1.2);
    CHECK(Open(menu) == 2);
    // On to the submenu, cutting across the row below: it stays.
    D2D1_POINT_2F p = Row(menu, 0, 3);
    menu.PointerMoved({p.x + 40.0f, p.y + Menu::kRowH}, 1.3);
    menu.Step(1.5);
    CHECK(menu.Panels()[1].path.back() == 3 && Open(menu) == 2);
    menu.PointerMoved(Row(menu, 1, 1), 1.55);
    menu.Step(5.0);
    CHECK(Open(menu) == 2 && menu.Panels()[0].hot == 3 && menu.Panels()[1].hot == 1);
    // Resting on another row with a submenu swaps them, on one without closes it.
    menu.PointerMoved(Row(menu, 0, 4), 6.0);
    Settle(menu, 6.5);
    CHECK(Open(menu) == 2 && menu.Panels()[1].path.back() == 4);
    menu.PointerMoved(Row(menu, 0, 0), 7.0);
    Settle(menu, 7.5);
    CHECK(menu.Panels().size() == 1);
}
void ASubmenuCanComeBack() {
    Menu menu = Opened(100, 100);
    menu.Click(Row(menu, 0, 3));
    const int id = menu.Panels()[1].id;
    CHECK(menu.Lit(menu.Panels()[0], 3));
    menu.Click(Row(menu, 0, 4));   // the other one, and back before the first has gone
    menu.Step(1.0);
    CHECK(menu.Panels().size() == 3 && menu.Panels()[1].id != id);
    menu.Click(Row(menu, 0, 3));
    menu.Step(1.1);
    CHECK(menu.Panels()[1].id == id && !menu.Panels()[1].leaving && menu.Panels()[2].leaving);
    menu.Step(1.5);
    CHECK(menu.Panels().size() == 2);
}
// The test menu slows down the island, not the menu. The setting is for both.
void TheTestSpeedIsNotForTheMenu() {
    const auto goes = [] {   // seconds until a submenu that was left has gone
        Menu menu = Opened(100, 100);
        menu.Click(Row(menu, 0, 3));
        menu.Click(Row(menu, 0, 4));
        menu.Step(1.0);
        double now = 1.0;
        while (menu.Panels().size() > 2 && now < 20.0) menu.Step(now += 0.01);
        return now - 1.0;
    };
    const double usual = goes();
    g_testSpeed = 0.1f;
    CHECK(goes() == usual && MotionSpeed() < 0.2f);
    g_motionSpeed = 0.5f;
    CHECK(std::fabs(goes() - 2.0 * usual) < 0.03);
    g_testSpeed = g_motionSpeed = 1.0f;
}
void ClicksChooseOrClose() {
    Menu menu = Opened(100, 100);
    CHECK(menu.Click(Row(menu, 0, 0)).chosen->label == L"Alpha");
    const Menu::Result off = menu.Click(Row(menu, 0, 1)), rule = menu.Click(Row(menu, 0, 2));
    CHECK(!off.chosen && !off.close && !rule.chosen && !rule.close);
    CHECK(menu.Click({900, 700}).close);
}
void TheKeysGoEverywhere() {
    Menu menu = Opened(100, 100);
    menu.Key(VK_DOWN);
    CHECK(menu.Panels()[0].hot == 0);
    menu.Key(VK_DOWN);
    CHECK(menu.Panels()[0].hot == 3);   // past the gray row and the rule
    menu.Key(VK_RIGHT);
    CHECK(Open(menu) == 2 && menu.Panels()[1].hot == 1);
    menu.Key(VK_DOWN);
    menu.Key(VK_RETURN);
    CHECK(Open(menu) == 3);
    CHECK(menu.Key(VK_RETURN).chosen->label == L"Ten");
    menu.Key(VK_ESCAPE);
    CHECK(Open(menu) == 2);
    menu.Key(VK_LEFT);
    CHECK(Open(menu) == 1);
    menu.Key(VK_UP);
    menu.Key(VK_UP);
    CHECK(menu.Panels()[0].hot == 5);   // round to the end
    menu.Key('A');
    CHECK(menu.Panels()[0].hot == 0);
    menu.Key('A');
    CHECK(menu.Panels()[0].hot == 5);
    CHECK(menu.Key(VK_ESCAPE).close);
}
// Tab goes through it like the arrow down. Opened with a key it begins on what is ticked, or else on the first row.
void TabGoesThroughAMenu() {
    Menu menu = Opened(100, 100);
    menu.Begin();
    CHECK(menu.Panels()[0].hot == 0);
    menu.Key(VK_TAB);
    CHECK(menu.Panels()[0].hot == 3);
    menu.Key(VK_TAB, true);
    CHECK(menu.Panels()[0].hot == 0);
    menu.Key(VK_TAB, true);
    CHECK(menu.Panels()[0].hot == 5);
    MenuItems ticked = {{.label = L"Never"}, {.label = L"Daily", .checked = true}};
    menu.Open(ticked, {100, 100}, {0, 0, 1000, 800}, 1.0f, [](const std::wstring& s) { return 7.0f * static_cast<float>(s.size()); });
    CHECK(menu.Panels()[0].hot == -1);
    menu.Begin();
    CHECK(menu.Panels()[0].hot == 1);
}
void NewLabelsKeepItOpen() {
    Menu menu = Opened(100, 100);
    menu.Click(Row(menu, 0, 3));
    MenuItems next = Sample();
    next[3].sub[1].label = L"Changed";
    menu.Refresh(next);
    CHECK(Open(menu) == 2 && menu.ItemsOf({3})[1].label == L"Changed");
    next.pop_back();   // no rows come or go, but those that are still there keep up
    next[0].checked = true;
    next[3].sub.erase(next[3].sub.begin());
    next[3].sub[0].enabled = false;
    next[3].sub[0].label = L"One";
    menu.PointerMoved(Row(menu, 1, 2), 1.0);
    menu.Refresh(next);
    CHECK(menu.ItemsOf({}).size() == 6 && menu.ItemsOf({})[0].checked && menu.ItemsOf({3}).size() == 3 && menu.Panels()[1].hot == 2);
    next = Sample();
    next[3].sub[2] = {.label = L"Deep", .enabled = false};
    menu.Refresh(next);
    CHECK(menu.Panels()[1].hot == -1);   // it can't be picked any more
}
// A menu is wide enough from the start for a tick that may come, and for what can be picked.
void WhatIsPickedFits() {
    const auto width = [](MenuItems items) {
        Menu menu;
        menu.Open(std::move(items), {100, 100}, kScreen, 1.0f, Wide);
        return menu.Panels()[0].box.W();
    };
    const std::wstring label(24, L'a');
    CHECK(width({MenuChoice(label, false, {})}) == width({MenuChoice(label, true, {})}) && width({MenuChoice(label, false, {})}) == width({{.label = label}}) + Menu::kTickW);
    const MenuItems both = {MenuChoice(L"Off", true, {}), MenuChoice(L"Collapsed island", false, {})};
    CHECK(width({{.label = label, .detail = L"Off", .sub = both}}) == width({{.label = label, .detail = L"Collapsed island", .sub = both}}));
    // A device row goes by the one in use, and a long name stops widening it.
    CHECK(width({{.label = label, .detail = L"Off", .sub = both, .fitsDetail = true}}) < width({{.label = label, .detail = L"Off", .sub = both}}));
    CHECK(width({{.label = L"a", .detail = std::wstring(30, L'a'), .fitsDetail = true}}) == width({{.label = L"a", .detail = std::wstring(60, L'a'), .fitsDetail = true}}));
    const Menu::Result result = [&] {
        static Menu menu;
        menu.Open(both, {100, 100}, kScreen, 1.0f, Wide);
        return menu.Click(Row(menu, 0, 1));
    }();
    CHECK(result.chosen && result.chosen->stays && !result.close);
}
// A submenu goes to the side where all that comes after it fits as well.
void SubmenusLookAhead() {
    const MenuItems inner = {{.label = L"Size", .sub = {{.label = L"100%"}}}};
    const MenuItems items = {{.label = L"Alone", .sub = {{.label = L"One"}}}, {.label = L"Appearance", .sub = inner}};
    const auto opened = [&](float x, int row) {
        Menu menu;
        menu.Open(items, {x, 100}, kScreen, 1.0f, Wide);
        menu.Click(Row(menu, 0, row));
        if (row == 1) menu.Click(Row(menu, 1, 0));
        for (const MenuPanel& p : menu.Panels()) CHECK(On(p.box));
        return menu;
    };
    const Menu one = opened(500.0f, 0), two = opened(500.0f, 1);   // 176 wide each: one more fits at the right, but not two
    CHECK(one.Panels()[1].dir == 1.0f);
    CHECK(two.Panels()[1].dir == -1.0f && two.Panels()[2].dir == -1.0f && two.Panels()[2].box.right <= two.Panels()[1].box.left);
    CHECK(opened(100.0f, 1).Panels()[2].dir == 1.0f);
}

// At 150%, 40 rows are taller than the screen: the rest is scrolled to, with the wheel or the keys.
void ALongMenuScrolls() {
    MenuItems many;
    for (int i = 0; i < 40; ++i) many.push_back({.label = std::format(L"Row {}", i), .sub = i % 20 == 19 ? MenuItems{{.label = L"One"}, {.label = L"Two"}} : MenuItems()});
    Menu menu;
    menu.Open({{.label = L"Short"}, {.label = L"Long", .sub = many}}, {100, 400}, kScreen, 1.5f, Wide);
    menu.Key(VK_END), menu.Key(VK_RETURN);
    const auto list = [&]() -> const MenuPanel& { return menu.Panels()[1]; };
    const auto whole = [&](int row) { const Box b = menu.RowBox(list(), row); return b.top >= list().box.top && b.bottom <= list().box.bottom; };
    CHECK(On(list().box) && On(menu.Reach()) && list().most > 800.0f && menu.Panels()[0].most == 0.0f);
    CHECK(list().hot == 0 && whole(0) && !whole(39));
    for (int i = 1; i < 40; ++i) {
        menu.Key(VK_DOWN);
        CHECK(list().hot == i && whole(i));
    }
    menu.Key(VK_RIGHT);
    CHECK(Open(menu) == 3 && On(menu.Panels()[2].box) && menu.Panels()[2].box.bottom <= menu.Reach().bottom);
    menu.Key(VK_LEFT), menu.Key(VK_DOWN);
    CHECK(list().hot == 0 && whole(0) && list().scroll == 0.0f);
    menu.Key(VK_UP);
    CHECK(list().hot == 39 && whole(39) && list().scroll == list().most);
    // The wheel lights what comes under the pointer, and ends at the ends.
    const D2D1_POINT_2F middle = list().box.Center();
    double now = 1.0;
    const auto rest = [&] { menu.Step(now += 2.0); };
    menu.Step(now);
    menu.Wheel(middle, 100.0f, now), rest();
    const int top = list().hot;
    CHECK(list().scroll == 0.0f && top > 0);
    menu.Wheel(middle, -1.0f, now), rest();
    CHECK(list().hot == top + 2);
    menu.Wheel(middle, -100.0f, now), rest();
    CHECK(list().scroll == list().most && menu.Click(middle, now).chosen == &menu.ItemsOf(list().path)[static_cast<size_t>(list().hot)]);
    // Nothing is clicked past the edge, where rows are cut off.
    CHECK(menu.At({middle.x, list().box.top + 2.0f}, now).row == -1);
    // A short one stays as it is.
    const float before = menu.Panels()[0].scroll;
    menu.Wheel(Row(menu, 0, 0), -3.0f, now);
    CHECK(menu.Panels()[0].scroll == before);
}
// The rows take a moment to get there. What is clicked and lit meanwhile is the one that is seen under the pointer.
void AClickWhileItScrollsIsForTheRowItIsOn() {
    MenuItems many;
    for (int i = 0; i < 80; ++i) many.push_back({.label = std::format(L"Row {}", i)});
    const auto scrolled = [&] {
        Menu menu;
        menu.Open(many, {100, 100}, kScreen, 1.0f, Wide);
        menu.Step(1.0);
        return menu;
    };
    Menu menu = scrolled();
    const MenuPanel& list = menu.Panels()[0];
    const D2D1_POINT_2F middle = list.box.Center();
    const int first = menu.At(middle, 1.0).row;
    menu.Wheel(middle, -3.0f, 1.0);
    CHECK(list.scroll == 6.0f * Menu::kRowH && list.hot == first && menu.Click(middle, 1.0).chosen == &menu.ItemsOf({})[static_cast<size_t>(first)]);
    // As the same spring has it, step by step, also when the wheel turns on halfway.
    SpringFloat spring = 0.0f;
    int last = first;
    for (double now = 1.0; now < 3.0; now += 0.004) {
        if (std::fabs(now - 1.1) < 0.002) menu.Wheel(middle, -2.0f, now);
        menu.Step(now);
        CHECK(std::fabs(list.scroll + list.StillToScroll(now) - spring) < 2.0f);
        CHECK(list.hot == menu.At(middle, now).row && list.hot >= last);
        last = list.hot;
        spring.Step(list.scroll, 0.004f, MenuPanel::kScroll.response, MenuPanel::kScroll.damping);
    }
    CHECK(last == first + 10);
    // The keys light another row, and the pointer doesn't take that back.
    menu.Wheel(middle, 1.0f, 3.0);
    menu.Key(VK_HOME, false, 3.05);
    menu.Step(3.1);
    CHECK(list.hot == 0);
    g_reduceMotion = true;   // it is there at once
    Menu still = scrolled();
    still.Wheel(middle, -3.0f, 1.0);
    CHECK(still.At(middle, 1.0).row == first + 6);
    g_reduceMotion = false;
}

int main() {
    PanelsStayOnTheScreen();
    TheMenuIsCompact();
    IconsMakeRoom();
    HoveringOpensASubmenu();
    ASubmenuCanComeBack();
    TheTestSpeedIsNotForTheMenu();
    ClicksChooseOrClose();
    TheKeysGoEverywhere();
    TabGoesThroughAMenu();
    NewLabelsKeepItOpen();
    WhatIsPickedFits();
    SubmenusLookAhead();
    ALongMenuScrolls();
    AClickWhileItScrollsIsForTheRowItIsOn();
    if (!g_failures) std::printf("all menu tests passed\n");
    return g_failures ? 1 : 0;
}
