# pocket

A real-time practice trainer for musicians, in C++20.

Plays a song at variable speed without changing pitch, and scores the player's
drum/guitar timing against the track's beat grid in milliseconds. Design targets
are sub-5ms round-trip latency and **zero allocations in the audio callback**.

## Layout

| Path | What |
|---|---|
| [`wavtool/`](wavtool/) | Warm-up CLI: hand-rolled RIFF/WAV parser, `AudioBuffer`, gain/mono/trim. Its code moves into the main engine. |
| `pocket-rt/` | The trainer itself. Not started yet. |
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

Planned stack: CMake + FetchContent, miniaudio (CoreAudio backend), RtMidi,
dr_wav/dr_mp3, Dear ImGui + GLFW, Catch2, Google Benchmark. Developed on macOS
with Apple Clang.

## Build

Requires CMake ≥ 3.25, a C++20 compiler, and Ninja.

```sh
cd wavtool
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

Debug builds are ASan + UBSan instrumented. All first-party code compiles under
`-Wall -Wextra -Werror -Wpedantic -Wshadow -Wconversion -Wsign-conversion`;
those flags are scoped to a `wavtool_flags` INTERFACE target so they never reach
vendored dependencies.

## Status

`wavtool` increment 1 complete — build skeleton, lib/app/test targets, no audio
logic yet. Next: the parse-path error type. See
[`docs/plan-increment-01.md`](docs/plan-increment-01.md).
