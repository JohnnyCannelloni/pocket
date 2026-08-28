# pocket

A real-time practice trainer for musicians, in C++20.

Plays a song at variable speed without changing pitch, and scores the player's
drum/guitar timing against the track's beat grid in milliseconds. Design targets
are sub-5ms round-trip latency and **zero allocations in the audio callback**.

## Layout

| Path | What |
|---|---|
| [`pocket-rt/`](pocket-rt/) | The trainer. Two independent subprojects, one per agent — see [`pocket-rt/CLAUDE.md`](pocket-rt/CLAUDE.md). |
| [`pocket-rt/engine/`](pocket-rt/engine/) | Audio I/O, DSP (resampling, click track, WSOLA), WAV parsing, MIDI input. |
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

Stack: CMake + FetchContent, miniaudio (CoreAudio backend), RtMidi (CoreMIDI
backend), Dear ImGui + GLFW, Catch2. Google Benchmark planned but not yet wired
in. Developed on macOS with Apple Clang.

## Build

Requires CMake ≥ 3.25, a C++20 compiler, and Ninja.

```sh
cd pocket-rt
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
./build/ui/pocket-rt          # the GUI
./build/engine/pocket_engine_cli <file.wav> [bpm] [speed]   # engine CLI
./build/engine/pocket_midi_probe [port]                      # list/print MIDI events
```

Pass `-DPOCKET_BUILD_UI=OFF` to build and test just the engine, skipping
GLFW/Dear ImGui entirely — see `pocket-rt/engine/CLAUDE.md`.

Debug builds are ASan + UBSan instrumented. All first-party code compiles under
`-Wall -Wextra -Werror -Wpedantic -Wshadow -Wconversion -Wsign-conversion`,
scoped to a `pocket_flags` INTERFACE target so they never reach vendored
dependencies.

## Status

Engine: WAV loading, playback, a metronome click track, WSOLA time-stretching
(tempo changes without the pitch shift a naive resampler would introduce), and
MIDI input capture all work, verified against real audio output and real MIDI
hardware. UI: a working player screen (load, play, metronome, speed control).

In progress: pause/resume + restart on the engine's `Player`, and automatic
BPM detection so a target practice tempo can be requested directly instead of
an arbitrary speed multiplier.

Not started: the actual timing scorer — comparing captured MIDI hits against
the song's beat grid and flagging early/late hits. MIDI capture and (once it
lands) BPM detection are the prerequisites; the comparison logic and the
"Analysis" thread itself don't exist yet.

wavtool, an earlier warm-up CLI (RIFF/WAV parsing, gain/mono/trim), served its
purpose and was removed from the tree — still recoverable from git history if
needed, but not part of the active project.
