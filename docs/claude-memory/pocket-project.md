---
name: pocket-project
description: "Pocket (pocket-rt) real-time music trainer — goals, stack, structure, multi-agent workflow, and where we are"
metadata: 
  node_type: memory
  type: project
  originSessionId: ceb22744-e63c-4a55-b838-2b061fdccad5
  modified: 2026-08-28T17:30:20.668Z
---

**Pocket** is a C++20 portfolio project: a real-time practice
trainer for musicians. Plays a song at variable speed without pitch change, scores
drum/guitar timing against the track's beat grid in ms. Targets sub-5ms round-trip
latency and zero allocations in the audio callback. Threads: audio callback (hard
RT — no malloc/locks/syscalls/logging/exceptions), MIDI input, analysis, UI@60fps;
all cross-thread data via lock-free SPSC ring buffers and preallocated pools.
Stack: CMake + FetchContent, miniaudio, RtMidi, Dear ImGui + GLFW, Catch2. Google
Benchmark planned but not wired in. macOS, Apple Clang, CoreAudio/CoreMIDI.

It must be **defensible by the user in a technical interview** — that constraint
drives how we work, see [[pocket-working-agreement]].

**Repo:** git root is `~/Documents/code/pocket` (branch `main`), GitHub
`JohnnyCannelloni/pocket` (private — a 404 to unauthenticated API requests is
expected/correct, not a sign anything is wrong) — note the GitHub account name
differs from the user's own name, which caused real confusion once (user
couldn't find the repo because they were browsing under their personal
account). Remote is kept in sync — push after committing unless told otherwise.

**wavtool removed 2026-08-28.** It was the warm-up CLI (RIFF/WAV parser,
`AudioBuffer`, `info`/`gain`/`mono`/`trim`) that predated `pocket-rt`; its
reusable pieces were copied into `pocket-rt/engine` early on. Once that
happened it never changed again, and the user had me delete the directory
outright once its purpose was clearly served — still fully recoverable via
git history if ever needed, just not in the working tree.

**pocket-rt is split into two independent subprojects for parallel multi-agent
work**, each with its own nested `CLAUDE.md`:
- `pocket-rt/engine/` — audio I/O, DSP, WAV parsing, MIDI. Public contract with
  the UI: `engine/include/pocket/*.hpp` only, nothing in `engine/src/`.
- `pocket-rt/ui/` — Dear ImGui + GLFW frontend.

**Two custom Claude Code subagents do the actual feature work now**:
`.claude/agents/audio-engine.md` (owns `engine/`) and `.claude/agents/frontend.md`
(owns `ui/`). Both required adding `name`/`description` YAML frontmatter before
Claude Code would recognize them as invokable subagent types — the user's raw
files had none. Dispatch pattern that works: `Agent(subagent_type: "audio-engine"
| "frontend", isolation: "worktree", ...)`, run in background, both directions
in one message for true parallelism.

**Known sharp edge, hit 3 times in a row**: `isolation: "worktree"` creates the
worktree from git *history* (last commit), not from uncommitted working-tree
state. Early on the whole engine/ui split sat uncommitted for a while, so the
first two dispatched agents got worktrees on the *old* pre-split layout. One
agent (frontend, first time) correctly stopped and asked rather than guessing.
One agent (audio-engine, WSOLA task) adapted silently and built real, good,
fully-tested work in the *wrong* location — salvageable (its files didn't
reference paths, so a straight copy into the right location worked), but wastes
a dispatch cycle. A later agent self-healed via `git merge main --ff-only`
before starting, which is the best of the three behaviors. **Always commit
pending work to `main` before dispatching a worktree-isolated agent**, and the
task prompt should tell the agent to verify/sync its worktree against `main`
at the very start rather than assume it's fresh.

**Integration workflow that's worked well**: agent finishes → check its
worktree's `git log`/`merge-base` against current `main` → if aligned, plain
`cp` the changed/new files into the real tree (no messy merge needed) → build →
`ctest` → manually re-verify the specific thing that changed (run the CLI, run
the MIDI probe, relaunch the GUI) → commit (short `commit-style` message) →
push. Redundant/superseded worktrees under `.claude/worktrees/` can be deleted
once ported; harmless to leave too.

**Engine, working and verified (real audio/MIDI, not just tests)**: WAV
load/parse/play (`Player`, wraps `ma_device`, Rule of 5 not 0 — the one class
owning a real OS resource); `add_click_track` (synthesized metronome, mixed +
clamped); `resample_speed` (naive, pitch shifts — superseded for the CLI/UI's
actual speed control); `wsola_stretch` (cross-correlation-based splice
alignment, weight-normalized overlap-add, pitch-preserving — confirmed by ear:
tempo changes, pitch does not); MIDI capture (`parse_midi_message` pure/tested,
`MidiInput` RAII over RtMidi, plain mutex queue — deliberately not the
lock-free SPSC ring buffer yet, since no real-time consumer exists to justify
it; verified structurally, needs a human with real hardware for full
confirmation).

**In flight (dispatched, not yet landed)**: `Player` pause/resume + restart;
automatic BPM/tempo detection (onset-strength autocorrelation, period only —
explicitly *not* full beat-phase tracking) feeding a `speed = target/detected`
helper, so the user can request a target practice BPM directly instead of an
arbitrary multiplier, with the metronome using that same target BPM so the two
can't drift out of sync. User explicitly chose auto-detection over manually
typing the source BPM, understanding it's the harder, real-DSP option.

**UI, working**: single-screen transport — file path load with duration/rate/
channel display, Metronome checkbox + BPM (renamed from "Click track" per user
feedback — reads better), Speed as a slider (was a less-discoverable DragFloat,
changed per user feedback), Play (rebuilds the pipeline fresh each press:
metronome mixed in before WSOLA stretch, so the click stays locked to tempo
changes), disabled+tooltipped Pause noting the engine gap, indeterminate
pulsing "Playing/Stopped" LED (deliberately not fake progress — `finished()` is
the only queryable state right now). `PocketApp::processed_buffer_` declared
before `player_` on purpose: `Player::create` stores a raw pointer into the
buffer it's given, so the buffer must outlive it — real lifetime handling, not
hand-waved. A visual polish pass (custom color theme + real font instead of
ImGui's stock dark theme/bitmap font + layout hierarchy) is in flight too, per
explicit user request ("better colors and fonts... more user friendly").

**Not started at all**: the actual timing scorer. MIDI capture and a beat-grid
data structure (not the audio-only click track) are prerequisites; also
missing is any link between `MidiInput`'s wall-clock timestamps and playback's
own timeline, the deviation-computation logic itself, any UI surface for it,
and the whole "Analysis" thread from the architecture. This is the project's
actual headline scoring feature and the biggest remaining gap.

**Environment note**: this shell has no macOS Screen Recording permission, so
`screencapture` fails — can't visually verify the GUI directly. Verification
proxy: launch it, confirm the process stays alive (not an instant crash),
check memory footprint looks like a real GLFW/ImGui window, then ask the user
to look at their own screen. `gh` CLI is not installed in this environment
either.
