# pocket-rt/ui

Dear ImGui + GLFW frontend: playback controls, waveform/timing display, file loading, everything visual.

## Boundary

Never edit anything under `../engine/`. Only `#include "pocket/*.hpp"` headers from `engine/include/pocket/` -- never reach into `engine/src/`.

If a feature needs an engine capability that doesn't exist yet (pause/seek on `Player`, querying playback position, exposing MIDI events, etc.), don't implement it here. Note the exact function/signature needed and get it added to `engine/include/pocket/*.hpp` -- that's the engine agent's file.

## What's already here

`src/main.cpp` is a minimal skeleton proving the link boundary works: opens a window, shows `pocket::version()` from the engine. It's a starting point, not a pattern worth preserving for its own sake -- replace it as real UI takes shape.

## Build

This target always needs `engine/` -- it links `pocket_engine` and includes its headers, so there's no standalone UI build. From `pocket-rt/`:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/ui/pocket-rt
```

## Style

Root `CLAUDE.md` plus the `cpp-coding-style` and `cpp-comment-style` skills apply here too.
