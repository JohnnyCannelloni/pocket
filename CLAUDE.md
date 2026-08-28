# Audio Engine Development Guidelines

This project is a modern C++ audio engine.

## General philosophy

- Prefer simple, idiomatic C++ over clever abstractions.
- Match the existing codebase before introducing new patterns.
- Keep implementations readable and easy to explain.
- Avoid unnecessary abstraction and premature generalization.
- Comments should explain intent, assumptions, and non-obvious decisions rather than obvious code.

## Real-time audio

Code running on the audio thread must avoid:

- dynamic allocation
- blocking locks
- filesystem access
- console logging
- waiting on condition variables
- potentially blocking OS operations

Prefer predictable and bounded work inside the audio callback.