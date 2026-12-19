# pocket-rt/ui

Dear ImGui + GLFW frontend: playback controls, waveform/timing display, file loading, everything visual.

## Boundary

Never edit anything under `../engine/`. Only `#include "pocket/*.hpp"` headers from `engine/include/pocket/` -- never reach into `engine/src/`.

If a feature needs an engine capability that doesn't exist yet (pause/seek on `Player`, querying playback position, exposing MIDI events, etc.), don't implement it here. Note the exact function/signature needed and get it added to `engine/include/pocket/*.hpp` -- that's the engine agent's file.

## What's already here

`src/main.cpp` is the whole app, one file: a `PocketApp` class with Source (path input, Load, an Open... file dialog via nativefiledialog-extended, and drag-and-drop), Waveform (peaks, beat ticks, playhead, drag to select a loop region), and Playback (Metronome, Count-in, Loop, Practice BPM, Speed, Play/Pause/Stop) sections. Speed, Metronome and Loop apply live through `Player`; Count-in is read on Play and Resume. The theme is a small set of named color constants at the top of the file, taken from the logo in `assets/logo_icon.png`; use those rather than new literals.

`PocketApp` member order matters: `loaded_buffer_` is declared before `player_` because `Player` holds a pointer into it.

## Build

This target always needs `engine/` -- it links `pocket_engine` and includes its headers, so there's no standalone UI build. From `pocket-rt/`:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/ui/pocket-rt
```

## Style

Root `CLAUDE.md` plus the `cpp-coding-style` and `cpp-comment-style` skills apply here too.
