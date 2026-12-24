// Tests for src/media/covers.cpp (see build/build.py --test).
int g_failures = 0;
#define CHECK(cond) \
    do { if (!(cond)) { ++g_failures; std::printf("  FAILED %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)

using Bytes = std::vector<uint8_t>;
int g_decoded = 0;
// The first byte is the picture's number; 0 can't be read.
PixelsRef Decode(const Bytes& bytes) {
    if (bytes[0] == 0) return {};
    ++g_decoded;
    return PixelsRef(BitmapPixels{.bgra = {0, 0, 0, 255}, .width = 1, .height = 1, .generation = bytes[0]});
}

// A player looked at again and again, as the media task does.
struct Player {
    Media::SongCover cover{Decode};
    Media::State last;
    // Seconds until the next look, as the task would wait for it.
    double Look(const wchar_t* app, const wchar_t* title, const Bytes& bytes, double now, bool playing = true) {
        Media::State next{.available = true, .playing = {playing}, .title = title, .sourceAppUserModelId = app};
        cover.Follow(next, last, now);
        if (cover.Due(now)) cover.Take(next, bytes, now);
        last = next;
        return cover.NextLook(last, now);
    }
    uint64_t Shown() const { return last.artGeneration; }
};

void ALateCoverIsWaitedFor() {
    Player p;
    CHECK(p.Look(L"a", L"One", {}, 100.0) < 0.2 && !p.last.art && p.cover.Awaited(p.last, 100.0));
    CHECK(p.Look(L"a", L"One", {}, 100.2) < 0.2);
    p.Look(L"a", L"One", {1}, 100.4);
    CHECK(p.Shown() == 1 && p.last.artChangedAt == 100.4 && !p.cover.Awaited(p.last, 100.4));
}
void ASongWithoutOneIsLeftAlone() {
    Player p;
    p.Look(L"a", L"One", {}, 100.0);
    CHECK(p.Look(L"a", L"One", {}, 102.0) > 0.9 && !p.cover.Awaited(p.last, 102.0));
    CHECK(p.Look(L"a", L"One", {}, 111.0) > 1e6);   // from now on the player has to say so
}
void TheOldCoverIsReplaced() {   // some hand out the one before at first
    Player p;
    p.Look(L"a", L"One", {1}, 100.0);
    p.Look(L"a", L"Two", {1}, 110.0);
    CHECK(p.Shown() == 1);
    p.Look(L"a", L"Two", {2}, 110.5);   // too soon to look
    CHECK(p.Shown() == 1);
    p.Look(L"a", L"Two", {2}, 111.0);
    CHECK(p.Shown() == 2 && p.last.artChangedAt == 111.0);
}
void TheSamePictureIsReadOnce() {
    Player p;
    g_decoded = 0;
    for (double t = 100.0; t < 109.0; t += 1.0) p.Look(L"a", L"One", {1}, t);
    CHECK(g_decoded == 1 && p.Shown() == 1 && p.last.artChangedAt == 100.0);
}
void ABrokenPictureChangesNothing() {
    Player p;
    p.Look(L"a", L"One", {1}, 100.0);
    p.Look(L"a", L"One", {0}, 101.0);
    CHECK(p.Shown() == 1);
    p.Look(L"a", L"One", {}, 102.0);
    CHECK(p.Shown() == 1);
}
void GoingBackToAnAppShowsItsCoverAtOnce() {
    Player p;
    p.Look(L"a", L"One", {1}, 100.0);
    p.Look(L"b", L"Film", {2}, 120.0);
    CHECK(p.Shown() == 2);
    g_decoded = 0;
    p.Look(L"a", L"One", {1}, 140.0);
    CHECK(p.Shown() == 1 && g_decoded == 0 && p.last.artChangedAt == 100.0);
    p.Look(L"b", L"Another film", {}, 160.0);   // it went on meanwhile
    CHECK(!p.last.art);
}
void PausedAndPlayedAgainIsLookedAt() {
    Player p;
    p.Look(L"a", L"One", {1}, 100.0);
    p.Look(L"a", L"One", {1}, 115.0, false);
    p.Look(L"a", L"One", {3}, 120.0);
    CHECK(p.Shown() == 3);
}

int main() {
    ALateCoverIsWaitedFor();
    ASongWithoutOneIsLeftAlone();
    TheOldCoverIsReplaced();
    TheSamePictureIsReadOnce();
    ABrokenPictureChangesNothing();
    GoingBackToAnAppShowsItsCoverAtOnce();
    PausedAndPlayedAgainIsLookedAt();
    std::printf(g_failures ? "%d check(s) failed\n" : "all cover tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
