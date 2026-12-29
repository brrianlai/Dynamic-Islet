// The pages of a tab that can be hidden from the right-click menu: the weather's, and the system's.
struct PageName { const wchar_t *stored, *label; };   // as Windhawk keeps it, and in the menu

// "wind, conditions" -> those two in page order. All of them when it names none.
std::vector<int> PagesIn(std::wstring_view text, std::span<const PageName> names) {
    const std::vector<std::wstring> words = WordsIn(text);
    std::vector<int> all, named;
    for (int i = 0; i < static_cast<int>(names.size()); ++i) {
        all.push_back(i);
        if (std::ranges::contains(words, names[static_cast<size_t>(i)].stored)) named.push_back(i);
    }
    return named.empty() ? all : named;
}
std::wstring TextOfPages(const std::vector<int>& pages, std::span<const PageName> names) {
	std::wstring text;
	for (const int page : pages) {
		if (page < 0 || static_cast<size_t>(page) >= names.size()) continue;
		if (!text.empty()) text += L", ";
		text += names[static_cast<size_t>(page)].stored;
	}
	return text;
}

// Use every available page if the selection no longer matches this device.
std::vector<int> PagesShown(const std::vector<int>& selectedPages, const std::vector<int>& availablePages) {
	std::vector<int> shown;
	std::ranges::copy_if(availablePages, std::back_inserter(shown), [&](int page) { return std::ranges::contains(selectedPages, page); });
	return shown.empty() ? availablePages : shown;
}

// When the page that shows is hidden, the one before it takes over, or the first if there is none.
int PageAfter(int page, const std::vector<int>& before, const std::vector<int>& now) {
	if (now.empty()) return page;
	auto at = std::ranges::find(before, page);
	if (at == before.end() || std::ranges::contains(now, page)) return page;
	while (at != before.begin()) {
		if (std::ranges::contains(now, *--at)) return *at;
	}
	return now.front();
}
