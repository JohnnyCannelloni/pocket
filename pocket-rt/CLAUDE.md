# pocket-rt

The real-time practice trainer: engine + GUI, as two independent subprojects, each with its own owner and its own `CLAUDE.md`:

- [`engine/`](engine/CLAUDE.md) -- audio I/O, DSP, WAV parsing, MIDI, timing analysis.
- [`ui/`](ui/CLAUDE.md) -- Dear ImGui + GLFW frontend.

## The boundary

The only thing `ui/` may depend on is `engine/include/pocket/*.hpp` -- the public API. Nothing in `engine/src/` is reachable from `ui/`, and nothing in `ui/` should be referenced from `engine/`.

If a UI feature needs an engine capability that doesn't exist yet, that's a change to `engine/include/pocket/*.hpp` (and its `.cpp`) made by the engine agent -- not something to work around from `ui/`.

## Shared files

`CMakeLists.txt`, `.gitignore`, and this file sit outside both directories and belong to neither agent alone. `CMakeLists.txt` holds only build-wide settings (compiler flags, sanitizers) and the two `add_subdirectory()` calls -- edit it only for changes that genuinely affect both sides.

wavtool (the sibling project, one level up) is unrelated and frozen; neither agent needs to touch it.
