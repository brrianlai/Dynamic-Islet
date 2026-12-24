// Tests for src/core/part.cpp (see build/build.py --test).
int g_failures = 0;
#define CHECK(cond) \
    do { if (!(cond)) { ++g_failures; std::printf("  FAILED %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)

struct Song { std::wstring title; };

void AReaderKeepsWhatItHas() {
    Part<Song> a;
    a.Edit().title = L"one";
    a.Seal();
    const Part<Song> seen = a;            // what a reader holds
    a.Edit().title = L"two";
    CHECK(seen->title == L"one");
    CHECK(a->title == L"two");
    const Song* mine = &*a;
    a.Edit().title = L"three";
    CHECK(&*a == mine);                   // one copy per publish
}
void ACopyNeverWritesToTheOriginal() {
    Part<Song> a;
    a.Edit().title = L"one";
    Part<Song> b = a;                     // even without Seal()
    b.Edit().title = L"two";
    CHECK(a->title == L"one");
    b = a;
    b.Edit().title = L"three";
    CHECK(a->title == L"one");
}
void AnUntouchedPartIsShared() {
    Part<Song> a;
    a.Seal();
    const Part<Song> seen = a;
    CHECK(&*seen == &*a);
    a.Set({L"new"});
    CHECK(seen->title.empty() && a->title == L"new");
}

int main() {
    AReaderKeepsWhatItHas();
    ACopyNeverWritesToTheOriginal();
    AnUntouchedPartIsShared();
    std::printf(g_failures ? "%d check(s) failed\n" : "all part tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
