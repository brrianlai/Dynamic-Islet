# Code conventions

[Roadmap](roadmap.md) · [Build and module rules](architecture.md)

Apply these rules to touched code. Keep broad formatting changes separate from behavioural fixes so reviewers can see which decisions changed.

## Conventions for ongoing changes

The [architecture guide](architecture.md) describes the implemented boundaries.

### Readable state changes

- Indent `src/` with tabs at four columns, and changed blocks in `tests/` too. Preserve line endings and alignment. Keep formatting-only changes separate.
- Use braces for multi-step branches and one statement per state change. Keep evaluation order, short-circuiting and early returns intact.
- Name values by purpose, such as selected and available pages. Explain unusual ordering, borrowing and platform constraints where they arise.

### Types and validation

- Validate Windows input, settings and stored menu values before using them. Preserve numeric IDs and stored page names. Cover unknown values, missing pages and round trips. Don't check again for values that only the mod's own code makes.
- Keep System pages separate from statistic indices. Use scoped shortcut IDs for dispatch and the existing expansion decision type for behaviour. Menu callbacks already express actions directly. Keep drawing indices simple.

### Resource ownership

- Pair handles and subscriptions with an owner as soon as setup succeeds. Document borrowed handles and ensure callbacks cannot outlive captured data.
- Register a drain before accepting its first item. Release cancelled captures outside queue locks before signalling idle. Stop accepting work before releasing dependencies. Verify partial setup, late callbacks and repeated shutdown. Retain the bounded wait for unresponsive drivers.

### Moving text

A label is recognized from one frame to the next by its words and font, so it stays the same one when its room changes or another page draws it. In a list that can show the same words twice, give each row a stable key, such as a reminder ID or a lyric index within its song, and use the same key wherever that row is drawn. Keep separate alignment histories for incoming and outgoing content.

### Build and state boundaries

- List every source once in dependency order and keep generated settings in the single-file build. Publish state through the store, change it in reducers and return effects for outside work.
- Put what only the tests or the test menu use between `// @testing` markers.
- Keep positive and negative examples for each build rule. Inspect the source diff, regenerate the distribution through the build and run the checks for affected code. Update the architecture guide when ownership changes.

### Regression cases to preserve

| Suite | Distinct failure to reproduce |
| --- | --- |
| `island` | A second output switch precedes the first rebind. Cover a write that triggers the lookup and a refresh that finishes before the write. |
| `tasks` and `exit` | A queued capture must be released even if its destructor posts again. Separately verify partial initialization, shutdown and restart without replay. |
| `text_motion` | Check the largest single-frame change during zoom and exact resting pixels. Exercise width changes, removal of the first visible row, insertion and reordering. |
| `clicks` and `loop` | Confirm that the action reaches the displayed target and that the island stops requesting frames once motion settles. |
