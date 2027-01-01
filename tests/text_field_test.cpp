// Tests for src/ui/text_field.cpp (see build/build.py --test).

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
    for (const bool pasted : {false, true}) {   // room for only one half: neither goes in
        f.Set(std::wstring(f.maxLength - 1, L'a'));
        if (pasted) f.Insert(L"\xD83D\xDE00");
        else f.Insert(L"\xD83D"), f.Insert(L"\xDE00");
        CHECK(f.text == std::wstring(f.maxLength - 1, L'a'));
        f.Insert(L"b");
        CHECK(f.text.size() == f.maxLength);
    }
    f.Set(std::wstring(f.maxLength - 2, L'a'));
    f.Insert(L"\xD83D"), f.Insert(L"\xDE00");
    CHECK(f.text.size() == f.maxLength && f.text.ends_with(L"\xD83D\xDE00"));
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
