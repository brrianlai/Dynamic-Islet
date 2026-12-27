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
        CHECK(menu.Panels()[1].dir == (at.x > 900 ? -1.0f : 1.0f));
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
    next.pop_back();
    menu.Refresh(next);
    CHECK(menu.ItemsOf({}).size() == 6);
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
    if (!g_failures) std::printf("all menu tests passed\n");
    return g_failures ? 1 : 0;
}
