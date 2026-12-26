// Feeds the weather parser whatever the fuzzer comes up with (see build/build.py --fuzz).
void Expect(bool ok) { if (!ok) __builtin_trap(); }

extern "C" int FuzzOne(const uint8_t* data, size_t size) {
    const std::string body(reinterpret_cast<const char*>(data), size);
    Weather::Snapshot w;
    if (!Weather::Wttr::Parse(body, INT_MIN, &w, 1.75e9)) return 0;
    for (const bool imperial : {false, true}) {
        const float shown = w.Shown(false, imperial);
        Expect(std::isfinite(shown) && shown >= -200 && shown <= 200);
    }
    Expect(w.city.size() <= 40 && w.hourCount >= 0 && w.hourCount <= static_cast<int>(w.hours.size()));
    Weather::LookFor(w);
    return 0;
}
