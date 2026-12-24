// Lyrics that were looked up before: the last few in memory, the rest in files. All of it belongs to the lyrics task, but for
// CacheStatus.
namespace Lyrics {

// What the right-click menu shows, and asks for. It never touches the files itself.
struct CacheStatus {
    std::atomic<bool> counted{false};   // the folder was looked through
    std::atomic<int> songs{0};
    std::atomic<uint64_t> bytes{0};
    std::atomic<bool> clear{false};
} g_cacheStatus;

// The files, one for each recording. The date of the last write says when one was last used, the stamp inside when it was saved.
class CacheFolder {
   public:
    explicit CacheFolder(std::wstring path) : path_(std::move(path)) {}

    // The very recording.
    std::optional<CacheEntry> Exact(const SongKey& key, int64_t now) const {
        if (path_.empty()) return {};
        auto entry = Load(key.FileName(), now);
        return entry && entry->key.recording == key.recording ? std::move(entry) : std::nullopt;
    }
    // From another player or album: the closest in length.
    std::optional<CacheEntry> Closest(const SongKey& key, int64_t now) const {
        if (path_.empty()) return {};
        const std::wstring same = key.FileName();
        std::vector<std::wstring> others;
        ForEachFile(PathOf(key.FilesOfTheSong()), [&](const WIN32_FIND_DATAW& file) {
            if (_wcsicmp(file.cFileName, same.c_str()) != 0 && others.size() < 16) others.push_back(file.cFileName);
        });
        std::optional<CacheEntry> best;
        int closest = INT_MAX;
        for (const std::wstring& name : others) {
            auto entry = Load(name, now);
            if (!entry || entry->key.song != key.song) continue;
            const auto apart = entry->key.SecondsFrom(key);
            if (!apart || *apart >= closest) continue;
            closest = *apart;
            best = std::move(entry);
        }
        return best;
    }

    void Keep(const CacheEntry& entry, const std::wstring& title, const std::wstring& artist) {
        if (path_.empty()) return;
        // Each time, in case somebody deleted it.
        CreateDirectoryW(path_.substr(0, path_.find_last_of(L'\\')).c_str(), nullptr);
        CreateDirectoryW(path_.c_str(), nullptr);
        const std::wstring path = PathOf(entry.key.FileName());
        const std::string text = CacheFile::Write(entry, title, artist);
        WIN32_FILE_ATTRIBUTE_DATA before = {};
        const bool replaces = GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &before);
        if (!Write(path, text)) {
            Wh_Log(L"Lyrics cache: could not write %s (error %lu).", path.c_str(), GetLastError());
            return;
        }
        Count(replaces ? 0 : 1, static_cast<int64_t>(text.size()) - (replaces ? static_cast<int64_t>(Size(before)) : 0));
    }

