# pocket-rt/engine

Audio I/O, DSP, WAV parsing, file I/O, error handling -- and, going forward, MIDI input and timing analysis.

## Boundary

Never edit anything under `../ui/`. The only thing `ui/` may see of this directory is `include/pocket/*.hpp` -- that's the entire public contract. Everything in `src/` is a private implementation detail.

Changing a signature in `include/pocket/*.hpp` is a breaking change for the UI side. Keep the change, make sure this directory still builds -- updating `ui/` to match is the UI agent's job, not yours.

## Real-time constraints

`Player::Impl::data_callback` in `src/player.cpp` (and anything it calls) runs on the audio thread -- that includes `PlaybackStream::render` and friends: no allocation, no locks (controls arrive through the atomics in `Impl`), no logging, no syscalls, no exceptions -- see the root `CLAUDE.md`. Everything else here (parsing, DSP transforms like `resample_speed`/`add_click_track`, file I/O) runs off that thread and has no such constraint.

## Build and test independently

From `pocket-rt/`:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DPOCKET_BUILD_UI=OFF
cmake --build build
ctest --test-dir build --output-on-failure
```

Skips fetching GLFW/Dear ImGui entirely.

## Style

Root `CLAUDE.md` plus the `cpp-coding-style` and `cpp-comment-style` skills apply here. Match the existing files (`error.hpp`, `result.hpp`, `riff.cpp`, ...) before introducing a new pattern.
