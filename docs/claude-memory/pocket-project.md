---
name: pocket-project
description: "Pocket (pocket-rt) real-time music trainer and its wavtool warm-up CLI — goals, stack, structure, and where we are"
metadata: 
  node_type: memory
  type: project
  originSessionId: ceb22744-e63c-4a55-b838-2b061fdccad5
  modified: 2026-08-28T14:35:48.188Z
---

**Pocket** is a C++20 portfolio project: a real-time practice
trainer for musicians. Plays a song at variable speed without pitch change, scores
drum/guitar timing against the track's beat grid in ms. Targets sub-5ms round-trip
latency and zero allocations in the audio callback. Threads: audio callback (hard
RT — no malloc/locks/syscalls/logging/exceptions), MIDI input, analysis, UI@60fps;
all cross-thread data via lock-free SPSC ring buffers and preallocated pools.
Stack: CMake + FetchContent, miniaudio, Dear ImGui + GLFW, Catch2. RtMidi and
Google Benchmark are planned but not yet wired in. macOS, Apple Clang, CoreAudio.

It must be **defensible by the user in a technical interview** — that constraint
drives how we work, see [[pocket-working-agreement]].

**Repo:** git root is `~/Documents/code/pocket` (branch `main`), GitHub
`JohnnyCannelloni/pocket` — note the GitHub account name differs from the user's
own name.

**wavtool — done, frozen** (`wavtool/`). Hand-rolled RIFF/WAV parser, `AudioBuffer`
(int16_t), `Result<T>`/`ParseError` error handling, and a working CLI
(`info`/`gain`/`mono`/`trim`), all verified end-to-end against real WAV files.
Its purpose was served the moment its reusable pieces (error/result/riff/io)
were copied into `pocket-rt/engine` — not moved, *copied*, deliberately: wavtool's
own CLI still depends on all of them, and the two projects have different
lifecycles (wavtool won't change again). Not under active development.

**pocket-rt — the real engine, split for parallel multi-agent work as of
2026-08-24.** The user runs two separate Claude Code agents against this repo
going forward, one per subdirectory below — if git status ever shows unexpected
changes under engine/ or ui/ in a future session, that's likely the other
agent's concurrent work, not stray/accidental edits. Two independent
subprojects, each with its own nested `CLAUDE.md` and its own owning agent:

- `pocket-rt/engine/` — audio I/O, DSP, WAV parsing, file I/O, error handling;
  MIDI input and timing analysis land here later. Public contract with the UI:
  `engine/include/pocket/*.hpp` only, nothing in `engine/src/`.
- `pocket-rt/ui/` — Dear ImGui + GLFW frontend. Currently a minimal skeleton
  (`ui/src/main.cpp`) that opens a window and shows `pocket::version()`, proving
  the link boundary — not real UI yet.

Top-level `pocket-rt/CMakeLists.txt` holds only shared build settings
(`pocket_flags` — warnings + sanitizers) and `add_subdirectory(engine)` /
`add_subdirectory(ui)`, gated by `POCKET_BUILD_UI` (engine always builds; UI
can't build standalone since it links `pocket_engine`). Both subdirectories
declare their own FetchContent deps independently (engine: miniaudio, Catch2;
ui: GLFW, Dear ImGui — pinned to `0.11.25`/`v3.7.1`/`3.4`/`v1.92.9`
respectively, each version-checked against the actual upstream repo before
pinning, not assumed from memory). Dear ImGui ships no CMakeLists.txt at all
(by design) — populated via `FetchContent_Populate` and built as a small
in-tree static library from its core `.cpp`s + GLFW/OpenGL3 backends.

**pocket_engine's `AudioBuffer` uses `float`** normalized to `[-1, 1]`
(divide by 32768, not 32767 — int16_t's negative range is one wider, so 32768
is the constant that never lets a sample overshoot the boundary), unlike
wavtool's `int16_t` version — this feeds resampling/mixing math, not offline
editing.

**Working, verified against real audio output (user confirmed by ear each
time):** WAV load → parse → play (`Player`, wraps one `ma_device`, the one
class in the project where Rule of 0 doesn't apply — real OS resource, hand-
written move ctor/assignment, Rule of 5); a metronome click track
(`add_click_track`, synthesized not loaded, mixed in and clamped to `[-1,1]`);
naive speed change (`resample_speed`, linear interpolation — pitch shifts
along with tempo, confirmed audibly). Click track is mixed in *before*
resampling so it stays locked to the music through a speed change.

**Next up:** WSOLA — same speed-change idea as `resample_speed` but with
overlap-add windowing so tempo changes without dragging pitch along with it.
Reuses `resample_speed`'s interpolation rather than replacing it outright.
Then MIDI input (RtMidi) and the beat-grid timing scorer.

**Style skills active as of 2026-08-23:** `.claude/skills/cpp-coding-style` and
`cpp-comment-style` (both **truncated files** — cut off mid-sentence inside an
unclosed code fence, worth the user checking) plus `commit-style` (complete).
Applied as a pass across both projects: comments tightened from
tutorial-length "why" explanations down to terser production-codebase style,
no logic changes. `commit-style` (short, lowercase, imperative, no body)
applies going forward only — existing commit messages were not rewritten.
