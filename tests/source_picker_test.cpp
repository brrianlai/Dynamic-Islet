// Tests for src/media/source_picker.cpp (see build/build.py --test).

const std::wstring A = L"A", B = L"B", C = L"C", kNone;

void NothingPlayedYetIsLeftToWindows() {
    Media::SourcePicker p;
    p.Observe({{A, false}, {B, false}}, A, 0);
    CHECK(p.Choose(kNone) == kNone);
}
void TheNewestStartIsShown() {
    Media::SourcePicker p;
    p.Observe({{A, true}}, A, 0);
    CHECK(p.Choose(kNone) == A);
    p.Observe({{A, true}, {B, true}}, A, 10);
    CHECK(p.Choose(kNone) == B);
}
void StoppingTheShownSourceKeepsIt() {
    Media::SourcePicker p;
    p.Observe({{A, true}}, A, 0);
    p.Observe({{A, true}, {B, true}}, B, 10);
    p.Choose(kNone);
    for (double t = 20; t < 4000; t += 500) {
        p.Observe({{A, true}, {B, false}}, A, t);
        CHECK(p.Choose(kNone) == B);
    }
    p.Observe({{A, true}, {B, true}}, A, 5000);
    CHECK(p.Choose(kNone) == B);
}
void ANewStartMovesOnFromAStoppedSource() {
    Media::SourcePicker p;
    p.Observe({{A, false}, {B, true}}, B, 0);
    p.Choose(kNone);
    p.Observe({{A, false}, {B, false}}, B, 10);
    CHECK(p.Choose(kNone) == B);
    p.Observe({{A, true}, {B, false}}, A, 20);
    CHECK(p.Choose(kNone) == A);
}
void APausedSourceKeepsItsTimeWhenItIsShownAgain() {
    Media::SourcePicker p;
    p.Observe({{A, true}}, A, 0);
    p.Observe({{A, false}, {B, true}}, B, 10);
    p.Observe({{A, false}, {B, true}}, B, 500);
    CHECK(p.IdleSince(A) == 10 && p.IdleSince(B) == -1);
    p.Observe({{A, false}}, A, 600);
    CHECK(p.Choose(kNone) == A && p.IdleSince(A) == 10);
}
void PickingAPausedSourceStartsItsTimeAnew() {
    Media::SourcePicker p;
    p.Observe({{A, false}, {B, true}}, B, 0);
    p.Restart(A, 500);
    p.Restart(B, 500);
    CHECK(p.IdleSince(A) == 500 && p.IdleSince(B) == -1);
}
void ClosingTheShownSourcePrefersOneThatPlays() {
    Media::SourcePicker p;
    p.Observe({{A, true}}, A, 0);
    p.Observe({{A, true}, {C, true}}, C, 10);
    p.Observe({{A, true}, {C, false}}, C, 20);
    p.Observe({{A, true}, {C, false}, {B, true}}, B, 30);
    CHECK(p.Choose(kNone) == B);
    p.Observe({{A, true}, {C, false}}, A, 40);
    CHECK(p.Choose(kNone) == A);
}
void AGapBetweenSongsIsNotAStart() {
    Media::SourcePicker p;
    p.Observe({{A, true}}, A, 0);
    p.Observe({{A, true}, {B, true}}, B, 10);
    CHECK(p.Choose(kNone) == B);
    p.Observe({{A, false}, {B, true}}, B, 20);
    p.Observe({{A, true}, {B, true}}, B, 20.5);
    CHECK(p.Choose(kNone) == B);
    p.Observe({{A, false}, {B, true}}, B, 30);
    p.Observe({{A, true}, {B, true}}, B, 40);
    CHECK(p.Choose(kNone) == A);
}
void APickHoldsUntilSomethingStarts() {
    Media::SourcePicker p;
    p.Observe({{A, true}}, A, 0);
    p.Observe({{A, true}, {B, true}}, B, 10);
    p.Choose(kNone);
    p.Pick(A);
    CHECK(p.Choose(B) == A);   // over a lock too
    p.Observe({{A, false}, {B, true}}, B, 20);
    CHECK(p.Choose(kNone) == A);
    p.Observe({{A, false}, {B, true}, {C, true}}, C, 30);
    CHECK(p.Choose(kNone) == C);
}
void ALockWinsUntilItsAppCloses() {
    Media::SourcePicker p;
    p.Observe({{A, true}}, A, 0);
    p.Observe({{A, true}, {B, true}}, B, 10);
    CHECK(p.Choose(A) == A);
    p.Observe({{B, true}}, B, 20);
    CHECK(p.Choose(A) == B);
}
void BackToAutoChoosesAfresh() {
    Media::SourcePicker p;
    p.Observe({{A, true}}, A, 0);
    p.Observe({{A, true}, {B, true}}, B, 10);
    CHECK(p.Choose(A) == A);
    p.Pick(kNone);
    CHECK(p.Choose(kNone) == B);
}
void StartingTogetherWindowsCurrentWins() {
    Media::SourcePicker p;
    p.Observe({{A, true}, {B, true}, {C, true}}, B, 0);
    CHECK(p.Choose(kNone) == B);
}
void PlacesAreKept() {
    Media::SourcePicker p;
    p.Observe({{A, false}, {B, false}}, A, 0);
    p.Observe({{C, true}, {B, false}, {A, false}}, C, 1);
    CHECK(p.Sources().size() == 3 && p.Sources()[0].aumid == A && p.Sources()[1].aumid == B && p.Sources()[2].aumid == C);
}

int main() {
    NothingPlayedYetIsLeftToWindows();
    TheNewestStartIsShown();
    StoppingTheShownSourceKeepsIt();
    ANewStartMovesOnFromAStoppedSource();
    APausedSourceKeepsItsTimeWhenItIsShownAgain();
    PickingAPausedSourceStartsItsTimeAnew();
    ClosingTheShownSourcePrefersOneThatPlays();
    AGapBetweenSongsIsNotAStart();
    APickHoldsUntilSomethingStarts();
    ALockWinsUntilItsAppCloses();
    BackToAutoChoosesAfresh();
    StartingTogetherWindowsCurrentWins();
    PlacesAreKept();
    std::printf(g_failures ? "%d check(s) failed\n" : "all source picker tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
