---
name: pocket-working-agreement
description: How the user wants to work on Pocket — as of 2026-12-14 the goal is shipping fast and simple; no quizzes
metadata:
  node_type: memory
  type: feedback
  originSessionId: 9a0e1109-1081-4109-92da-8db2b0d3e731
  modified: 2026-12-14T20:17:35.531Z
---

**Current (since 2026-12-14): ship as soon as possible, keep it simple.** The
user said: "we can stop with the quizzes cause my target is changed. I want to
ship this software as soon as possible and not over complicate things."

**Why:** the goal moved from "a portfolio project I can defend line by line in
an interview" to "a product that ships." Teaching overhead no longer pays for
itself.

**How to apply:**
- No quiz questions after increments. Short walkthroughs only when useful.
- Bias toward the smallest change that works for users; cut nice-to-haves,
  defer polish and architecture purity (e.g. the four-thread lock-free design)
  unless it blocks shipping.
- Still keep: `-Werror` clean, ASan/UBSan clean, tests for engine logic, and
  real-audio verification by the user's ear for anything audible — "tests
  pass" and "it sounds right" are both required.
- Still keep the code simple and idiomatic (no speculative abstraction, no
  templates without two real uses) — that's a shipping virtue too.
- Commit only when asked or when an approved plan includes the commit; push
  after committing (see [[pocket-project]]).

Background: the user is a CS grad with solid C++ theory but little practical
build experience. Earlier rules (short cycles, explain-before-code, quiz each
increment, flag new concepts) came from the interview goal and are retired.
