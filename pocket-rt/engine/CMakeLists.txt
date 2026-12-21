# pocket_engine -- file loading, playback, beat tracking, hit detection and
# timing scores. Knows nothing about ui/.

# ---------------------------------------------------------------------------
# miniaudio -- audio input and output (CoreAudio on macOS).
# ---------------------------------------------------------------------------
FetchContent_Declare(miniaudio
  GIT_REPOSITORY https://github.com/mackron/miniaudio.git
  GIT_TAG        0.11.25
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(miniaudio)

# ---------------------------------------------------------------------------
# RtMidi -- MIDI input (CoreMIDI on macOS). Its own test programs are turned
# off so they don't show up in our build or in ctest.
# ---------------------------------------------------------------------------
set(RTMIDI_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(RTMIDI_BUILD_STATIC_LIBS ON CACHE BOOL "" FORCE)

FetchContent_Declare(rtmidi
  GIT_REPOSITORY https://github.com/thestk/rtmidi.git
  GIT_TAG        6.0.0
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(rtmidi)

# ---------------------------------------------------------------------------
# dr_mp3 -- single-header MP3 decoder. The dr_libs repo has no release tags,
# so this pins a commit, and no target to link, so we make one.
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
# The library. The app, the tools and the tests all link this.
# ---------------------------------------------------------------------------
add_library(pocket_engine STATIC
  src/error.cpp
  src/riff.cpp
  src/io.cpp
  src/audio_buffer.cpp
  src/wav.cpp
  src/mp3.cpp
  src/audio_file.cpp
  src/player.cpp
  src/playback_stream.cpp
  src/onset_detector.cpp
  src/timing.cpp
  src/tempo.cpp
  src/midi_message.cpp
  src/midi_input.cpp)

# PUBLIC: these headers are all that ui/ can see of the engine.
target_include_directories(pocket_engine PUBLIC include)

target_compile_features(pocket_engine PUBLIC cxx_std_20)

# PRIVATE: no public pocket/ header mentions these libraries.
target_link_libraries(pocket_engine PRIVATE pocket_flags miniaudio rtmidi dr_mp3)

# ---------------------------------------------------------------------------
# Manual test tools: play a file without the GUI, and print MIDI events.
# ---------------------------------------------------------------------------
add_executable(pocket_engine_cli tools/main.cpp)
target_link_libraries(pocket_engine_cli PRIVATE pocket_engine pocket_flags)

add_executable(pocket_midi_probe tools/midi_probe.cpp)
target_link_libraries(pocket_midi_probe PRIVATE pocket_engine pocket_flags)

# ---------------------------------------------------------------------------
# Tests.
# ---------------------------------------------------------------------------
FetchContent_Declare(Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG        v3.7.1
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(Catch2)

add_executable(pocket_engine_tests
  tests/test_result.cpp
  tests/test_riff.cpp
  tests/test_io.cpp
  tests/test_audio_buffer.cpp
  tests/test_wav.cpp
  tests/test_mp3.cpp
  tests/test_audio_file.cpp
  tests/test_playback_stream.cpp
  tests/test_onset_detector.cpp
  tests/test_timing.cpp
  tests/test_stream_clock.cpp
  tests/test_tempo.cpp
  tests/test_midi_message.cpp)
target_link_libraries(pocket_engine_tests PRIVATE pocket_engine pocket_flags Catch2::Catch2WithMain)
# For private headers such as stream_clock.hpp.
target_include_directories(pocket_engine_tests PRIVATE src)

# An absolute path to the MP3 fixture, so tests don't depend on ctest's
# working directory.
target_compile_definitions(pocket_engine_tests PRIVATE
  POCKET_TEST_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")

# Registers each TEST_CASE as its own ctest entry.
list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
include(Catch)
catch_discover_tests(pocket_engine_tests)
