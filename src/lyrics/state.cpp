namespace Lyrics {

struct LyricsWord {
	uint32_t charStart = 0;  // into LyricsLine::text
	int64_t startMs = 0;
};

struct LyricsLine {
	int64_t timeMs = -1;  // -1 for unsynced (plain) lines
	std::wstring text;
	int64_t endMs = -1;              // from LRCLIB's lyricsfile; -1 = unknown
	std::vector<LyricsWord> words;   // from LRCLIB's lyricsfile; empty = line timing only
};

// Immutable and shared, read like a vector.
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
	bool SameWords(const LyricsLines& other) const { return SameAs(other) || std::ranges::equal(vec(), other.vec(), {}, &LyricsLine::text, &LyricsLine::text); }

   private:
	std::shared_ptr<const std::vector<LyricsLine>> p_;
};

struct State {
	bool hasData = false;
	bool synced = false;
	bool fetching = false;
	bool instrumental = false;   // nobody sings
	std::wstring matchedTitle;
	std::wstring matchedArtist;
	LyricsLines lines;
	std::wstring Song() const { return matchedArtist + L"|" + matchedTitle; }
	// Of a line with a time: the same one only in the same song, at the same time.
	int64_t LineId(size_t line) const { return static_cast<int64_t>(std::hash<std::wstring>{}(std::format(L"{}|{}", Song(), lines[line].timeMs))); }
};

struct LyricsChanged { State lyrics; };   // counts only while matchedTitle / matchedArtist still play
struct LyricsCleared {};
using Event = std::variant<LyricsChanged, LyricsCleared>;

}
