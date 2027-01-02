namespace Reducer {

// An answer that was asked for before the latest change of city.
bool Outdated(const AppState& app, unsigned revision) {
	return static_cast<int>(revision - app.weather->revision) < 0;
}

Outcome Apply(AppState& app, Weather::Reset&& e, double) {
	app.weather.Set({{}, e.revision});
	return {.changed = true};
}

Outcome Apply(AppState& app, Weather::Asked&& e, double) {
	if (Outdated(app, e.revision) || !app.weather->requestFailed) return {};   // it only tells after a failure
	return {.changed = !std::exchange(app.weather.Edit().checking, true)};
}

Outcome Apply(AppState& app, Weather::Fetched&& e, double) {
	if (Outdated(app, e.revision)) return {};
	app.weather.Set({std::move(e.weather), app.weather->revision});
	return {.changed = true};
}

Outcome Apply(AppState& app, Weather::Failed&& e, double) {
	if (Outdated(app, e.revision)) return {};
	Weather::State& w = app.weather.Edit();
	++w.failures;
	const bool checked = std::exchange(w.checking, false), other = std::exchange(w.unknownPlace, e.unknownPlace) != e.unknownPlace;
	const bool first = !std::exchange(w.requestFailed, true);
	return {.changed = first || checked || other};
}

Outcome Apply(AppState&, Weather::Awake&&, double) {   // whoever shows the reading hides it when it is too old
	return {.changed = true, .wake = Wake::Pop};
}

}
