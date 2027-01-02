namespace Reducer {

Outcome Apply(AppState& app, System::Sampled&& e, double now) {
	using namespace System;
	Readings& r = e.readings;
	r.past = app.system->past;
	r.past.erase(r.past.begin(), LineFrom(r.past, now));
	if (r.valid) r.past.push_back({now, {r.cpu, std::max(r.gpu, 0.0f), r.mem, r.disk, static_cast<float>(r.netDownBps), static_cast<float>(std::max(r.battery, 0))},
									static_cast<float>(r.diskReadBps + r.diskWriteBps), static_cast<float>(r.netUpBps), r.drive});
	app.system.Set(std::move(r));
	return {.changed = true};
}

}
