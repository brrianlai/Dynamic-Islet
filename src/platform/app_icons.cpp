// The icons of apps and running programs. Only on threads that use COM.

// Whether a program has an icon at all. Without one, Windows gives a blank window for it.
bool HasIcon(const std::wstring& path) { return !path.empty() && ExtractIconExW(path.c_str(), -1, nullptr, nullptr, 0) > 0; }
// The program's own icon, large enough to stay sharp.
PixelsRef ProgramIcon(const std::wstring& path) {
    wil::unique_hicon icon;
    if (SUCCEEDED(SHDefExtractIconW(path.c_str(), 0, 0, &icon, nullptr, MAKELONG(kIconSide, 0))) && icon) return IconPixels(icon.get());
    SHFILEINFOW info = {};
    if (!SHGetFileInfoW(path.c_str(), 0, &info, sizeof(info), SHGFI_ICON | SHGFI_LARGEICON)) return {};
    icon.reset(info.hIcon);
    return IconPixels(icon.get());
}

// What the window itself shows in the taskbar. One that hangs isn't waited for.
PixelsRef OwnIconOf(HWND hwnd) {
    for (const WPARAM size : {ICON_BIG, ICON_SMALL}) {
        DWORD_PTR icon = 0;
        SendMessageTimeoutW(hwnd, WM_GETICON, size, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 80, &icon);
        if (PixelsRef pixels = IconPixels(reinterpret_cast<HICON>(icon))) return pixels;
    }
    for (const int which : {GCLP_HICON, GCLP_HICONSM}) {
        if (PixelsRef pixels = IconPixels(reinterpret_cast<HICON>(GetClassLongPtrW(hwnd, which)))) return pixels;
    }
    return {};
}

// The icons that were looked up, by the program's path. The ones that weren't used for the longest time go first.
class ProgramIcons {
   public:
    PixelsRef Of(const std::wstring& path) {
        if (path.empty()) return {};
        std::lock_guard lock(m_);
        auto kept = icons_.find(path);
        if (kept == icons_.end()) {
            PixelsRef icon = ProgramIcon(path);
            if (!icon) return {};
            if (icons_.size() >= 32) icons_.erase(std::ranges::min_element(icons_, {}, [](const auto& e) { return e.second.usedAt; }));
            kept = icons_.emplace(path, Kept{std::move(icon)}).first;
        }
        kept->second.usedAt = ++uses_;
        return kept->second.icon;
    }

   private:
    struct Kept {
        PixelsRef icon;
        uint64_t usedAt = 0;
    };
    std::mutex m_;
    std::unordered_map<std::wstring, Kept> icons_;
    uint64_t uses_ = 0;
} g_programIcons;

PixelsRef IconOfWindow(HWND hwnd) {
    if (PixelsRef icon = g_programIcons.Of(ProgramPath(hwnd))) return icon;
    if (PixelsRef icon = OwnIconOf(hwnd)) return icon;
    return IconPixels(LoadIconW(nullptr, IDI_APPLICATION));
}

// An app that Windows knows by its id. This is the way for apps from the Store: their windows belong to another program.
ComPtr<IShellItem> AppItem(const std::wstring& id) {
    ComPtr<IShellItem> app;
    if (!id.empty()) SHCreateItemFromParsingName((L"shell:AppsFolder\\" + id).c_str(), nullptr, IID_PPV_ARGS(&app));
    return app;
}
PixelsRef IconOfApp(const std::wstring& id) {
    ComPtr<IShellItemImageFactory> images;
    const auto app = AppItem(id);
    wil::unique_hbitmap bitmap;
    if (!app || FAILED(app.As(&images)) ||
        FAILED(images->GetImage({kIconSide, kIconSide}, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &bitmap)) || !bitmap) return {};
    return BitmapPixelsOf(bitmap.get());
}
std::wstring NameOfApp(const std::wstring& id) {
    const auto app = AppItem(id);
    wil::unique_cotaskmem_string name;
    return app && SUCCEEDED(app->GetDisplayName(SIGDN_NORMALDISPLAY, &name)) && name ? std::wstring(name.get()) : std::wstring();
}

// The icon of a running app that is only known by its name: the program that is called that, else a window that says so.
PixelsRef FindAppIconByName(const std::wstring& name) {
    const std::wstring lower = ToLowerCopy(name), key = AppKey(name);
    if (key.empty()) return {};
    HWND found = FindWindowThat([&](HWND hwnd) {
        const std::wstring program = AppKey(ProgramName(ProgramPath(hwnd)));
        return program == key || (std::min(program.size(), key.size()) >= 5 && (program.starts_with(key) || key.starts_with(program)));
    });
    if (!found) found = FindWindowThat([&](HWND hwnd) { return HasWords(ToLowerCopy(WindowTitle(hwnd)), lower); });
    return found ? IconOfWindow(found) : PixelsRef();
}
