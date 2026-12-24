// Tests for src/ui/text_field.cpp (see build/build.py --test).
int g_failures = 0;
#define CHECK(cond) \
    do { if (!(cond)) { ++g_failures; std::printf("  FAILED %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)

void TypingAndErasing() {
    TextField f;
    f.Insert(L"call mum");
    CHECK(f.text == L"call mum" && f.caret == 8);
    f.Backspace(true);
    CHECK(f.text == L"call ");
    f.MoveTo(0, false);
    f.Delete(false);
    CHECK(f.text == L"all " && f.caret == 0);
    f.Backspace(false);
    CHECK(f.text == L"all ");
}
void ASelectionIsReplaced() {
    TextField f;
    f.Set(L"one two");
    f.MoveLeft(true, true);
    CHECK(f.Selected() == L"two");
    f.Insert(L"three");
    CHECK(f.text == L"one three" && !f.HasSelection());
    f.SelectAll();
    f.MoveLeft(false, false);
    CHECK(f.caret == 0 && !f.HasSelection());
}
void AnEmojiIsOneCharacter() {
    TextField f;
    f.Set(L"a\xD83D\xDE00");
    f.MoveLeft(false, false);
    CHECK(f.caret == 1);
    f.MoveTo(2, false);
    CHECK(f.caret == 1);
    f.Delete(false);
    CHECK(f.text == L"a");
    f.Set(L"\xD83D\xDE00");
    f.Backspace(false);
    CHECK(f.text.empty());
    f.Insert(L"\xD83D");   // the keyboard sends the halves one by one
    f.Insert(L"\xDE00");
    CHECK(f.text == L"\xD83D\xDE00");
}
void PastedLinesBecomeOne() {
    TextField f;
    f.Insert(L"a\nb\tc");
    CHECK(f.text == L"a b c");
}

int main() {
    TypingAndErasing();
    ASelectionIsReplaced();
    AnEmojiIsOneCharacter();
    PastedLinesBecomeOne();
    std::printf(g_failures ? "%d check(s) failed\n" : "all text field tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
