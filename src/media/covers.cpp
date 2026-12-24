// The song's cover
//
// A player often names a new song before it has the cover, and may first hand out the one before. So a cover is looked at
// again for a while, and read only when it is another one (tests/covers_test.cpp).
namespace Media {

PixelsRef DecodeCover(const std::vector<uint8_t>& bytes) {
    BitmapPixels pixels;
    if (!DecodeImage(bytes, kCoverSide, &pixels)) return {};
    pixels.colours = SampleCoverColours(pixels);
    return PixelsRef(std::move(pixels));
}

bool OtherSong(const State& a, const State& b) {
    return a.sourceAppUserModelId != b.sourceAppUserModelId || a.title != b.title || a.artist != b.artist || a.albumTitle != b.albumTitle;
}

class SongCover {
   public:
    using Decode = PixelsRef (*)(const std::vector<uint8_t>&);
    explicit SongCover(Decode decode = DecodeCover) : decode_(decode) {}

    // Gives `next` the cover there already is for its song. `last` is what the look before found.
    void Follow(State& next, const State& last, double now) {
        const bool other = OtherSong(next, last);
        if (!other && last.art) {
            Put(next, last.art, last.artChangedAt);
        } else {
            bytes_.clear();
            // Back to another app that is still at the song it was.
            const auto kept = kept_.find(next.sourceAppUserModelId);
            if (next.sourceAppUserModelId != last.sourceAppUserModelId && kept != kept_.end() && !OtherSong(kept->second.song, next)) {
                Put(next, kept->second.song.art, kept->second.song.artChangedAt);
                bytes_ = kept->second.bytes;
            }
        }
        if (other) dueUntil_ = now + 1.5;
        if (other || (next.playing.reported && !last.playing.reported)) {
            settlesUntil_ = now + 10.0;
            lookAt_ = now;
        }
    }
    bool Due(double now) const { return now >= lookAt_; }
    // What the player has now; nothing if it has none or it couldn't be read.
    void Take(State& next, std::vector<uint8_t> bytes, double now) {
        lookAt_ = now + (now < settlesUntil_ ? 1.0 : next.playing.reported ? 15.0 : 60.0);
        if (!bytes.empty() && bytes != bytes_) {
            if (PixelsRef art = decode_(bytes)) {
                Put(next, std::move(art), now);
                bytes_ = std::move(bytes);
            }
        }
        if (!next.art) {
            if (now < dueUntil_) lookAt_ = now + 0.15;
        } else if (kept_.size() < kMostKept || kept_.contains(next.sourceAppUserModelId)) {
            Kept& kept = kept_[next.sourceAppUserModelId];
            if (!(kept.song.art == next.art)) kept.bytes = bytes_;
            kept.song = next;
        }
    }
    // A new song's cover may come any moment.
    bool Awaited(const State& song, double now) const { return song.available && !song.art && now < dueUntil_; }
    // Seconds until a look that shouldn't wait for the player to say something.
    double NextLook(const State& song, double now) const { return song.available && now < settlesUntil_ ? lookAt_ - now : 1e9; }

   private:
    static void Put(State& song, PixelsRef art, double changedAt) {
        song.art = std::move(art);
        song.artGeneration = song.art->generation;
        song.artChangedAt = changedAt;
    }

    // The last one of each app, so switching back shows it at once.
    static constexpr size_t kMostKept = 8;
    struct Kept { State song; std::vector<uint8_t> bytes; };
    std::unordered_map<std::wstring, Kept> kept_;
    std::vector<uint8_t> bytes_;   // of the cover on show
    double lookAt_ = 0.0, settlesUntil_ = 0.0, dueUntil_ = 0.0;
    Decode decode_;
};

}  // namespace Media
