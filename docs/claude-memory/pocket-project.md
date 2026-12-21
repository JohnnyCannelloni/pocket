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

Goal changed 2026-12-14: **ship as soon as possible**, keep it simple — see
[[pocket-working-agreement]].

**Repo:** git root `~/Documents/code/pocket` (branch `main`), GitHub
`JohnnyCannelloni/pocket` (private; the account name differs from the user's
own name, which once caused confusion). Push after committing unless told
otherwise.

**Layout:** `pocket-rt/engine/` (all audio/DSP/MIDI; public contract is
`engine/include/pocket/*.hpp` only) and `pocket-rt/ui/` (`main.cpp` window,
`app.cpp` PocketApp, `widgets.cpp` theme and drawing). Each has its own nested `CLAUDE.md`. `pocket-rt/demo/` holds
a demo groove MP3.

**Subagents:** `audio-engine` (owns engine/) and `frontend` (owns ui/).
Dispatch: `Agent(subagent_type: ..., isolation: "worktree")`. **Sharp edge:**
a worktree is created from the last *commit*, not the working tree — always
commit to main before dispatching, and tell the agent to run
`git merge main --ff-only` first. Integration: check the worktree's
merge-base against main → `cp` changed files into the real tree → build →
ctest → verify by hand → commit → push. Remove finished worktrees *and* their
`worktree-agent-*` branches afterwards (16 had piled up by Dec 2026).

**Status as of 2026-12-21:**
- Working and confirmed by the user's ear ("works amazing"): WAV(16-bit)/MP3
  load, beat tracking (`track_beats` → `BeatGrid`), streaming playback via
  `PlaybackStream` (live WSOLA in the audio callback): live speed, seamless
  section loop (drag on waveform + Loop checkbox), live metronome on tracked
  beats, Play/Pause/Stop. Release build: ~0.02 ms per 512-frame render.
  Debug (ASan) can drop out — use `build_release` for listening.
- 2026-12-21 cleanup at the user's request ("simplify, more down to earth"):
  removed unused engine code (trim/concat, resample, offline WSOLA and click
  track, `detect_tempo_bpm`, `write_file`, `Player::restart`), split the UI,
  rewrote the README. MIDI input kept: user hasn't decided on it.
  Then moved all resources to RAII and fixed a MidiInput shutdown crash.
  User re-tested the trainer afterwards: works.
- 2026-12-20: Open… file dialog (nativefiledialog-extended) and Count-in
  checkbox shipped. Timing trainer built (audio input only): duplex miniaudio
  device, `OnsetDetector`, beats/hits on one output-frame clock through an
  SPSC ring, `TimingScorer` + `estimate_latency` (circular mean, so delays
  longer than half a beat work), TRAINER card with Calibrate.
- User's first trainer test used AirPods Pro and scored nothing: Bluetooth
  round trip is a few hundred ms and wobbles, and Calibrate then clamped the
  latency to 0 (fixed). Confirmed by the user on wired headphones
  2026-12-21: "works good". MIDI input (e-kits) offered as a follow-up — it only removes the
  input-side delay, not Bluetooth output delay.
- 2026-12-21: MIDI input added to the trainer (Input menu: Off / Microphone /
  device names; `StreamClock` maps system time to output frames). Checked with a
  virtual MIDI port: scores within 0.2 ms. Not yet tried on a real device. Next
  step the user asked for: a real Mac app (`Pocket.app`).
- **v1 scope decided 2026-12-19: ship only once the timing trainer is in**
  ("that's the heart of the application"). Packaging/signing come after it.
- Shipping not done: UI loads the logo from an absolute source-tree path
  (`POCKET_UI_ASSETS_DIR`), no .app bundle, no code signing. User hasn't yet
  said what v1 includes or how it's distributed.
- Known: at the default 1280x900 window the TRAINER card is below the fold.
