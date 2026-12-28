# Code conventions plan

[Roadmap](../roadmap.md#code-conventions) · [Build and module rules](../architecture.md)

Apply these rules to touched code. Keep broad formatting changes separate from behavioural fixes so reviewers can see which decisions changed.

## Review the test suite

1. Inventory the suites registered by `build/build.py` and the checks in `tests/build_test.py`. Record the behaviour, failure caught, fixture, execution environment and approximate runtime for each candidate. Include quick, desktop, screenshot and architecture-specific coverage.
2. Start with overlapping shortcut, full-screen, notification and tool flows. Compare event order, initial state, assertions and layer. A reducer test can prove state transitions while a click test proves the command reaches the reducer.
3. Classify candidates as keep, share setup, parameterize, merge or remove. Flag obsolete requirements, assertions that cannot fail and duplicate cases with identical inputs and observable outcomes. Document any unique coverage before proposing a change.
4. For a proposed removal, name the surviving test and demonstrate it catches the original failure using a known failing revision or a temporary local change where feasible. Keep uncertain cases and record the missing evidence. Treat hardware and timing cases separately.
5. Report recommendations before deleting tests. For approved changes run the affected suites and compare coverage and runtime. Preserve clear failure messages and independent fixtures.

| Candidate | Failure detected | Surviving coverage | Evidence | Recommendation |
| --- | --- | --- | --- | --- |
| Record suite and case | Include event order | Name case or gap | Reproduction and timing | Keep, share, merge or remove |

## Make state changes readable

- Use tabs for indentation. Match the surrounding file's line endings. Avoid unrelated whitespace changes.
- Use braces around multi-step branches. Replace comma expressions that change several fields with separate statements in the same evaluation order. Preserve short-circuiting and early returns.
- Name values by purpose, for example `selectedPages` and `availablePages`. Explain the reason for callback ordering, lifetime rules and platform exceptions in comments. Remove obsolete commentary when the constraint disappears.

## Make invalid combinations hard to express

Start at boundaries where integers currently have several meanings. Review page IDs versus statistics, menu actions versus command IDs, and shortcuts versus expansion reasons. Use scoped enums or small wrappers when confusion could change behaviour. Keep drawing indices simple.

Validate raw values at Windows, settings and persistence boundaries. Preserve numeric mappings and fallbacks. Test unknown values, missing pages and round trips before migrating another family.

## Own resources explicitly

Prefer existing RAII wrappers for handles and subscriptions. Pair each successful acquisition with its correct release operation immediately. Identify borrowed values and callback lifetimes. Stop new work, unregister callbacks and release dependencies in a safe order. Test partial initialization, repeated shutdown and late callbacks.

## Enforce project boundaries

1. Keep sources in `build/manifest.txt` dependency order. Preserve Windhawk's single translation unit and generated settings workflow.
2. Route shared state changes through the reducer and outside work through effects. Use shared code for genuine cross-feature dependencies.
3. Extend build checks for enforceable boundaries. Include a failing example and a valid example for each new check. Avoid brittle checks tied to incidental spelling.
4. Review the diff for unrelated formatting and generated-file edits. Run `python build/build.py --check` and the relevant tests for code changes. Update the architecture guide when a boundary changes.
