// Feeds the weather parser whatever the fuzzer comes up with (see build/build.py --fuzz).
void Expect(bool ok) { if (!ok) __builtin_trap(); }

extern "C" int FuzzOne(const uint8_t* data, size_t size) {
    const std::string body(reinterpret_cast<const char*>(data), size);
    for (bool fahrenheit : {false, true}) {
        Weather::Snapshot w;
        if (!Weather::Wttr::Parse(body, fahrenheit, INT_MIN, &w, 1.75e9)) continue;
        Expect(std::isfinite(w.temperature) && w.temperature >= -130 && w.temperature <= 160 && w.city.size() <= 40);
        Expect(w.hourCount >= 0 && w.hourCount <= static_cast<int>(w.hours.size()));
        Weather::LookFor(w);
    }
    return 0;
}
