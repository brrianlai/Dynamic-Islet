// What changes the System tab's numbers.
namespace Reducer {

Outcome Apply(AppState& app, System::Sampled&& e, double now) {
    using namespace System;
    Readings& r = e.readings;
    r.past = app.system->past;
    std::erase_if(r.past, [now](const Past& p) { return now - p.at > kMinute + 5.0; });   // a little more, so the line runs on to the edge
    if (r.valid) r.past.push_back({now, {r.cpu, std::max(r.gpu, 0.0f), r.mem, r.disk, static_cast<float>(r.netDownBps), static_cast<float>(std::max(r.battery, 0))},
                                    static_cast<float>(r.diskReadBps + r.diskWriteBps)});
    app.system.Set(std::move(r));
    return {.changed = true};
}

}  // namespace Reducer
