---
name: pocket-working-agreement
description: "How the user wants to be paired with on the Pocket/wavtool C++ project — short cycles, explain-then-code, quiz after each increment"
metadata: 
  node_type: memory
  type: feedback
  originSessionId: ceb22744-e63c-4a55-b838-2b061fdccad5
  modified: 2026-08-28T14:36:11.354Z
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
   leave anything to implement by myself as of now," so write everything.
   Re-confirmed 2026-08-14 when actually starting pocket-rt (user: "I don't write
   any of it") — Claude writes all three, including the hard parts.
5. **No speculative abstraction.** Concrete types first. No templates, concepts,
   or CRTP until two real use cases. No patterns for their own sake.
6. **Flag what they haven't hit yet** — memory ordering, cache-line padding,
   CoreAudio quirks — explicitly, rather than silently handling it.
7. Every increment: `-Wall -Wextra -Werror` clean, ASan/UBSan clean in Debug,
   TSan on anything threaded, and a test if testable.
8. **Verify with real output, not just tests.** For audio work specifically,
   generate a real file, actually play it, and have the user confirm by ear —
   this project treats "the tests pass" and "I heard it work" as different,
   both-required claims.

**Why:** the user is a CS grad with solid C++ *theory* (RAII, Rule of 5/0, move
semantics, memory layout) but almost no practical **build** experience, and the
project has to be defensible by them in an interview. How the work happens matters
as much as what gets built.

**How to apply:** bias hard toward simplicity — on 2026-08-11 they pushed back with
"make sure it's simple, no over-engineering and I can understand going over it,"
which correctly killed a 4-CMakeLists / 2-module / 13-warning-flag design in favor
of one CMakeLists and 7 flags. They repeated this instruction again on 2026-08-14
("don't try to over-engineer things, keep it simple and straight forward") after a
long unbroken building streak — worth re-reading as "you're still on track, stay
disciplined," not as a correction of a specific mistake. Prefer one readable file
over idiomatic-but-spread-out structure. Comment the *why*, not the what — though
note 2026-08-23's `cpp-comment-style` skill pushes further than this: even "why"
comments should be terse, not tutorial-length prose. Verify claims empirically and
show the output rather than asserting. When they answer a quiz with "I have no
idea," teach it plainly — that's an honest signal, not a failure. When told to
"work for longer periods of time" / "keep going," it's permission to complete
several increments and only check in at natural milestones (a working
end-to-end demo, a big design fork) rather than after every single file.

**Git discipline:** only commit when explicitly asked — confirmed 2026-08-14 when
the user pushed back on an unprompted "should I commit?" offer by asking a
scoping question instead ("what part of wavtool will we actually use later?").
When code is clearly going to be superseded or reused elsewhere, that's a
legitimate question to raise before committing, not a reason to skip asking.
