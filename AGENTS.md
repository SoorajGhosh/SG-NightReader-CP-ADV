# Instructions for coding agents

1. Read `docs/CONTEXT.md`, then the top of `docs/CHANGELOG.md`.
2. Before finishing, add a changelog entry (what changed, why, tested, not tested) and update
   `docs/CONTEXT.md` if a decision, limit or next step changed.
3. For a release, set `PROJECT_VER` in `CMakeLists.txt`; the startup screen reads it. Every update raises
   the last number (1.0.1, 1.0.2). Only the maintainer decides on a new major or minor version.

- "Works in the simulator" is not "works on the device". Record which one is true.
- Do not change `book_state_t` without a migration: it loses every saved place. Settings are text and can grow.
- Keep the `/.nightreader` folder name on the SD card, even though the project was renamed: saved places live there.
- Keep hardware access behind `main/hal/hal.h`, so the simulator keeps working.
- This is a public repository: no books, personal details or local paths.
