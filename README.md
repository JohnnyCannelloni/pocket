# pocket

A real-time practice trainer for musicians, in C++20.

Plays a song at variable speed without changing pitch, and scores the player's
drum/guitar timing against the track's beat grid in milliseconds. Design targets
are sub-5ms round-trip latency and **zero allocations in the audio callback**.

## Layout

| Path | What |
|---|---|
| [`wavtool/`](wavtool/) | Warm-up CLI, done and frozen. Hand-rolled RIFF/WAV parser, `AudioBuffer`, gain/mono/trim. Its reusable code moved into `pocket-rt/engine`. |
| [`pocket-rt/`](pocket-rt/) | The trainer itself. Two independent subprojects, one per agent — see [`pocket-rt/CLAUDE.md`](pocket-rt/CLAUDE.md). |
| [`pocket-rt/engine/`](pocket-rt/engine/) | Audio I/O, DSP (resampling, click track, WSOLA), WAV parsing, and (soon) MIDI input + timing analysis. |
| [`pocket-rt/ui/`](pocket-rt/ui/) | Dear ImGui + GLFW frontend. |
| [`docs/`](docs/) | Increment plans and working notes. |

## Intended architecture

Four threads, no locks between them:

- **Audio callback** — decode-ahead → time-stretch (WSOLA) → mix click → out.
  Hard real-time: no malloc, no locks, no syscalls, no logging, no exceptions.
- **MIDI input** — timestamps incoming note-on events.
- **Analysis** — aligns onsets to the grid, computes deviation statistics.
- **UI** — 60fps, best effort.

All cross-thread data moves through lock-free SPSC ring buffers and preallocated
pools.

Stack: CMake + FetchContent, miniaudio (CoreAudio backend), Dear ImGui + GLFW,
Catch2. RtMidi and Google Benchmark planned but not yet wired in. Developed on
macOS with Apple Clang.

## Build

Requires CMake ≥ 3.25, a C++20 compiler, and Ninja.

```sh
cd pocket-rt
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
./build/ui/pocket-rt          # the GUI
./build/engine/pocket_engine_cli <file.wav> [bpm] [speed]   # engine CLI
```

Pass `-DPOCKET_BUILD_UI=OFF` to build and test just the engine, skipping
GLFW/Dear ImGui entirely — see `pocket-rt/engine/CLAUDE.md`.

wavtool builds the same way from `wavtool/`, but it's finished and not under
active development.

Debug builds are ASan + UBSan instrumented. All first-party code compiles under
`-Wall -Wextra -Werror -Wpedantic -Wshadow -Wconversion -Wsign-conversion`,
scoped to a `pocket_flags` INTERFACE target so they never reach vendored
dependencies.

## Status

wavtool is complete. In `pocket-rt`: WAV loading, playback, a metronome click
track, and naive speed-shifting all work end to end, verified against real
audio output. Next up is WSOLA — time-stretching without the pitch shift the
naive resampler currently introduces.
