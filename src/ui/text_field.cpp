// Plain logic, no drawing or Windows calls (tests/text_field_test.cpp).
struct TextField {
    std::wstring text;
    size_t caret = 0, anchor = 0;   // the selection runs between them
    size_t maxLength = 200;
    float scroll = 0.0f;            // kept by the drawing code
    bool leapt = false;             // the caret went to an end, so the text glides there. The drawing code takes this back

    size_t SelStart() const { return std::min(caret, anchor); }
    size_t SelEnd() const { return std::max(caret, anchor); }
    bool HasSelection() const { return caret != anchor; }
    std::wstring Selected() const { return text.substr(SelStart(), SelEnd() - SelStart()); }

    void Set(std::wstring value) {
        text = std::move(value);
        caret = anchor = text.size();
        scroll = 0.0f;
    }
    void SelectAll() { anchor = 0; caret = text.size(); }
    void MoveTo(size_t pos, bool select) {
        caret = std::min(pos, text.size());
        if (caret > 0 && caret < text.size() && IsLowHalf(text[caret]) && IsHighHalf(text[caret - 1])) --caret;
        if (!select) anchor = caret;
    }

    void Leap(size_t pos, bool select) {
        MoveTo(pos, select);
        leapt = true;
    }

    void Insert(std::wstring_view typed) {
        std::wstring clean;
        for (wchar_t c : typed) {
            if (c == L'\r' || c == L'\n' || c == L'\t') c = L' ';   // pasted lines become one
            if (c < 32 || c == 127) continue;
            clean += c;
        }
        if (clean.empty()) return;
        EraseSelection();
        const size_t room = maxLength > text.size() ? maxLength - text.size() : 0;
        if (clean.size() > room) {
            clean.resize(room);
            if (!clean.empty() && IsHighHalf(clean.back()) && typed.size() > 1) clean.pop_back();   // never half an emoji
        }
        text.insert(caret, clean);
        caret = anchor = caret + clean.size();
    }
    void Backspace(bool word) {
        if (!HasSelection()) anchor = word ? WordLeft(caret) : Left(caret);
        EraseSelection();
    }
    void Delete(bool word) {
        if (!HasSelection()) anchor = word ? WordRight(caret) : Right(caret);
        EraseSelection();
    }
    void MoveLeft(bool word, bool select) {
        if (HasSelection() && !select && !word) MoveTo(SelStart(), false);
        else MoveTo(word ? WordLeft(caret) : Left(caret), select);
    }
    void MoveRight(bool word, bool select) {
        if (HasSelection() && !select && !word) MoveTo(SelEnd(), false);
        else MoveTo(word ? WordRight(caret) : Right(caret), select);
    }
    void EraseSelection() {
        const size_t a = SelStart(), b = SelEnd();
        text.erase(a, b - a);
        caret = anchor = a;
    }

   private:
    static bool IsHighHalf(wchar_t c) { return c >= 0xD800 && c <= 0xDBFF; }
    static bool IsLowHalf(wchar_t c) { return c >= 0xDC00 && c <= 0xDFFF; }
    size_t Left(size_t p) const {
        if (p == 0) return 0;
        return p >= 2 && IsLowHalf(text[p - 1]) && IsHighHalf(text[p - 2]) ? p - 2 : p - 1;
    }
    size_t Right(size_t p) const {
        if (p >= text.size()) return text.size();
        return p + 1 < text.size() && IsHighHalf(text[p]) && IsLowHalf(text[p + 1]) ? p + 2 : p + 1;
    }
    size_t WordLeft(size_t p) const {
        while (p > 0 && text[p - 1] == L' ') --p;
        while (p > 0 && text[p - 1] != L' ') --p;
        return p;
    }
    size_t WordRight(size_t p) const {
        while (p < text.size() && text[p] != L' ') ++p;
        while (p < text.size() && text[p] == L' ') ++p;
        return p;
    }
};
