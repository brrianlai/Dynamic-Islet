// The words of a song, and when each is sung.
namespace Lyrics {

struct LyricsWord {
    uint32_t charStart = 0;  // index into LyricsLine::text where the word begins
    int64_t startMs = 0;
};

struct LyricsLine {
    int64_t timeMs = -1;  // -1 for unsynced (plain) lines
    std::wstring text;
    int64_t endMs = -1;              // when the singing of this line ends (LRCLIB lyricsfile), -1 = unknown
    std::vector<LyricsWord> words;   // per-word start times (LRCLIB lyricsfile), empty = line timing only
};

// Immutable, shared lyric lines, read like a vector (empty / size / operator[]).
class LyricsLines {
   public:
    LyricsLines() = default;
    explicit LyricsLines(std::vector<LyricsLine>&& v)
        : p_(std::make_shared<const std::vector<LyricsLine>>(std::move(v))) {}

    bool empty() const { return !p_ || p_->empty(); }
    size_t size() const { return p_ ? p_->size() : 0; }
    const LyricsLine& operator[](size_t i) const { return (*p_)[i]; }
    const std::vector<LyricsLine>& vec() const {
        static const std::vector<LyricsLine> none;
        return p_ ? *p_ : none;
    }
    bool SameAs(const LyricsLines& other) const { return p_ == other.p_; }   // the same ones, not just equal

   private:
    std::shared_ptr<const std::vector<LyricsLine>> p_;
};

struct State {
    bool hasData = false;
    bool synced = false;
    bool fetching = false;
    bool instrumental = false;   // there are none because nobody sings
    std::wstring matchedTitle;
    std::wstring matchedArtist;
    LyricsLines lines;
    std::wstring Song() const { return matchedArtist + L"|" + matchedTitle; }   // whose they are, as one text
};

struct LyricsChanged { State lyrics; };   // counts only while matchedTitle / matchedArtist still play
struct LyricsCleared {};
using Event = std::variant<LyricsChanged, LyricsCleared>;

}  // namespace Lyrics
