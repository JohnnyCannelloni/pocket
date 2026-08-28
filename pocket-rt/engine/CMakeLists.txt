# pocket_engine -- audio I/O, WAV parsing, and DSP (resampling, click track,
# WSOLA). MIDI input and timing analysis land here too.
# No UI code lives in this directory, and nothing in here includes anything
# from ui/ -- the boundary runs the other way, see include/pocket/*.hpp.

# ---------------------------------------------------------------------------
# miniaudio -- the audio device backend (CoreAudio on macOS). Ships its own
# CMakeLists.txt exposing a `miniaudio` target, so FetchContent_MakeAvailable
# just works like it does for Catch2. It loads CoreAudio via dlopen()
# internally rather than needing -framework link flags from us.
# ---------------------------------------------------------------------------
FetchContent_Declare(miniaudio
  GIT_REPOSITORY https://github.com/mackron/miniaudio.git
  GIT_TAG        0.11.25
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(miniaudio)

# ---------------------------------------------------------------------------
# pocket_engine -- the library. All real code lives here so the CLI and
# tests share one implementation, and so ui/ links against exactly this.
# ---------------------------------------------------------------------------
add_library(pocket_engine STATIC
  src/version.cpp
  src/error.cpp
  src/riff.cpp
  src/io.cpp
  src/audio_buffer.cpp
  src/wav.cpp
  src/player.cpp
  src/click_track.cpp
  src/resample.cpp
  src/wsola.cpp)

# PUBLIC: pocket_engine compiles with this include path, AND so does anything
# that links pocket_engine -- ui/ included. That is the only reason any
# consumer can say #include "pocket/version.hpp" without a relative path,
# and it's the entire contract between engine/ and ui/: these headers, and
# nothing under src/.
target_include_directories(pocket_engine PUBLIC include)

# PUBLIC: C++20 is part of pocket_engine's interface -- its headers use span
# and string_view, so consumers must compile as C++20 too.
target_compile_features(pocket_engine PUBLIC cxx_std_20)

# PRIVATE: our warnings are how *we* build, not a condition we impose on
# anyone who links us. miniaudio is PRIVATE too -- it's an implementation
# detail behind player.cpp, never named in a public pocket/ header, so
# nothing needs miniaudio's own include path or symbols except pocket_engine
# itself. CMake still adds it to the final executables' link line
# automatically even though it's PRIVATE, because pocket_engine is STATIC.
target_link_libraries(pocket_engine PRIVATE pocket_flags miniaudio)

# ---------------------------------------------------------------------------
# A small CLI for exercising the engine directly (load/play/click/speed)
# without the GUI -- useful for manual testing while working on engine/.
# ---------------------------------------------------------------------------
add_executable(pocket_engine_cli tools/main.cpp)
target_link_libraries(pocket_engine_cli PRIVATE pocket_engine pocket_flags)

# ---------------------------------------------------------------------------
# Tests. FetchContent clones and builds Catch2 as part of our build, so there is
# nothing to install by hand and the version is pinned in this file.
# ---------------------------------------------------------------------------
FetchContent_Declare(Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG        v3.7.1
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(Catch2)

add_executable(pocket_engine_tests
  tests/test_version.cpp
  tests/test_result.cpp
  tests/test_riff.cpp
  tests/test_io.cpp
  tests/test_audio_buffer.cpp
  tests/test_wav.cpp
  tests/test_click_track.cpp
  tests/test_resample.cpp
  tests/test_wsola.cpp)
target_link_libraries(pocket_engine_tests PRIVATE pocket_engine pocket_flags Catch2::Catch2WithMain)

# Catch ships a helper module in extras/. catch_discover_tests runs the test
# binary at build time to enumerate its TEST_CASEs, so each one becomes its own
# ctest entry instead of all of them hiding behind a single pass/fail.
list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
include(Catch)
catch_discover_tests(pocket_engine_tests)
