// Cover stack
//
// A new cover fades in on top of the old ones. Those stay solid underneath, so nothing shows through halfway. Plain
// logic, no drawing (tests/cover_stack_test.cpp).
class CoverStack {
   public:
    static constexpr double kArriveSec = 0.9;   // start to finish
    static constexpr double kWaitSec = 0.8;     // a player can name the song before it has the cover: wait this long
    static constexpr size_t kMaxLayers = 4;
    struct Layer {
        uint64_t id = 0;   // the image's generation; 0 is the app's icon, for a song without a cover
        double at = 0.0;
    };

    // Call before drawing. True while something is still arriving, or while waiting for a cover.
    bool Show(uint64_t id, double now) {
        if (layers_.empty()) {
            layers_.push_back({id, now - kArriveSec / MotionSpeed()});   // the first one doesn't fade in
            return false;
        }
        if (layers_.back().id == id) {
            missingSince_ = -1.0;
        } else {
            if (id == 0 && missingSince_ < 0.0) missingSince_ = now;
            if (id != 0 || now - missingSince_ >= kWaitSec) {
                layers_.push_back({id, now});
                missingSince_ = -1.0;
            }
        }
        // Covers under one that has fully arrived are hidden.
        for (size_t i = layers_.size(); i-- > 1;) {
            if (MotionSince(layers_[i].at, now) < static_cast<float>(kArriveSec)) continue;
            layers_.erase(layers_.begin(), layers_.begin() + i);
            break;
        }
        if (layers_.size() > kMaxLayers) layers_.erase(layers_.begin());
        return layers_.size() > 1 || missingSince_ >= 0.0;
    }
    const std::vector<Layer>& Layers() const { return layers_; }   // bottom to top
    void Clear() { *this = CoverStack{}; }

   private:
    std::vector<Layer> layers_;
    double missingSince_ = -1.0;
};
