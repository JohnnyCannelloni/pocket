---
name: pocket-working-agreement
description: "How the user wants to be paired with on the Pocket/wavtool C++ project — short cycles, explain-then-code, quiz after each increment"
metadata: 
  node_type: memory
  type: feedback
  originSessionId: ceb22744-e63c-4a55-b838-2b061fdccad5
  modified: 2026-08-11T18:15:09.927Z
---

Rules the user set for pairing on [[pocket-project]]:

1. **Short cycles.** One small reviewable increment per turn (~one file or one
   function). Never multiple subsystems at once. Stop and wait after each.
2. **Explain before coding.** State what and why in a few sentences *before*
   writing code. Name any tradeoff and give the alternative.
3. **Quiz after each increment.** One pointed interview-grade question about the
   code just written. Don't move on until answered.
4. **Originally reserved for the user to hand-write** (review only, don't write):
   the SPSC lock-free ring buffer, the fixed-size audio arena/pool, the WSOLA
   time-stretch core. **Relaxed 2026-08-11** — user said "I don't think you should
   leave anything to implement by myself as of now," so write everything. None of
   the three are in wavtool anyway; **check in once before writing them in Pocket**
   to see if the original rule is back on.
5. **No speculative abstraction.** Concrete types first. No templates, concepts,
   or CRTP until two real use cases. No patterns for their own sake.
6. **Flag what they haven't hit yet** — memory ordering, cache-line padding,
   CoreAudio quirks — explicitly, rather than silently handling it.
7. Every increment: `-Wall -Wextra -Werror` clean, ASan/UBSan clean in Debug,
   TSan on anything threaded, and a test if testable.

**Why:** the user is a CS grad with solid C++ *theory* (RAII, Rule of 5/0, move
semantics, memory layout) but almost no practical **build** experience, and the
project has to be defensible by them in an interview. How the work happens matters
as much as what gets built.

**How to apply:** bias hard toward simplicity — on 2026-08-11 they pushed back with
"make sure it's simple, no over-engineering and I can understand going over it,"
which correctly killed a 4-CMakeLists / 2-module / 13-warning-flag design in favor
of one CMakeLists and 7 flags. Prefer one readable file over idiomatic-but-spread-out
structure. Comment the *why*, not the what. Verify claims empirically and show the
output rather than asserting. When they answer a quiz with "I have no idea," teach
it plainly — that's an honest signal, not a failure.
