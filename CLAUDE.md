# Dynamic Islet

A Windhawk mod in C++. Read `docs/architecture.md` before changing how something works.

## Prototype first

For a new design, animation, or behavior, or a fix that changes how something looks or feels, make an interactive prototype before touching `src/`. Wait for me to pick a version.

- Prefer an interactive demo in the chat itself. Use one HTML file in `prototypes/` when it needs more than fits there, such as a full page, files, or a lot of room.
- Draw it at the island's real size and colors.
- Give it the controls that help judge this change. For animations: replay, slow motion, spring sliders, and interrupting halfway. For behavior: buttons that set off each event or state.
- Show the current version next to the new one, and 2 or 3 options when the choice is open.
- Use the same spring numbers as `src/core/motion.cpp`, and show them so they can be copied over.
- Skip the prototype when there is nothing to choose, such as a crash or a wrong number.

## Working on the code

- Edit `src/` and `mod/`, never `dist/`. Run `python build/build.py` to rebuild it.
- There are no headers: a new file goes in `build/manifest.txt`, after everything it uses.
- Colors, sizes, and springs come from `src/ui/tokens.cpp` and `src/ui/island_ui.cpp`.
- SVG icons will be provided as needed where possible. When drawing one from Windows' Fluent icons instead, say which icon it is and where it's used, so it can be swapped for a custom one.
- Animations must respect `ReduceMotion()`, and the island must draw nothing at rest.

## Clean code

- Fix the cause, not the symptom. No special cases or delays that hide a problem.
- Look for existing code to reuse first. Code that two modules need goes in a shared folder.
- Follow the architecture: only the reducer changes `AppState`, effects do the outside work, and modules don't call each other.
- Keep each function and file to one job, with names that need no explanation.
- Remove what the change leaves unused: old code, settings, and comments.
- Keep the change to what was asked. Mention other problems instead of fixing them along the way.
- If the clean solution needs a bigger restructure, say so before starting.

## Before saying it's done

- Review the whole diff for bugs, and fix what you find.
- Go through the interactions the change touches: hovering, clicking, scrolling, and dragging, interrupting an animation halfway, an alert arriving in the middle, switching tabs quickly, full-screen apps, more than one monitor, and animations turned off.
- Add a test for a fixed bug or new behavior where one is practical.
- Run `python build/build.py --check` and `--test` (`--test clicks loop` runs only those).
- Run `--shots` only after a change that is meant to show, never to make a failing test pass.
- Update `docs/architecture.md` if the structure changed.
- Say what was not tested, and what I should try in Windhawk itself.

## Readmes

- `mod/readme.md` is what Windhawk shows: full `raw.githubusercontent.com` image links and no HTML comments. A new picture shows only once it is on `main`.
- `README.md` is for GitHub, where relative links are fine.
