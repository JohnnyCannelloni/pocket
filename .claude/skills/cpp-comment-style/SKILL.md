---
name: cpp-comment-style
description: Applies a simple, concise, human C++ commenting style. Use automatically whenever writing, modifying, refactoring, or reviewing C++ code in this project.
---

# C++ Comment Style

Write comments like an experienced engineer maintaining a real codebase.

## Core principle

Comments should explain information that is not already obvious from the code.

Prefer readable code over comments.

Do not comment every function, variable, branch, or line.

## What to comment

Comment when it helps explain:

- why a decision was made
- a non-obvious assumption
- an important invariant
- an edge case
- unusual ownership or lifetime behavior
- thread-safety or synchronization requirements
- real-time audio constraints
- DSP/math that is not immediately obvious
- behavior required by an external API or audio backend
- a workaround that would otherwise look unnecessary

## What not to comment

Do not write comments that simply translate the code into English.

Bad:

```cpp
// Increment the frame index
++frameIndex;

// Check if the buffer is empty
if (buffer.empty()) {
    return;
}