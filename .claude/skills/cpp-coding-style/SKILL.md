---
name: cpp-coding-style
description: Produces clear, pragmatic, idiomatic C++ that feels like code from a well-maintained human-written systems project rather than over-engineered generated code. Use automatically whenever writing, modifying, or refactoring C++ in this project.
---

# Human C++ Coding Style

Write C++ like an experienced engineer working on a small-to-medium systems
codebase.

Optimize for:

1. correctness
2. clarity
3. maintainability
4. predictable performance
5. simplicity

Do not optimize for looking clever.

## Match the existing codebase

Before writing new code:

- inspect nearby files
- follow existing naming conventions
- follow existing formatting
- reuse existing abstractions where they make sense
- preserve the architecture unless there is a good reason to change it

Do not introduce a new style simply because you prefer it.

## Prefer simple code

Use the simplest implementation that cleanly solves the problem.

Prefer:

```cpp
if (!device) {
    return false;
}

device->start();
return true;