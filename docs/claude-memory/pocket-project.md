---
name: pocket-project
description: "Pocket (pocket-rt) real-time music trainer — goals, stack, structure, multi-agent workflow, and where we are"
metadata:
  node_type: memory
  type: project
  originSessionId: 9a0e1109-1081-4109-92da-8db2b0d3e731
  modified: 2026-12-14T12:36:58.459Z
---

**Pocket** is a C++20 portfolio project: a practice trainer for drummers and
guitarists. Load a song, change speed without changing pitch, a metronome that
sits on the song's beats, and (the headline feature) feedback on whether the
player is ahead of / behind the beat, in ms. Targets sub-5ms latency and zero
allocations in the audio callback. Stack: CMake + FetchContent, miniaudio,
RtMidi, dr_mp3, Dear ImGui + GLFW, stb_image, Catch2. macOS, Apple Clang.

It must be **defensible by the user in a technical interview** — that drives
how we work, see [[pocket-working-agreement]].

**Repo:** git root `~/Documents/code/pocket` (branch `main`), GitHub
`JohnnyCannelloni/pocket` (private; the account name differs from the user's
own name, which once caused confusion). Push after committing unless told
otherwise.

**Layout:** `pocket-rt/engine/` (all audio/DSP/MIDI; public contract is
`engine/include/pocket/*.hpp` only) and `pocket-rt/ui/` (one file,
`src/main.cpp`). Each has its own nested `CLAUDE.md`. `pocket-rt/demo/` holds
a demo groove MP3.

**Subagents:** `audio-engine` (owns engine/) and `frontend` (owns ui/).
Dispatch: `Agent(subagent_type: ..., isolation: "worktree")`. **Sharp edge:**
a worktree is created from the last *commit*, not the working tree — always
commit to main before dispatching, and tell the agent to run
`git merge main --ff-only` first. Integration: check the worktree's
merge-base against main → `cp` changed files into the real tree → build →
ctest → verify by hand → commit → push. Remove finished worktrees *and* their
`worktree-agent-*` branches afterwards (16 had piled up by Dec 2026).

**Status as of 2026-12-14:**
- Working: WAV(16-bit)/MP3 load, Player with pause/resume, WSOLA stretch
  (pitch preserved, confirmed by ear), click track, BPM detection
  (autocorrelation, average tempo only), trim/concat, MIDI capture. UI:
  drag-drop load, waveform + playhead, segment re-stretch, Metronome/Practice
  BPM/Speed, Play/Pause/Restart, teal theme + logo.
- Everything is processed up front on Play (UI thread), not streamed; speed
  changes need stop + replay. The README's four-thread lock-free design is the
  target, not reality.
- **In progress — beat tracking** (plan approved 2026-12-14): metronome drifts
  because BPM is hop-quantized and clicks start at 0:00. Fix: Ellis-style DP
  beat tracker → `BeatGrid{bpm, beat_seconds}` in tempo.hpp; UI stretches
  first then mixes clicks at `beat/speed`, draws beat ticks on the waveform.
  Engine then UI, via the two agents.
- Not started: the timing scorer (needs the beat grid, MIDI-timestamp ↔
  playback-time link, latency compensation). Guitarists need audio input,
  which doesn't exist yet — MIDI only covers e-drums.
- Known minor bug: `Player::restart()` races the callback's cursor store
  (unused by the UI).
