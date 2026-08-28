---

name: commit-style
description: Writes simple, natural, and very short Git commit messages. Use whenever creating or suggesting a commit message.
------------------------------------------------------------------------------------------------------------------------------

# Commit Message Style

Write commit messages that are short, clear, and natural.

## Rules

* Prefer 2–6 words.
* Use lowercase unless a proper noun requires capitalization.
* Use imperative wording.
* Describe the actual change, not the process.
* Do not add periods.
* Do not include unnecessary explanations.
* Do not mention files unless useful.
* Do not use emojis.
* Do not use generated-sounding phrases.
* Do not include a commit body unless explicitly requested.

## Prefer

```text
add audio buffer
```

```text
fix playback timing
```

```text
handle device shutdown
```

```text
refactor voice mixing
```

```text
remove unused sampler
```

```text
add wav decoding
```

## Avoid

```text
Implement comprehensive audio buffer management functionality
```

```text
Add support for handling audio device shutdown gracefully
```

```text
Refactor the voice mixing system for improved maintainability
```

```text
Updated audio engine code
```

## Choosing the message

Describe the most important user-visible or architectural change.

If several tiny changes belong to one logical change, summarize that change instead
of listing everything.

For example, if a commit adds a ring buffer, changes the callback to use it, and
adds tests:

```text
add audio ring buffer
```

not:

```text
add ring buffer and update callback and tests
```

## Final check

Before returning a commit message, ask:

"Can this be said clearly in fewer words?"

If yes, shorten it.

Default to one line and keep it boring.
