---
name: pocket-project
description: "Pocket (pocket-rt) real-time music trainer and its wavtool warm-up CLI — goals, stack, and where we are"
metadata: 
  node_type: memory
  type: project
  originSessionId: ceb22744-e63c-4a55-b838-2b061fdccad5
  modified: 2026-08-13T12:59:54.612Z
---

**Pocket** is a C++20 portfolio project: a real-time practice
trainer for musicians. Plays a song at variable speed without pitch change, scores
drum/guitar timing against the track's beat grid in ms. Targets sub-5ms round-trip
latency and zero allocations in the audio callback. Threads: audio callback (hard
RT — no malloc/locks/syscalls/logging/exceptions), MIDI input, analysis, UI@60fps;
all cross-thread data via lock-free SPSC ring buffers and preallocated pools.
Stack: CMake + FetchContent, miniaudio, RtMidi, dr_wav/dr_mp3, Dear ImGui + GLFW,
Catch2, Google Benchmark. macOS, Apple Clang, CoreAudio.

It must be **defensible by the user in a technical interview** — that constraint
drives how we work, see [[pocket-working-agreement]].

**Repo:** git root is `~/Documents/code/pocket` (branch `main`), GitHub
`JohnnyCannelloni/pocket` — note the GitHub account name differs from the user's
own name. Monorepo layout: `wavtool/` now, `pocket-rt/` (the engine) later,
`docs/` for increment plans and a copy of these memory files.

**Warm-up first:** `wavtool`, a 3-day CLI at `~/Documents/code/pocket/wavtool/`,
whose code gets pasted into the engine later.
Subcommands: `info`, `gain`, `mono`, `trim`. Hand-rolled RIFF/WAV parser walking
chunks properly (no assumed offsets; handle LIST/fact before `data`), 16-bit PCM
only with a clear error otherwise, an `AudioBuffer` class, `std::span` views,
`std::optional`/Result for errors — **no exceptions in the parse path**.

**Status as of 2026-08-11: Increment 1 complete** (commit 2814e9f). CMake skeleton
only, no audio logic. `wavlib` STATIC + `wavtool` CLI + `wavtool_tests` (Catch2
v3.7.1 via FetchContent), single top-level CMakeLists.txt. A `wavtool_flags`
INTERFACE target carries `-Wall -Wextra -Werror -Wpedantic -Wshadow -Wconversion
-Wsign-conversion` plus ASan/UBSan in Debug, linked PRIVATE into our 3 targets so
flags never reach Catch2. Exit codes: 0 ok, 1 runtime error, 2 usage error.
Verified: builds warning-free, ctest 1/1, ASan runtime linked, 0/213 Catch2 TUs
carry -Werror. Env: CMake 4.4.0, Apple clang 16 arm64, Ninja (installed 2026-08-11).

**Next up — Increment 2:** the error type. `Result<T>` vs `std::optional` + error
enum, decided against the real failure modes of a WAV parse. Then: inc 3 RIFF
chunk walker, inc 4 `AudioBuffer` + span, inc 5 `info`, inc 6 gain/mono/trim,
inc 7 WAV writer.

**Open thread:** mid-explanation of CMake `PUBLIC`/`PRIVATE`/`INTERFACE` as *usage
requirements* (propagation along link edges, not access control) when we stopped
on 2026-08-11. User said "got it" but has not yet answered the quiz question.
Worth a quick check before starting inc 2.
