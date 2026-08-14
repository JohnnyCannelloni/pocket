cmake_minimum_required(VERSION 3.25)
project(pocket-rt VERSION 0.1.0 LANGUAGES CXX)

# Writes build/compile_commands.json: the exact compiler invocation for every
# source file. clangd and your editor read it; nothing in the build needs it.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# OFF means -std=c++20, not -std=gnu++20. We do not want GNU extensions quietly
# compiling code that another compiler would reject.
set(CMAKE_CXX_EXTENSIONS OFF)

# Ninja and Makefiles are single-config generators: the build type is chosen at
# configure time and is empty unless set. (Xcode and MSVC are multi-config and
# ignore this variable entirely -- they pick the config at build time.)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

# ---------------------------------------------------------------------------
# Our compile flags, as a target rather than as global settings. Same
# reasoning as wavtool: an INTERFACE library compiles nothing and produces no
# file, it's a named bag of requirements applied to whatever links it. Linked
# only into our own targets, so -Werror never reaches Catch2's source.
# ---------------------------------------------------------------------------
add_library(pocket_flags INTERFACE)

target_compile_options(pocket_flags INTERFACE
  -Wall -Wextra -Werror -Wpedantic
  -Wshadow            # an inner name hiding an outer one; easy in nested loops
  -Wconversion        # int16_t -> float must be written out, never implied
  -Wsign-conversion)  # size_t/int mixups, which is how buffer indexing goes wrong

# ASan and UBSan need their flags at BOTH compile and link time. Compiling with
# them but linking without produces a binary that builds cleanly and then fails
# at runtime with missing-symbol or no-instrumentation errors.
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  target_compile_options(pocket_flags INTERFACE
    -fsanitize=address,undefined
    -fno-omit-frame-pointer        # keeps stack traces readable
    -fno-sanitize-recover=undefined)  # UB aborts instead of warning and continuing
  target_link_options(pocket_flags INTERFACE
    -fsanitize=address,undefined)
endif()

# ---------------------------------------------------------------------------
# miniaudio -- the audio device backend (CoreAudio on macOS). Ships its own
# CMakeLists.txt exposing a `miniaudio` target, so FetchContent_MakeAvailable
# just works like it does for Catch2. It loads CoreAudio via dlopen()
# internally rather than needing -framework link flags from us.
# ---------------------------------------------------------------------------
include(FetchContent)
FetchContent_Declare(miniaudio
  GIT_REPOSITORY https://github.com/mackron/miniaudio.git
  GIT_TAG        0.11.25
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(miniaudio)

# ---------------------------------------------------------------------------
# pocketlib -- the library. All real code lives here so the app and tests
# share one implementation; main.cpp stays a thin wrapper with nothing to test.
#
# error/result/riff/io were moved from wavtool once it was done. AudioBuffer,
# wav.cpp, and player.cpp are pocket's own: float samples instead of
# int16_t, since this feeds the WSOLA time-stretch math later, not offline
# editing, and player.cpp is the first code that actually makes sound.
# ---------------------------------------------------------------------------
add_library(pocketlib STATIC
  src/version.cpp
  src/error.cpp
  src/riff.cpp
  src/io.cpp
  src/audio_buffer.cpp
  src/wav.cpp
  src/player.cpp
  src/click_track.cpp
  src/resample.cpp)

# PUBLIC: pocketlib compiles with this include path, AND so does anything that
# links pocketlib. That is the only reason app/ and tests/ can say
# #include "pocket/version.hpp" without a relative path.
target_include_directories(pocketlib PUBLIC include)

# PUBLIC: C++20 is part of pocketlib's interface -- its headers use span and
# string_view, so consumers must compile as C++20 too.
target_compile_features(pocketlib PUBLIC cxx_std_20)

# PRIVATE: our warnings are how *we* build, not a condition we impose on
# anyone who links us. miniaudio is PRIVATE too -- it's an implementation
# detail behind player.cpp, never named in a public pocket/ header, so
# nothing needs miniaudio's own include path or symbols except pocketlib
# itself. CMake still adds it to the final executables' link line
# automatically even though it's PRIVATE, because pocketlib is STATIC.
target_link_libraries(pocketlib PRIVATE pocket_flags miniaudio)

# ---------------------------------------------------------------------------
add_executable(pocket-rt app/main.cpp)
target_link_libraries(pocket-rt PRIVATE pocketlib pocket_flags)

# ---------------------------------------------------------------------------
# Tests. FetchContent clones and builds Catch2 as part of our build, so there is
# nothing to install by hand and the version is pinned in this file.
# ---------------------------------------------------------------------------
FetchContent_Declare(Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG        v3.7.1
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(Catch2)

enable_testing()

add_executable(pocket_tests tests/test_version.cpp tests/test_result.cpp tests/test_riff.cpp
  tests/test_io.cpp tests/test_audio_buffer.cpp tests/test_wav.cpp tests/test_click_track.cpp
  tests/test_resample.cpp)
target_link_libraries(pocket_tests PRIVATE pocketlib pocket_flags Catch2::Catch2WithMain)

# Catch ships a helper module in extras/. catch_discover_tests runs the test
# binary at build time to enumerate its TEST_CASEs, so each one becomes its own
# ctest entry instead of all of them hiding behind a single pass/fail.
list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
include(Catch)
catch_discover_tests(pocket_tests)
