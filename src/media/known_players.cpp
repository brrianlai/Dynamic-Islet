// What players are called, the letters for one without an icon, and which of them are browsers.
namespace Media {

struct KnownPlayer {
    std::wstring_view id;      // what its app id or program is called: this is at the start of a word there
    std::wstring_view name;
    std::wstring_view badge;   // empty: the first letter
    bool browser = false;      // one player, whatever is playing in it
};
constexpr KnownPlayer kKnownPlayers[] = {
    {L"youtube", L"YouTube", L"YT", true},
    {L"spotify", L"Spotify", L"SP"},
    {L"applemusic", L"Apple Music"},
    {L"msedge", L"Edge", L"ED", true},
    {L"edge", L"Edge", L"ED", true},
    {L"chrome", L"Chrome", L"CH", true},
    {L"chromium", L"Chromium", L"CH", true},
    {L"firefox", L"Firefox", L"FF", true},
    {L"308046b0af4a39cb", L"Firefox", L"FF", true},   // how Firefox names itself, by the folder it is in
    {L"e7cf176e110c211b", L"Firefox", L"FF", true},
    {L"brave", L"Brave", L"", true},
    {L"vivaldi", L"Vivaldi", L"", true},
    {L"opera", L"Opera", L"", true},
    {L"zen.exe", L"Zen", L"", true},
    {L"vlc", L"VLC", L"VLC"},
    {L"wmplayer", L"Windows Media"},
    {L"zune", L"Media Player"},
    {L"mediaplayer", L"Media Player"},
    {L"media.player", L"Media Player"},
};

// nullptr for one that isn't in the list. "Microsoft.MicrosoftEdge" is Edge, "KnowledgeBase" is not.
const KnownPlayer* FindKnownPlayer(const std::wstring& id) {
    const std::wstring lower = ToLowerCopy(id);
    const auto startsWord = [&](size_t at) {
        if (at == 0 || !iswalnum(id[at - 1])) return true;
        return iswupper(id[at]) && (iswlower(id[at - 1]) || (at + 1 < id.size() && iswlower(id[at + 1])));
    };
    for (const KnownPlayer& player : kKnownPlayers) {
        for (size_t at = lower.find(player.id); at != std::wstring::npos; at = lower.find(player.id, at + 1)) {
            if (startsWord(at)) return &player;
        }
    }
    return nullptr;
}
bool IsBrowser(const std::wstring& id) {
    const KnownPlayer* known = FindKnownPlayer(id);
    return known && known->browser;
}

// Snipping Tool has a media session for the recording it shows, but nobody means that as a player. By the names of its app
// and its program.
constexpr std::wstring_view kNoPlayers[] = {L"screensketch", L"snippingtool"};
bool IsPlayer(const std::wstring& id) {
    const std::wstring lower = ToLowerCopy(id);
    return std::ranges::none_of(kNoPlayers, [&](std::wstring_view name) { return lower.contains(name); });
}

// The id is a program's path or name, or "Publisher.App_hash!Part" for one from the Store. `asked` is what Windows calls
// it, if it knows.
std::wstring PlayerName(const std::wstring& id, const std::wstring& asked = {}) {
    if (const KnownPlayer* known = FindKnownPlayer(id)) return std::wstring(known->name);
    if (!asked.empty()) return asked;
    std::wstring name = id.substr(id.find(L'!') + 1);   // all of it without one
    if (name.find_first_of(L"\\/:") != std::wstring::npos) name = StripExtension(BaseNameFromPath(name));
    else name.resize(std::min(name.find(L'.'), name.size()));
    if (name.empty()) return L"Media";
    name[0] = static_cast<wchar_t>(towupper(name[0]));
    return name;
}
std::wstring PlayerBadge(const std::wstring& id, const std::wstring& name) {
    const KnownPlayer* known = FindKnownPlayer(id);
    if (known && !known->badge.empty()) return std::wstring(known->badge);
    return name.empty() ? L"\u25b6" : std::wstring(1, static_cast<wchar_t>(towupper(name[0])));
}

// For a browser: the site that a window's title names, or nothing.
std::wstring SiteBadge(const std::wstring& title) {
    static constexpr std::pair<std::wstring_view, const wchar_t*> kSites[] = {
        {L"youtube", L"YT"}, {L"netflix", L"NF"}, {L"prime video", L"PV"}, {L"amazon music", L"AM"}, {L"disney", L"D+"},
        {L"hotstar", L"HS"}, {L"spotify", L"SP"}, {L"soundcloud", L"SC"}};
    const std::wstring lower = ToLowerCopy(title);
    for (const auto& [site, badge] : kSites) if (lower.contains(site)) return badge;
    return {};
}

// Whether a program is the one behind a player's id.
bool IsProgramOf(const std::wstring& program, const std::wstring& id) {
    if (program.empty()) return false;
    if (program.size() >= 4 && ToLowerCopy(id).contains(program)) return true;
    const KnownPlayer* known = FindKnownPlayer(program + L".exe");
    const KnownPlayer* other = known ? FindKnownPlayer(id) : nullptr;
    return other && other->name == known->name;
}

// Whether the "Ignore these apps" setting names it. An ignored app is no source at all (PlayerWatch); a site shows only in the
// titles of what plays and of its window, so the player that was chosen is asked about again, for every frame.
bool Ignored(const std::wstring& name, const std::wstring& id, const std::wstring& title = {}) {
    const auto settings = CurrentSettings();
    if (settings->mediaExpandBlocklist.empty()) return false;
    const std::wstring all = ToLowerCopy(name + L"\n" + id + L"\n" + title);
    return std::ranges::any_of(settings->mediaExpandBlocklist, [&](const std::wstring& ignored) { return all.contains(ignored); });
}
bool MediaExpandBlocked(const State& media) { return Ignored(media.sourceName, media.sourceAppUserModelId, media.title + L"\n" + media.sourceTitle); }

}  // namespace Media