    // Just used: the ones that weren't for the longest time go first.
    void Touch(const SongKey& key) const {
        if (path_.empty()) return;
        const wil::unique_hfile file(CreateFileW(PathOf(key.FileName()).c_str(), FILE_WRITE_ATTRIBUTES, kShared, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
        FILETIME now = {};
        GetSystemTimeAsFileTime(&now);
        if (file) SetFileTime(file.get(), nullptr, nullptr, &now);
    }

    // Removes what is left over, broken or old, counts the rest, and makes room when they take up more than `most` bytes.
    void CleanUp(uint64_t most, int64_t now) const {
        struct File {
            std::wstring path;
            uint64_t size, usedAt;
        };
        std::vector<File> files;
        uint64_t bytes = 0;
        ForEachOfOurs([&](const std::wstring& path, const WIN32_FIND_DATAW& file) {
            const auto savedAt = CacheFile::SavedAt(StartOf(path));   // nothing for one that was only half written
            if (IsPartial(path) || !savedAt || CacheEntry::TooOld(*savedAt, now)) {
                DeleteFileW(path.c_str());
                return;
            }
            files.push_back({path, Size(file), Join(file.ftLastWriteTime.dwHighDateTime, file.ftLastWriteTime.dwLowDateTime)});
            bytes += files.back().size;
        });
        size_t left = files.size();
        if (most > 0 && bytes > most) {
            std::ranges::sort(files, {}, &File::usedAt);
            for (const File& file : files) {
                if (bytes <= most - most / 10) break;   // a little below, so that the next song isn't too much again
                if (!DeleteFileW(file.path.c_str())) continue;
                bytes -= file.size;
                --left;
            }
        }
        g_cacheStatus.songs = static_cast<int>(left);
        g_cacheStatus.bytes = bytes;
        g_cacheStatus.counted = true;
    }

    void Clear() const {
        ForEachOfOurs([](const std::wstring& path, const WIN32_FIND_DATAW&) { DeleteFileW(path.c_str()); });
        g_cacheStatus.songs = 0;
        g_cacheStatus.bytes = 0;
    }

   private:
    static constexpr DWORD kShared = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    static constexpr uint64_t kLargest = 1024 * 1024;   // anything larger isn't a song

    std::wstring PathOf(const std::wstring& name) const { return path_ + L"\\" + name; }
    static uint64_t Join(DWORD high, DWORD low) { return static_cast<uint64_t>(high) << 32 | low; }
    static uint64_t Size(const auto& file) { return Join(file.nFileSizeHigh, file.nFileSizeLow); }
    static bool EndsWith(const std::wstring& name, std::wstring_view end) {
        return name.size() >= end.size() && _wcsnicmp(name.c_str() + name.size() - end.size(), end.data(), end.size()) == 0;
    }
    static bool IsPartial(const std::wstring& name) { return EndsWith(name, L".tmp"); }

    // Files with other endings belong to somebody else.
    void ForEachOfOurs(auto each) const {
        if (path_.empty()) return;
        ForEachFile(PathOf(L"*"), [&](const WIN32_FIND_DATAW& file) {
            const std::wstring name = file.cFileName;
            if (EndsWith(name, L".lrc") || IsPartial(name)) each(PathOf(name), file);
        });
    }

    static void Count(int songs, int64_t bytes) {   // only the lyrics task writes these
        g_cacheStatus.songs = std::max(0, g_cacheStatus.songs + songs);
        g_cacheStatus.bytes = static_cast<uint64_t>(std::max<int64_t>(0, static_cast<int64_t>(g_cacheStatus.bytes.load()) + bytes));
    }

    // One that is broken or old is deleted. One that can't be read right now may be fine later.
    std::optional<CacheEntry> Load(const std::wstring& name, int64_t now) const {
        const std::wstring path = PathOf(name);
        const auto text = ReadWholeFile(path, kLargest);
        if (!text && text.error().code != 0) return {};
        std::optional<CacheEntry> entry;
        if (text) entry = CacheFile::Read(*text);
        if (entry && !CacheEntry::TooOld(entry->savedAt, now)) return entry;
        if (DeleteFileW(path.c_str())) Count(-1, -static_cast<int64_t>(text ? text->size() : text.error().size));
        return {};
    }

    static std::string StartOf(const std::wstring& path) {
        const wil::unique_hfile file(CreateFileW(path.c_str(), GENERIC_READ, kShared, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
        std::string start(CacheFile::kEnoughToTell, '\0');
        DWORD got = 0;
        if (!file || !ReadFile(file.get(), start.data(), static_cast<DWORD>(start.size()), &got, nullptr)) got = 0;
        start.resize(got);
        return start;
    }

    // Under another name first, so that a file is either whole or not there.
    static bool Write(const std::wstring& path, const std::string& text) {
        const std::wstring partial = path + L".tmp";
        wil::unique_hfile file(CreateFileW(partial.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!file) return false;
        DWORD written = 0;
        const bool whole = WriteFile(file.get(), text.data(), static_cast<DWORD>(text.size()), &written, nullptr) && written == text.size();
        file.reset();   // an open file can't be renamed
        if (whole && MoveFileExW(partial.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
        DeleteFileW(partial.c_str());
        return false;
    }

    std::wstring path_;   // empty: Windhawk has no folder for us
};

class Cache {
   public:
    struct Kept {
        State lyrics;
        bool askAgain = false;   // there may be better ones by now
    };
    struct None {
        double until = 0.0;
        bool instrumental = false;
    };

    explicit Cache(std::wstring folder) : folder_(std::move(folder)) {}

    // How much the files may take up, from the settings. 0: only the memory is used.
    void Allow(uint64_t bytes) { most_ = bytes; }

    std::optional<Kept> Find(const SongKey& key, const std::wstring& title, const std::wstring& artist) {
        const int64_t now = UnixNowSeconds();
        const bool files = most_ > 0;
        std::optional<CacheEntry> close, entry = Remembered(key, now, close);
        if (!entry && files) entry = folder_.Exact(key, now);
        if (!entry) entry = std::move(close);
        if (!entry && files) entry = folder_.Closest(key, now);
        if (!entry) return {};
        if (files) folder_.Touch(entry->key);
        Remember(*entry);
        return Kept{{.hasData = true, .synced = entry->synced, .matchedTitle = title, .matchedArtist = artist, .lines = entry->lines}, entry->WorthAskingAgain(now)};
    }

    // Songs without lyrics may get some, so that is only remembered for a few hours, and never in a file.
    void KeepNone(const SongKey& key, double now, bool instrumental = false) {
        std::erase_if(none_, [&](const auto& song) { return song.second.until <= now; });
        none_[key.recording] = {now + 6 * 3600.0, instrumental};
    }
    std::optional<None> HasNone(const SongKey& key, double now) const {
        const auto song = none_.find(key.recording);
        return song != none_.end() && now < song->second.until ? std::optional(song->second) : std::nullopt;
    }

    void Keep(const SongKey& key, const State& lyrics) {
        CacheEntry entry{.key = key, .savedAt = UnixNowSeconds(), .synced = lyrics.synced, .lines = lyrics.lines};
        if (most_ > 0) {
            folder_.Keep(entry, lyrics.matchedTitle, lyrics.matchedArtist);
            changed_ = true;
        }
        Remember(std::move(entry));
    }

    // The menu's wish. Lyrics that are on screen stay there.
    void ClearIfAsked() {
        if (!g_cacheStatus.clear.exchange(false)) return;
        recent_.clear();
        none_.clear();
        folder_.Clear();
        cleanedFor_.reset();
        Wh_Log(L"Lyrics cache cleared.");
    }

    // Every file is opened for it. So at once the first time and when the limit changed, but after that only when what was added
    // is too much, and once a day for those that are old by then.
    void CleanUpWhenDue(double now) {
        if (most_ == 0) return;
        const double since = now - cleanedAt_;
        if (cleanedFor_ == most_ && !(changed_ && since >= 60.0 && (g_cacheStatus.bytes > most_ || since >= 24 * 3600.0))) return;
        folder_.CleanUp(most_, UnixNowSeconds());
        cleanedFor_ = most_;
        cleanedAt_ = now;
        changed_ = false;
    }

   private:
    // The very recording, or else one that is close enough in `close`. The last one used is at the end.
    std::optional<CacheEntry> Remembered(const SongKey& key, int64_t now, std::optional<CacheEntry>& close) const {
        const CacheEntry* best = nullptr;
        int closest = INT_MAX;
        for (const CacheEntry& entry : std::views::reverse(recent_)) {
            if (CacheEntry::TooOld(entry.savedAt, now)) continue;
            if (entry.key.recording == key.recording) return entry;
            const auto apart = entry.key.SecondsFrom(key);
            if (entry.key.song != key.song || !apart || *apart >= closest) continue;
            closest = *apart;
            best = &entry;
        }
        if (best) close = *best;
        return {};
    }
    void Remember(CacheEntry entry) {
        std::erase_if(recent_, [&](const CacheEntry& other) { return other.key.recording == entry.key.recording; });
        recent_.push_back(std::move(entry));
        if (recent_.size() > 30) recent_.erase(recent_.begin());
    }

    CacheFolder folder_;
    std::vector<CacheEntry> recent_;
    std::unordered_map<std::wstring, None> none_;
    uint64_t most_ = 0;
    std::optional<uint64_t> cleanedFor_;   // the limit at the last cleanup
    double cleanedAt_ = 0.0;
    bool changed_ = false;                 // since then
};

std::wstring CacheFolderPath() {
    wchar_t storage[MAX_PATH] = {};
    return Wh_GetModStoragePath(storage, ARRAYSIZE(storage)) ? std::wstring(storage) + L"\\lyrics" : std::wstring();
}

}  // namespace Lyrics
