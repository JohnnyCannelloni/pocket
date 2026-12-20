# pocket_engine -- audio I/O, WAV parsing, and DSP (resampling, click track,
# WSOLA, tempo detection). MIDI input and timing analysis land here too.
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
# RtMidi -- realtime MIDI I/O (CoreMIDI on macOS, selected automatically since
# its CMakeLists.txt defaults RTMIDI_API_CORE to ON on APPLE). Ships its own
# CMakeLists.txt, exposing a plain `rtmidi` target -- the `RtMidi::` namespaced
# alias it also defines only exists for installed/find_package() consumers,
# which FetchContent's add_subdirectory route doesn't go through.
#
# Its CMakeLists.txt also builds several standalone test programs (cmidiin,
# midiprobe, ...) and registers one of its own with ctest by default; both
# are turned off here so our build and `ctest` output stay ours alone.
# ---------------------------------------------------------------------------
set(RTMIDI_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(RTMIDI_BUILD_STATIC_LIBS ON CACHE BOOL "" FORCE)

FetchContent_Declare(rtmidi
  GIT_REPOSITORY https://github.com/thestk/rtmidi.git
  GIT_TAG        6.0.0
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(rtmidi)

# ---------------------------------------------------------------------------
# dr_mp3 -- single-header MP3 decoder, same author/family as miniaudio. Lives
# in the dr_libs repo alongside dr_wav/dr_flac, which we don't want, and has
# no release tags, so this pins the exact commit we vetted. Its own
# CMakeLists.txt only builds internal tests/fuzzers (options default OFF) and
# exposes no consumable target, so FetchContent_MakeAvailable would configure
# it but leave nothing to link -- populate the source only and hand-roll an
# INTERFACE target, same shape as ui/CMakeLists.txt's Dear ImGui integration.
#
# GIT_SUBMODULES "" skips its only submodule, a copy of miniaudio used by
# those tests; cloning it can hang the configure step.
# ---------------------------------------------------------------------------
FetchContent_Declare(dr_mp3
  GIT_REPOSITORY https://github.com/mackron/dr_libs.git
  GIT_TAG        b55a0d9a30b91ad8901f89ecf05f76a33186c185
  GIT_SUBMODULES "")
FetchContent_Populate(dr_mp3)

add_library(dr_mp3 INTERFACE)
target_include_directories(dr_mp3 INTERFACE ${dr_mp3_SOURCE_DIR})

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
  src/mp3.cpp
  src/audio_file.cpp
  src/player.cpp
  src/click_track.cpp
  src/resample.cpp
  src/wsola.cpp
  src/playback_stream.cpp
  src/onset_detector.cpp
  src/timing.cpp
  src/audio_ops.cpp
  src/tempo.cpp
  src/midi_message.cpp
  src/midi_input.cpp)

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
# anyone who links us. miniaudio, rtmidi, and dr_mp3 are PRIVATE too -- all
# are implementation details behind player.cpp/midi_input.cpp/mp3.cpp, never
# named in a public pocket/ header, so nothing needs their include paths or
# symbols except pocket_engine itself. CMake still adds them to the final
# executables' link line automatically even though they're PRIVATE, because
# pocket_engine is STATIC.
target_link_libraries(pocket_engine PRIVATE pocket_flags miniaudio rtmidi dr_mp3)

# ---------------------------------------------------------------------------
# A small CLI for exercising the engine directly (load/play/click/speed)
# without the GUI -- useful for manual testing while working on engine/.
# ---------------------------------------------------------------------------
add_executable(pocket_engine_cli tools/main.cpp)
target_link_libraries(pocket_engine_cli PRIVATE pocket_engine pocket_flags)

# A second, separate manual-test tool rather than another pocket_engine_cli
# mode: MIDI probing has nothing to do with loading/playing a WAV file, and
# there's no automated test that can stand in for it -- it needs a human
# with real MIDI hardware plugged in to confirm events actually arrive.
add_executable(pocket_midi_probe tools/midi_probe.cpp)
target_link_libraries(pocket_midi_probe PRIVATE pocket_engine pocket_flags)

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
  tests/test_mp3.cpp
  tests/test_audio_file.cpp
  tests/test_click_track.cpp
  tests/test_resample.cpp
  tests/test_wsola.cpp
  tests/test_playback_stream.cpp
  tests/test_onset_detector.cpp
  tests/test_timing.cpp
  tests/test_audio_ops.cpp
  tests/test_tempo.cpp
  tests/test_midi_message.cpp)
target_link_libraries(pocket_engine_tests PRIVATE pocket_engine pocket_flags Catch2::Catch2WithMain)

# test_mp3.cpp needs a real, already-encoded MP3 on disk (unlike WAV, an MP3
# can't be hand-built byte-by-byte in a test) -- this hands it an absolute
# path to tests/fixtures/ so the test doesn't depend on ctest's working
# directory.
target_compile_definitions(pocket_engine_tests PRIVATE
  POCKET_TEST_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")

# Catch ships a helper module in extras/. catch_discover_tests runs the test
# binary at build time to enumerate its TEST_CASEs, so each one becomes its own
# ctest entry instead of all of them hiding behind a single pass/fail.
list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
include(Catch)
catch_discover_tests(pocket_engine_tests)
