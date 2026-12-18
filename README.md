# pocket

A real-time practice trainer for musicians, in C++20.

Plays a song at variable speed without changing pitch, and scores the player's
drum/guitar timing against the track's beat grid in milliseconds. Design targets
are sub-5ms round-trip latency and **zero allocations in the audio callback**.

## Layout

| Path | What |
|---|---|
| [`pocket-rt/`](pocket-rt/) | The trainer. Two independent subprojects, one per agent — see [`pocket-rt/CLAUDE.md`](pocket-rt/CLAUDE.md). |
| [`pocket-rt/engine/`](pocket-rt/engine/) | Audio I/O, WAV/MP3 decoding, DSP (WSOLA time-stretch, click track, tempo detection, trim/concat), MIDI input. |
| [`pocket-rt/ui/`](pocket-rt/ui/) | Dear ImGui + GLFW frontend. |
| [`pocket-rt/demo/`](pocket-rt/demo/) | A short demo groove to load into the app. |
| [`docs/`](docs/) | Increment plans and working notes. |

## Intended architecture

This is the target design, not what runs today -- see Status below.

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

To use the app, build Release. Debug is far slower at changing speed:

```sh
cd pocket-rt
cmake -S . -B build_release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build_release
./build_release/ui/pocket-rt
```

For development, build Debug and run the tests:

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

Working:

- **Engine:** WAV (16-bit PCM) and MP3 loading; playback with pause/resume;
  WSOLA time-stretching (tempo changes without the pitch shift a naive
  resampler would introduce); a synthesized metronome click; automatic BPM
  detection; trim/concat buffer edits; MIDI note capture.
- **UI:** load by path or drag-and-drop, waveform with playhead, Metronome +
  Practice BPM + Speed controls, Play/Pause/Restart, and re-stretching a
  selected segment of the waveform at its own speed.

How it runs today: everything is processed up front. Pressing Play applies the
click track and time-stretch to the whole song, then the audio callback just
copies from that finished buffer (no allocation or locks on the audio thread).
Changing speed means stopping and playing again. The streaming, four-thread
design above is still the target.

In progress: beat tracking. BPM detection currently reports only an average
tempo, and the click starts at 0:00 rather than on the song's first beat, so
the metronome drifts against the music. The fix finds the time of every beat.

Not started: the timing scorer -- comparing captured hits against the beat
grid and flagging early/late ones. It needs the beat grid above, a link
between MIDI timestamps and the playback timeline, and latency compensation.
Audio input (for guitarists without MIDI) doesn't exist yet either.

wavtool, an earlier warm-up CLI (RIFF/WAV parsing, gain/mono/trim), served its
purpose and was removed from the tree — still recoverable from git history if
needed, but not part of the active project.
