# Dynamic Islet

A Windhawk mod in C++. Read `docs/architecture.md` before changing how something works.

## Prototype first

For a new design, animation, or behavior, or a fix that changes how something looks or feels, make an interactive prototype before touching `src/`. Wait for me to pick a version.

- Prefer an interactive demo in the chat itself. Use one HTML file in `prototypes/` when it needs more than fits there, such as a full page, files, or a lot of room.
- Draw it at the island's real size and colors.
- Make it work, not just look right. Every control does what it says, and animations keep the real timing and interruptions.
- Give it the controls that help judge this change. For animations: replay, slow motion, spring sliders, and interrupting halfway. For behavior: buttons that set off each event or state.
- Show the current version next to the new one, and 2 or 3 options when the choice is open.
- Use the same spring numbers as `src/core/motion.cpp`, and show them so they can be copied over.
- Skip the prototype when there is nothing to choose, such as a crash or a wrong number.

## Working on the code

- Don't guess how something works now, what an API promises, or what the architecture intends; read the code or the docs. If it's still unclear and the answer would change the design, ask first.
- Edit `src/` and `mod/`, never `dist/`. Run `python build/build.py` to rebuild it.
- Follow the conventions in `docs/code-conventions.md` for the code being changed.
- There are no headers: a new file goes in `build/manifest.txt`, after everything it uses.
- Colors, sizes, and springs come from `src/ui/tokens.cpp` and `src/ui/island_ui.cpp`.
- SVG icons will be provided as needed where possible. When drawing one from Windows' Fluent icons instead, say which icon it is and where it's used, so it can be swapped for a custom one.
- Animations must respect `ReduceMotion()`, and the island must draw nothing at rest.
- Use Sonnet subagents for implementation as needed.

## Saving context

- For a bug review or any question that means reading across several modules, send Sonnet subagents to map it out first.
- Give each one a specific question and area. Ask for a short answer with `file:line` references, not pasted code.
- Treat what they report as leads: read the cited code before calling something a bug or changing it.
- Don't read or search `dist/`, and leave it out of diffs: `git diff -- . ':!dist'`.

## Clean code

- Fix the cause, not the symptom. No special cases or delays that hide a problem.
- Look for existing code to reuse first. Code that two modules need goes in a shared folder.
- Follow the architecture: only the reducer changes `AppState`, effects do the outside work, and modules don't call each other.
- Keep each function and file to one job, with names that need no explanation.
- Remove what the change leaves unused (old code, settings, and comments).
- Keep the change to what was asked. If you find a bug along the way that is clearly wrong and has a small, contained fix, fix it too, and say so separately in your summary. Mention anything bigger, or anything where how it should behave is a choice, and leave it.
- If the clean solution needs a bigger restructure, say so before starting.

## Before saying it's done

- Review the whole diff for bugs, and fix what you find.
- Go through the interactions the change touches: hovering, clicking, scrolling, and dragging, interrupting an animation halfway, an alert arriving in the middle, switching tabs quickly, full-screen apps, more than one monitor, and animations turned off.
- Add a test for a fixed bug or new behavior where one is practical. Extend an existing test when the new check belongs to the same behavior and setup, and give distinct behaviors their own tests. Test a regression at the lowest level that reliably reproduces it.
- While working, run `python build/build.py --check` and `--test --quick`, and `--test clicks` for input changes. Run `loop`, `motion`, and `shots` only when drawing, animation, or the island's loop changed. Changes to docs or readmes alone need no tests.
- Committing needs no more tests if those passed on the same files. When work is split into several commits, only check that each one builds.
- Run the full `--test` once before a push, on what is being pushed, or when I ask.
- Run `--shots` only after a change that is meant to show.
- Update `docs/architecture.md` if the structure changed.
- Add changes to the current version's section of `changelog.md`, as short plain lines without periods. It is for users: add only what they would notice, and merge related fixes into one line. Leave out rare timing cases, tiny visual fixes, fixes to something new in the same version, and changes to code, tests, or docs.
- Say what was not tested. Anything that needs the real Windhawk is for me to try: list it, and don't claim it works.

## Commits

- Before committing, show me the draft commit message and changelog update, and wait for my OK.
- Give each fix or feature its own commit, with its tests, docs, and changelog line if it needs one.
- Bundle small changes, such as wording, labels, appearance, and changelog edits. Leave them uncommitted until there is enough to group, or I ask, or a push needs them.
- Unpushed commits may be regrouped or amended to fold in a follow-up. Don't rewrite pushed commits.
- Write the message as one or two short, plain lines that says what changes. You can refer to previous commit messages for ideas.

## Readmes

- `mod/readme.md` is what Windhawk shows: full `raw.githubusercontent.com` image links and no HTML comments. A new picture shows only once it is on `main`.
- `readme.md` is for GitHub, where relative links are fine.
