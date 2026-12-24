// What changes the lyrics. Those of a song that is over by now are dropped.
namespace Reducer {

Outcome Apply(AppState& app, Lyrics::LyricsChanged&& e, double) {
    const auto& media = *app.media;
    if (media.title != e.lyrics.matchedTitle || media.artist != e.lyrics.matchedArtist) return {};
    app.lyrics.Set(std::move(e.lyrics));
    return {.changed = true};
}

Outcome Apply(AppState& app, Lyrics::LyricsCleared&&, double) {
    app.lyrics.Set({});
    return {.changed = true};
}

}  // namespace Reducer
