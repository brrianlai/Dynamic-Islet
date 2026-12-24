// The words of a list typed into a setting, in lower case. Commas, semicolons and spaces all separate them.
std::vector<std::wstring> WordsIn(std::wstring_view text) {
    std::vector<std::wstring> words(1);
    for (wchar_t c : text) {
        if (c != L',' && c != L' ' && c != L';' && c != L'\t') words.back().push_back(static_cast<wchar_t>(towlower(c)));
        else if (!words.back().empty()) words.emplace_back();
    }
    if (words.back().empty()) words.pop_back();
    return words;
}
