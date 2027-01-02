// Models Windows' exclusive shortcut registrations without grabbing any of the user's keys.
void ShortcutsSwapAndRecoverFromConflicts() {
    using Combination = std::pair<UINT, UINT>;
    std::map<int, Combination> registered;
    int wakes = 0;
    const auto release = [&](int id) { registered.erase(id); };
    const auto bind = [&](int id, UINT modifiers, UINT key) {
        const Combination shortcut{modifiers, key};
        return !std::ranges::contains(registered | std::views::values, shortcut) && registered.emplace(id, shortcut).second;
    };
    const auto wake = [&] { ++wakes; };
    Settings settings;
    settings.hideShowModifiers = MOD_CONTROL | MOD_ALT;
    settings.openModifiers = MOD_CONTROL | MOD_SHIFT;
    RebindShortcuts(settings, release, bind, wake);
    CHECK(registered.size() == 2 && g_hotkeyRegistered);
    g_store.view.manuallyHidden = true;
    std::swap(settings.hideShowModifiers, settings.openModifiers);
    std::swap(settings.hideShowVk, settings.openVk);
    RebindShortcuts(settings, release, bind, wake);
    CHECK((registered.contains(ID_HIDE_SHOW_HOTKEY) && registered.at(ID_HIDE_SHOW_HOTKEY) == Combination{settings.hideShowModifiers, settings.hideShowVk}));
    CHECK((registered.contains(ID_OPEN_HOTKEY) && registered.at(ID_OPEN_HOTKEY) == Combination{settings.openModifiers, settings.openVk}));
    CHECK(g_hotkeyRegistered && g_store.view.manuallyHidden && wakes == 0);

    settings.openModifiers = settings.hideShowModifiers;
    settings.openVk = settings.hideShowVk;
    RebindShortcuts(settings, release, bind, wake);
    CHECK(registered.size() == 1 && registered.contains(ID_HIDE_SHOW_HOTKEY) && g_hotkeyRegistered);
    CHECK(g_store.view.manuallyHidden && wakes == 0);

    constexpr int otherApp = -1;
    registered.emplace(otherApp, Combination{settings.hideShowModifiers, 'X'});
    settings.hideShowVk = 'X';
    RebindShortcuts(settings, release, bind, wake);
    CHECK(!registered.contains(ID_HIDE_SHOW_HOTKEY) && registered.contains(ID_OPEN_HOTKEY));
    CHECK(!g_hotkeyRegistered && !g_store.view.manuallyHidden && wakes == 1);

    registered.erase(otherApp);
    RebindShortcuts(settings, release, bind, wake);
    CHECK(registered.size() == 2 && g_hotkeyRegistered && wakes == 1);
    settings.hideShowModifiers = 0;
    settings.openModifiers = 0;
    RebindShortcuts(settings, release, bind, wake);
    CHECK(registered.empty() && !g_hotkeyRegistered && wakes == 1);
}

int main() {
    ShortcutsSwapAndRecoverFromConflicts();
    std::printf(g_failures ? "%d check(s) failed\n" : "all shortcut tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
