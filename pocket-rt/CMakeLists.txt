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

# RtMidi defaults this to ON in the cache, which makes miniaudio's extra nodes
# build as shared libraries, and fail to link, from the second configure on.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

include(FetchContent)

# ---------------------------------------------------------------------------
# Our compile flags, as a target rather than as global settings. An INTERFACE
# library compiles nothing and produces no file, it's a named bag of
# requirements applied to whatever links it. Linked only into our own
# targets, so -Werror never reaches a dependency's source.
#
# This file is the one place engine/ and ui/ both touch, and only for
# build-wide settings like this -- everything else belongs to one of them.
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
# engine/ (audio, DSP, parsing, MIDI, analysis) and ui/ (the GUI) are
# independent subprojects, each with their own CMakeLists.txt and their own
# FetchContent dependencies -- adding one means editing your own
# subdirectory, never this file.
#
# engine/ always builds: ui/ links pocket_engine and includes its headers,
# so there's no such thing as a UI build without it. POCKET_BUILD_UI is the
# only real toggle -- it lets the engine agent skip fetching GLFW/ImGui
# entirely while iterating on engine/ alone.
# ---------------------------------------------------------------------------
option(POCKET_BUILD_UI "Build the GUI app" ON)

# Must be called here, not just inside engine/CMakeLists.txt -- ctest walks
# the directory chain from the top build dir down, and that chain only
# exists where enable_testing() has run.
enable_testing()

add_subdirectory(engine)

if(POCKET_BUILD_UI)
  add_subdirectory(ui)
endif()
