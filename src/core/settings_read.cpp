// Settings reader
//
// What ReadSettingValues (made from mod/settings.yaml by build/settings.py) is written with.
std::wstring GetStringSettingCopy(PCWSTR name) {
    PCWSTR value = Wh_GetStringSetting(name);
    std::wstring result = value ? value : L"";
    Wh_FreeStringSetting(value);
    return result;
}
struct WindhawkSettings {
    std::wstring Text(PCWSTR name) const { return GetStringSettingCopy(name); }
    int Number(PCWSTR name) const { return Wh_GetIntSetting(name); }
};

template <class T>
using SettingWords = std::initializer_list<std::pair<const wchar_t*, T>>;

// What the chosen option stands for.
template <class T>
T Word(const std::wstring& value, SettingWords<T> words, T fallback) {
    for (const auto& [word, meaning] : words) {
        if (EqualsNoCase(value, word)) return meaning;
    }
    return fallback;
}
// Whether the chosen option is one of these.
bool OneOf(const std::wstring& value, std::initializer_list<const wchar_t*> words, const wchar_t* fallback) {
    const std::wstring chosen = value.empty() ? fallback : value;
    return std::ranges::any_of(words, [&](const wchar_t* word) { return EqualsNoCase(chosen, word); });
}
// The chosen option as a number, or what its word stands for.
template <class T>
T Among(const std::wstring& value, SettingWords<T> words, T fallback, T low = std::numeric_limits<T>::lowest(),
        T high = std::numeric_limits<T>::max()) {
    for (const auto& [word, meaning] : words) {
        if (EqualsNoCase(value, word)) return meaning;
    }
    wchar_t* end = nullptr;
    const double number = wcstod(value.c_str(), &end);
    if (end == value.c_str() || !std::isfinite(number)) return fallback;
    return static_cast<T>(std::clamp(number, static_cast<double>(low), static_cast<double>(high)));
}

std::wstring TrimmedSetting(const std::wstring& text) {
    const size_t first = text.find_first_not_of(L" \t\r\n\"'");
    if (first == std::wstring::npos) return {};
    return text.substr(first, text.find_last_not_of(L" \t\r\n\"'") - first + 1);
}

