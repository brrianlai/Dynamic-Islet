namespace Tools {

// Keys the island takes without having the keyboard, only while the pointer is on an open island that was clicked. The
// app in front keeps all the others.
struct ShortcutKeys {
    struct Key { int id; UINT key, modifiers = 0; };
    std::vector<Key> keys;
    bool held = false;
    // @testing
    static inline bool pretend = false;   // the tests must not take the keys from the app in front
    // @end testing

    // False when another program has the first one.
    bool Want(bool want) {
        if (want == held || !g_hwnd) return true;
        held = want;
        // @testing
        if (pretend) return true;
        // @end testing
        bool first = true;
        for (const Key& key : keys) {
            if (!want) UnregisterHotKey(g_hwnd, key.id);
            else if (!RegisterHotKey(g_hwnd, key.id, key.modifiers, key.key) && &key == &keys.front()) first = false;
        }
        return first;
    }
};
ShortcutKeys g_escapeKey{{{ID_ESCAPE_HOTKEY, VK_ESCAPE, MOD_NOREPEAT}}};
ShortcutKeys g_tabKeys{{{ID_TAB_HOTKEY, VK_TAB}, {ID_TAB_BACK_HOTKEY, VK_TAB, MOD_SHIFT}}};
ShortcutKeys g_pageKeys{{{ID_PAGE_UP_HOTKEY, VK_PRIOR}, {ID_PAGE_DOWN_HOTKEY, VK_NEXT}}};   // turn the tabs
ShortcutKeys g_spaceKey{{{ID_SPACE_HOTKEY, VK_SPACE, MOD_NOREPEAT}}};                       // plays or pauses
void LetGoOfKeys() {
    for (ShortcutKeys* keys : {&g_escapeKey, &g_tabKeys, &g_pageKeys, &g_spaceKey}) keys->Want(false);
}

}
