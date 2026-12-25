// Asks LRCLIB (https://lrclib.net) for a song's lyrics, and picks the best of what it answers.
namespace Lyrics {

struct Wanted {
    std::wstring title, artist, album;
    int seconds = 0;   // 0: not known
};

struct Found {
    int score = -1;   // -1: nothing
    bool synced = false;
    std::vector<LyricsLine> lines;
    bool instrumental = false;   // the song is there, and has no words
    explicit operator bool() const { return score >= 0; }
};

// One song of an answer. LRCLIB's own file comes first: it says when lines end, and for many songs when each word starts.
Found ReadLyrics(const SharedJson::Json& song) {
    const auto text = [&](const char* name) { return SharedJson::FromUtf8(song.Str(name)); };
    const std::wstring timed = text("syncedLyrics"), plain = text("plainLyrics");
    if (timed.empty() && plain.empty()) return {};
    Found found{.score = 0, .synced = true, .lines = ParseLyricsFile(text("lyricsfile"))};
    if (found.lines.empty()) found.lines = ParseSyncedLyrics(timed);
    if (found.lines.empty()) {
        found.synced = false;
        found.lines = ParsePlainLyrics(plain);
    }
    return found.lines.empty() ? Found{} : found;
}

// How many seconds longer or shorter it is than what is playing, if both are known.
std::optional<int> SecondsApart(const SharedJson::Json& song, const Wanted& wanted) {
    const auto length = song.Number("duration", 0.5, 86400);
    if (!length || wanted.seconds <= 0) return {};
    return std::abs(static_cast<int>(*length + 0.5) - wanted.seconds);
}

// The words are the same in a live version or a remix, but they come at other times.
void ForgetTimes(Found& lyrics) {
    lyrics.synced = false;
    std::erase_if(lyrics.lines, [](const LyricsLine& line) { return line.text.empty(); });   // the breaks
    for (LyricsLine& line : lyrics.lines) line = {.text = std::move(line.text)};
}

// How well a song fits what is playing, or nothing if it is another one. `exact`: LRCLIB found it by name itself.
// `sure`: names that are only alike won't do.
std::optional<int> Score(const SharedJson::Json& song, const Found& lyrics, const Wanted& wanted, bool exact, bool sure = false) {
    const std::optional<int> apart = SecondsApart(song, wanted);
    int score = 0;
    if (!exact) {
        const auto compare = [&](const char* name, const std::wstring& with) { return CompareNames(SharedJson::FromUtf8(song.Str(name)), with); };
        const Alike title = compare("trackName", wanted.title);
        const Alike artist = compare("artistName", wanted.artist);   // No if the player gives none
        const bool same = title == Alike::Same && artist == Alike::Same;
        if (title == Alike::No || artist == Alike::No || (!same && (sure || (apart && *apart > 10)))) return {};
        score += static_cast<int>(title) * 30 + static_cast<int>(artist) * 20;
    }
    if (apart) score += *apart <= 2 ? 40 : *apart <= 5 ? 25 : *apart <= 10 ? 5 : 0;
    if (lyrics.synced) score += 20;
    if (std::ranges::any_of(lyrics.lines, [](const LyricsLine& line) { return !line.words.empty(); })) score += 15;
    return score;
}

// Puts the best of an answer, which is one song or a list of them, in `best` if it beats what is there.
void Consider(const std::string& answer, const Wanted& wanted, bool exact, Found& best, bool sure = false) {
    constexpr int kSameTimes = 5;   // seconds
    const auto root = SharedJson::ParseJson(answer);
    if (!root) return;
    for (const SharedJson::Json& song : root->IsObject() ? std::span(&*root, 1) : root->Items()) {
        const auto apart = SecondsApart(song, wanted);
        if (song.True("instrumental")) {
            // A karaoke version of a song with words is one too, so only the very song counts.
            best.instrumental |= Score(song, {}, wanted, exact, true) && apart.value_or(0) <= kSameTimes;
            continue;
        }
        Found found = ReadLyrics(song);
        if (found && apart.value_or(0) > kSameTimes) ForgetTimes(found);
        if (!found || found.lines.empty()) continue;
        const auto score = Score(song, found, wanted, exact, sure);
        if (!score || *score <= best.score) continue;
        found.instrumental = best.instrumental;
        best = std::move(found);
        best.score = *score;
    }
}

// "The Band - Night Bus", as videos are called: the artist and the song.
std::optional<Wanted> InTitle(const Wanted& song) {
    for (const std::wstring_view dash : {L" - ", L" \u2013 ", L" \u2014 "}) {
        const size_t at = song.title.find(dash);
        if (at == std::wstring::npos) continue;
        Wanted both{.title = std::wstring(Trimmed(std::wstring_view(song.title).substr(at + dash.size()))), .artist = MainArtist(song.title.substr(0, at)), .seconds = song.seconds};
        if (!both.title.empty() && !both.artist.empty()) return both;
    }
    return {};
}
// The song without what players add. The artist goes from the title if it is the one who is playing.
Wanted Cleaned(const Wanted& playing) {
    Wanted clean{.title = CleanTitle(playing.title), .artist = MainArtist(playing.artist), .seconds = playing.seconds};
    if (clean.title.empty()) clean.title = playing.title;
    if (clean.artist.empty()) clean.artist = playing.artist;
    auto both = InTitle(clean);
    return both && CompareNames(both->artist, clean.artist) != Alike::No ? std::move(*both) : clean;
}

struct Question {
    std::wstring path;
    Wanted wanted;        // what its answer should be
    bool exact = false;
    bool sure = false;
};

// What to ask, in this order until there are lyrics with times: the song as the player calls it, then with a clean name,
// then a search, and one by the title alone, whose answers still have to be by that artist. A title with a dash may have the artist in
// it, or it may just have a dash: then only the very names count.
std::vector<Question> Questions(const Wanted& playing, const Wanted& clean) {
    const auto get = [](const Wanted& song, bool album) {
        std::wstring path = L"/api/get?track_name=" + UrlEncode(song.title) + L"&artist_name=" + UrlEncode(song.artist);
        if (album && !song.album.empty()) path += L"&album_name=" + UrlEncode(song.album);
        if (song.seconds > 0) path += std::format(L"&duration={}", song.seconds);
        return Question{std::move(path), song, true};
    };
    std::vector<Question> questions;
    const bool known = !clean.artist.empty();   // without an artist LRCLIB gives an error, and any song of that name would do
    if (known) questions.push_back(get(playing, true));
    if (known && (clean.title != playing.title || clean.artist != playing.artist)) questions.push_back(get(clean, false));
    const auto both = InTitle(clean);
    if (both) questions.push_back(get(*both, false));
    if (known) {
        questions.push_back({L"/api/search?q=" + UrlEncode(clean.title + L" " + clean.artist), clean});
        questions.push_back({L"/api/search?track_name=" + UrlEncode(clean.title), clean});
    }
    if (both) questions.push_back({L"/api/search?q=" + UrlEncode(both->title + L" " + both->artist), *both, false, true});
    return questions;
}

struct Answer {
    Found lyrics;
    bool heard = true;   // false: LRCLIB couldn't be reached, so nothing found doesn't mean that there is nothing
    bool over = false;   // another song plays by now, so it wasn't asked everything
};

// Whether the player has gone on to another song.
bool IsOver(const Wanted& song) {
    const auto state = CurrentState();
    return state->media->title != song.title || state->media->artist != song.artist;
}
// `get` asks one question. Between two of them, it looks whether anybody still wants to know: the next song waits for this.
using Get = Task<HttpResult> (*)(std::wstring path);
Task<HttpResult> GetFromLrclib(std::wstring path) { co_return co_await HttpGet(L"lrclib.net", std::move(path)); }
Task<Answer> AskAll(Wanted playing, Get get) {
    Answer answer;
    for (const Question& question : Questions(playing, Cleaned(playing))) {
        if ((answer.over = IsOver(playing))) break;
        HttpResult reply = co_await get(question.path);
        if (!reply.IsDefinitive() && !IsOver(playing) && !co_await Pause(400)) reply = co_await get(question.path);
        answer.heard = reply.IsDefinitive();
        if (!answer.heard) break;
        if (reply.status == 200) Consider(reply.body, question.wanted, question.exact, answer.lyrics, question.sure);
        if (answer.lyrics.synced) break;
    }
    co_return answer;
}
Task<Answer> AskLrclib(Wanted playing) { return AskAll(std::move(playing), GetFromLrclib); }

}  // namespace Lyrics
