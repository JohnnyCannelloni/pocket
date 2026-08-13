cmake_minimum_required(VERSION 3.25)
project(wavtool VERSION 0.1.0 LANGUAGES CXX)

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
# Our compile flags, as a target rather than as global settings.
#
# An INTERFACE library compiles nothing and produces no file. It is a named bag
# of requirements applied to whatever links it. Because we link it only into our
# own three targets, -Werror never reaches Catch2's source -- a global
# add_compile_options() would have leaked into it, and then our build breaks the
# day Catch2 emits a deprecation warning we have no control over.
# ---------------------------------------------------------------------------
add_library(wavtool_flags INTERFACE)

target_compile_options(wavtool_flags INTERFACE
  -Wall -Wextra -Werror -Wpedantic
  -Wshadow            # an inner name hiding an outer one; easy in nested loops
  -Wconversion        # int16_t -> float must be written out, never implied
  -Wsign-conversion)  # size_t/int mixups, which is how buffer indexing goes wrong

# ASan and UBSan need their flags at BOTH compile and link time. Compiling with
# them but linking without produces a binary that builds cleanly and then fails
# at runtime with missing-symbol or no-instrumentation errors.
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  target_compile_options(wavtool_flags INTERFACE
    -fsanitize=address,undefined
    -fno-omit-frame-pointer        # keeps stack traces readable
    -fno-sanitize-recover=undefined)  # UB aborts instead of warning and continuing
  target_link_options(wavtool_flags INTERFACE
    -fsanitize=address,undefined)
endif()

# ---------------------------------------------------------------------------
# wavlib -- the library. All real code lives here so the CLI and the tests share
# one implementation; main.cpp stays a thin argv wrapper with nothing to test.
# ---------------------------------------------------------------------------
add_library(wavlib STATIC
  src/version.cpp
  src/error.cpp
  src/riff.cpp
  src/audio_buffer.cpp
  src/wav.cpp
  src/io.cpp
  src/audio_ops.cpp
  src/wav_writer.cpp)

# PUBLIC: wavlib compiles with this include path, AND so does anything that
# links wavlib. That is the only reason app/ and tests/ can say
# #include "wavtool/version.hpp" without a relative path.
target_include_directories(wavlib PUBLIC include)

# PUBLIC: C++20 is part of wavlib's interface -- its headers use string_view and
# will use span, so consumers must compile as C++20 too.
target_compile_features(wavlib PUBLIC cxx_std_20)

# PRIVATE: our warnings are how *we* build, not a condition we impose on anyone
# who links us. Nothing here propagates outward.
target_link_libraries(wavlib PRIVATE wavtool_flags)

# ---------------------------------------------------------------------------
add_executable(wavtool app/main.cpp)
target_link_libraries(wavtool PRIVATE wavlib wavtool_flags)

# ---------------------------------------------------------------------------
# Tests. FetchContent clones and builds Catch2 as part of our build, so there is
# nothing to install by hand and the version is pinned in this file.
# ---------------------------------------------------------------------------
include(FetchContent)
FetchContent_Declare(Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG        v3.7.1
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(Catch2)

enable_testing()

add_executable(wavtool_tests tests/test_version.cpp tests/test_result.cpp tests/test_riff.cpp
  tests/test_audio_buffer.cpp tests/test_wav.cpp tests/test_io.cpp tests/test_audio_ops.cpp
  tests/test_wav_writer.cpp)
target_link_libraries(wavtool_tests PRIVATE wavlib wavtool_flags Catch2::Catch2WithMain)

# Catch ships a helper module in extras/. catch_discover_tests runs the test
# binary at build time to enumerate its TEST_CASEs, so each one becomes its own
# ctest entry instead of all of them hiding behind a single pass/fail.
list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
include(Catch)
catch_discover_tests(wavtool_tests)
