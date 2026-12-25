// Small helpers for text and paths.

std::wstring ToLowerCopy(std::wstring text) {
    std::ranges::transform(text, text.begin(), [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
    return text;
}
bool EqualsNoCase(std::wstring_view a, std::wstring_view b) {
    return std::ranges::equal(a, b, {}, towlower, towlower);
}
std::wstring BaseNameFromPath(const std::wstring& path) { return path.substr(path.find_last_of(L"\\/") + 1); }   // all of it without one
std::wstring StripExtension(const std::wstring& name) { return name.substr(0, name.find_last_of(L'.')); }

// Whether `words` is in `text` on its own: "edge" is in "microsoft edge", and not in "knowledge". Both in lower case.
bool HasWords(std::wstring_view text, std::wstring_view words) {
    if (words.empty()) return false;
    for (size_t at = text.find(words); at != text.npos; at = text.find(words, at + 1)) {
        const size_t end = at + words.size();
        if ((at == 0 || !iswalnum(text[at - 1])) && (end == text.size() || !iswalnum(text[end]))) return true;
    }
    return false;
}
// Without the space at both ends, and without any of `also`. A view into `text`.
std::wstring_view Trimmed(std::wstring_view text, std::wstring_view also = {}) {
    const auto goes = [also](wchar_t c) { return iswspace(c) || also.contains(c); };
    while (!text.empty() && goes(text.front())) text.remove_prefix(1);
    while (!text.empty() && goes(text.back())) text.remove_suffix(1);
    return text;
}
