// Tests for src/render/cover_stack.cpp (see build/build.py --test).
int g_failures = 0;
#define CHECK(cond) \
    do { if (!(cond)) { ++g_failures; std::printf("  FAILED %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)

std::vector<uint64_t> Ids(const CoverStack& s) {
    std::vector<uint64_t> ids;
    for (const auto& l : s.Layers()) ids.push_back(l.id);
    return ids;
}
using V = std::vector<uint64_t>;

void TheOldCoverStaysUnderTheNewOne() {
    CoverStack s;
    CHECK(!s.Show(1, 0.0));
    CHECK(s.Show(2, 10.0));
    CHECK((Ids(s) == V{1, 2}));
    CHECK(!s.Show(2, 11.0));
    CHECK((Ids(s) == V{2}));
}
// The flicker: a poll without a cover between the two used to show the icon, then the old cover again.
void ALateCoverShowsNothingInBetween() {
    CoverStack s;
    s.Show(1, 0.0);
    for (double t = 10.0; t < 10.5; t += 0.01) {
        CHECK(s.Show(0, t));
        CHECK((Ids(s) == V{1}));
    }
    s.Show(2, 10.5);
    CHECK((Ids(s) == V{1, 2}));
}
void ASongWithoutACoverGetsTheIcon() {
    CoverStack s;
    s.Show(1, 0.0);
    s.Show(0, 10.0);
    s.Show(0, 10.9);
    CHECK((Ids(s) == V{1, 0}));
    s.Show(2, 11.0);   // and a cover that comes later still goes over it, never back to the old one
    CHECK((Ids(s) == V{1, 0, 2}));
    CHECK(!s.Show(2, 12.0));
    CHECK((Ids(s) == V{2}));
}
void QuickClicksPileUpButNotForever() {
    CoverStack s;
    s.Show(1, 0.0);
    for (int i = 0; i < 20; ++i) s.Show(1 + (i + 1) % 2, 10.0 + i * 0.05);
    CHECK(s.Layers().size() <= CoverStack::kMaxLayers);
    CHECK(s.Layers().back().id == 1);
}

int main() {
    TheOldCoverStaysUnderTheNewOne();
    ALateCoverShowsNothingInBetween();
    ASongWithoutACoverGetsTheIcon();
    QuickClicksPileUpButNotForever();
    std::printf(g_failures ? "%d check(s) failed\n" : "all cover tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
