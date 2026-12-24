// A value the island asked Windows to change. It shows what was asked for at once, until Windows reports the same, or
// something else after `patience` seconds.
template <typename T>
struct Pending {
    T reported{};
    std::optional<T> wanted;
    double wantedAt = 0.0;
    bool again = false;   // asked before the last answer came: what is reported next may still be about that one

    T Shown() const { return wanted.value_or(reported); }
    void Want(T value, double now) {
        again = wanted.has_value() && !std::is_floating_point_v<T>;   // a slider asks all the time
        wanted = value;
        wantedAt = now;
    }
    // True when what is shown changed.
    bool Report(T value, double now, double patience) {
        const T before = Shown();
        reported = value;
        const bool settled = !again || now - wantedAt > kSettle;
        if (wanted && ((settled && Agree(value, *wanted)) || now - wantedAt > patience)) wanted.reset();
        return Shown() != before;
    }
    // Until when it waits for an answer. Never, with nothing asked for.
    double Until(double patience) const { return wanted ? wantedAt + patience : std::numeric_limits<double>::infinity(); }
    bool Over(double now, double patience) const { return now > Until(patience); }
    // Goes back to what Windows says. True when that changes what is shown.
    bool GiveUp() { return wanted && *std::exchange(wanted, std::nullopt) != reported; }
    bool operator==(const Pending&) const = default;

   private:
    static constexpr double kSettle = 0.7;
    static bool Agree(T a, T b) {
        if constexpr (std::is_floating_point_v<T>) return std::fabs(a - b) < 0.005f;   // Windows rounds a volume to a step
        else return a == b;
    }
};
