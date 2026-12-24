// What changes the weather.
namespace Reducer {

// True when an answer was asked for before the latest change of city or unit.
bool Outdated(const AppState& app, unsigned revision) {
    return static_cast<int>(revision - app.weather->revision) < 0;
}

Outcome Apply(AppState& app, Weather::Reset&& e, double) {
    app.weather.Set({{}, e.revision});
    return {.changed = true};
}

Outcome Apply(AppState& app, Weather::Fetched&& e, double) {
    if (Outdated(app, e.revision)) return {};
    app.weather.Set({std::move(e.weather), app.weather->revision});
    return {.changed = true};
}

Outcome Apply(AppState& app, Weather::Failed&& e, double) {
    if (Outdated(app, e.revision)) return {};
    return {.changed = !std::exchange(app.weather.Edit().requestFailed, true)};
}

Outcome Apply(AppState&, Weather::Awake&&, double) {   // whoever shows the reading hides it when it is too old
    return {.changed = true, .wake = Wake::Pop};
}

}  // namespace Reducer
