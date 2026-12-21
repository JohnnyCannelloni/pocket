# pocket-rt/ui

Dear ImGui + GLFW frontend: playback controls, waveform/timing display, file loading, everything visual.

## Boundary

Never edit anything under `../engine/`. Only `#include "pocket/*.hpp"` headers from `engine/include/pocket/` -- never reach into `engine/src/`.

If a feature needs an engine capability that doesn't exist yet (pause/seek on `Player`, querying playback position, exposing MIDI events, etc.), don't implement it here. Note the exact function/signature needed and get it added to `engine/include/pocket/*.hpp` -- that's the engine agent's file.

## What's already here

- `src/main.cpp`: window, fonts, logo and the frame loop.
- `src/app.cpp`: `PocketApp`, which holds the loaded song and the `Player`, and draws one section per method: Source, Waveform, Playback, transport and Trainer.
- `src/widgets.cpp`: the color palette and theme, plus the custom-drawn parts (waveform, timing bar, transport LED, cards). Use the palette rather than new color literals.

Speed, Metronome, Loop, Sensitivity, Grid and Latency apply live. Count-in is read on Play and Resume. Input can't change while a song plays, and Play reconnects the MIDI device by name. Each frame `update_timing()` moves the Player's beats and the hits (from the mic or MIDI) into a `pocket::TimingScorer`.

`loaded_buffer_` is declared before `player_` in `PocketApp` because `Player` holds a pointer into it.

## Build

This target always needs `engine/` -- it links `pocket_engine` and includes its headers, so there's no standalone UI build. From `pocket-rt/`:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/ui/pocket-rt
```

## Style

Root `CLAUDE.md` plus the `cpp-coding-style` and `cpp-comment-style` skills apply here too.
