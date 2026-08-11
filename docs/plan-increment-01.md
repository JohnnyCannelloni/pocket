# wavtool — Increment 1: CMake skeleton + runnable stub

## Context

`wavtool` is a 3-day warm-up CLI before Pocket proper. Its code (RIFF/WAV parser,
`AudioBuffer`, error handling) gets pasted into `pocket-rt` later, so the build
hygiene we establish here is what Pocket inherits.

Increment 1 builds **no audio logic at all**. The goal is a build you can defend
line by line: a static lib, a CLI that links it, a Catch2 test that runs under
`ctest`, `-Werror` on our code only, sanitizers in Debug. Everything after this
adds files to a skeleton already proven to compile, link, run, and test.

**Environment confirmed:** empty dir, CMake 4.4.0, Apple clang 16 (arm64-darwin24),
Homebrew at `/opt/homebrew`, Ninja **not installed**.

**Decisions locked:** own subdir `pocket/wavtool/`; install Ninja; Catch2 now via
FetchContent; I write all the code.

---

## Simplifications from my first draft

You said no over-engineering, and the first draft had some. Cut:

- **Four CMakeLists down to one.** No `src/CMakeLists.txt`, `app/`, `tests/`.
  One top-level file, ~70 lines, readable top to bottom in one screen. We split
  it when there's a second consumer — not before (your rule 5).
- **Two `cmake/` modules down to zero.** The warnings and sanitizer flags were
  going into separate `cmake/*.cmake` files. That's ~15 lines each of ceremony.
  Both fold into one INTERFACE target declared inline.
- **13 warning flags down to 7.** You asked for `-Wall -Wextra -Werror`. I'm
  adding exactly three more, each with a one-line reason, not a wall of them.
- **Dropped** the `WAVTOOL_BUILD_TESTS` option and its auto-off-when-subproject
  logic. Speculative — there is no subproject yet.

---

## Layout

```
pocket/wavtool/
  CMakeLists.txt              the whole build
  include/wavtool/version.hpp
  src/version.cpp             -> wavlib (STATIC)
  app/main.cpp                -> wavtool (executable)
  tests/test_version.cpp      -> wavtool_tests
  .gitignore
```

Six files. `include/wavtool/` is attached to `wavlib` as a `PUBLIC` include dir so
the app and tests inherit the path and nobody writes `#include "../../include/..."`.

---

## The one design decision worth defending

All our flags go into a single INTERFACE target:

```cmake
add_library(wavtool_flags INTERFACE)
target_compile_options(wavtool_flags INTERFACE
  -Wall -Wextra -Werror -Wpedantic
  -Wshadow            # shadowed locals — a real bug source in nested DSP loops
  -Wconversion        # int16_t -> float narrowing must be written, not implied
  -Wsign-conversion)  # size_t <-> int in buffer indexing
```

linked `PRIVATE` into `wavlib`, `wavtool`, `wavtool_tests` — and nothing else.

The alternative is global `add_compile_options()` / `CMAKE_CXX_FLAGS`, which is
one line shorter. It's also wrong: global flags leak into everything FetchContent
pulls in, and `-Werror` on Catch2's source is a build that breaks on somebody
else's deprecation warning. wavtool has one dependency; Pocket will have five.

Sanitizers go on the same target, guarded by `if(CMAKE_BUILD_TYPE STREQUAL "Debug")`:
`-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined`,
added to **both** `target_compile_options` and `target_link_options`.

**Calls I made rather than re-asking:** keeping `-Wconversion` (in DSP, every
narrowing conversion is a place a bug hides; being forced to write
`static_cast<float>(s)` is the point — one line to delete if it becomes a tax),
and doing `git init` + `.gitignore` (portfolio project, better to have history
from commit one).

---

## The code

**`version.hpp` / `version.cpp`** — one function,
`std::string_view wavtool::version() noexcept`, returning `"wavtool 0.1.0"`.
Hardcoded; no `configure_file` until there's a reason. It exists so `wavlib` has
a real symbol and the link is genuinely exercised.

**`app/main.cpp`** — recognises the four subcommand names (`info`, `gain`, `mono`,
`trim`) plus `--version` / `--help`. Implements none of them. Sets the exit-code
convention for the whole tool:

| code | meaning |
|---|---|
| 0 | success |
| 1 | runtime failure (bad file, unsupported format) |
| 2 | usage error (unknown/missing subcommand, wrong arity) |

Known subcommand → `wavtool: 'info' not implemented yet` on stderr, exit 1.
Unknown or missing → usage, exit 2.

**`tests/test_version.cpp`** — one `TEST_CASE` asserting `version()` is non-empty
and starts with `"wavtool"`. Deliberately trivial: it tests the build, not the code.

Catch2 comes in via `FetchContent_Declare(... GIT_TAG v3.7.1 GIT_SHALLOW TRUE)`,
with `catch_discover_tests()` so each `TEST_CASE` becomes its own `ctest` entry.

---

## Things I'm flagging as probably new (your rule 6)

I'll explain each as we hit it rather than handle it silently:

1. **`PUBLIC`/`PRIVATE`/`INTERFACE` in `target_link_libraries` are *usage
   requirements*, not access control.** This is what makes the layout above work,
   and it's the most-asked modern-CMake interview question.
2. **CMake 4 dropped support for `cmake_minimum_required(VERSION <3.5)`.** Yours
   is 4.4.0. Catch2 v3.7 is fine, but this *will* bite in Pocket when we fetch
   something older — RtMidi is the likely candidate. Worth knowing the symptom early.
3. **Sanitizer flags must be on the compile *and* link line.** Compile-only links
   fine and fails at runtime in confusing ways.
4. **macOS ASan** links `libclang_rt.asan_osx_dynamic.dylib` — we'll verify with
   `otool -L` rather than trust the flag.

---

## Verification (I run these and show you the output)

```sh
brew install ninja                                   # one-time, needs your OK
cd pocket/wavtool
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

1. `./build/wavtool` → usage on stderr, `$?` is **2**
2. `./build/wavtool --version` → `wavtool 0.1.0`, exit **0**
3. `./build/wavtool info x.wav` → not-implemented message, exit **1**
4. `./build/wavtool bogus` → usage, exit **2**
5. `ctest --test-dir build --output-on-failure` → 1 test, passing
6. **Proof `-Werror` is scoped correctly:** grep `build/compile_commands.json` —
   `-Werror` on `version.cpp` and `main.cpp`, on **zero** Catch2 translation
   units. Concrete evidence for the INTERFACE-target decision above.
7. **Proof sanitizers are live:** `otool -L build/wavtool | grep asan`.

No TSan — nothing is threaded yet.

---

## Then I stop and quiz you

Per your rule 3, one interview-grade question on what we just wrote: the
visibility keywords in `target_link_libraries` and why `wavtool_flags` is
`INTERFACE`. I won't start increment 2 until you've answered.

---

## Roadmap (orientation only, not this increment)

- **Inc. 2** — the error type: `Result<T>` vs `std::optional` + error enum,
  decided against the real failure modes of a WAV parse. No exceptions.
- **Inc. 3** — RIFF chunk walker: `id`/`size` pairs, skip `LIST`/`fact`, odd-size
  padding, locate `fmt ` and `data`. Tests over hand-built byte arrays.
- **Inc. 4** — `AudioBuffer` (Rule of 0 over `std::vector`) + `std::span` views.
- **Inc. 5** — `info`. **Inc. 6** — `gain`/`mono`/`trim`. **Inc. 7** — WAV writer.
