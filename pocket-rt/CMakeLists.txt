cmake_minimum_required(VERSION 3.25)
project(pocket-rt VERSION 0.1.0 LANGUAGES CXX)

# compile_commands.json, for clangd and editors.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Plain -std=c++20, no GNU extensions.
set(CMAKE_CXX_EXTENSIONS OFF)

# Debug unless told otherwise.
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

# RtMidi defaults this to ON in the cache, which makes miniaudio's extra nodes
# build as shared libraries, and fail to link, from the second configure on.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

include(FetchContent)

# ---------------------------------------------------------------------------
# Our compile flags. Only our own targets link this, so -Werror never reaches
# a dependency's source.
# ---------------------------------------------------------------------------
add_library(pocket_flags INTERFACE)

target_compile_options(pocket_flags INTERFACE
  -Wall -Wextra -Werror -Wpedantic
  -Wshadow            # an inner name hiding an outer one; easy in nested loops
  -Wconversion        # int16_t -> float must be written out, never implied
  -Wsign-conversion)  # size_t/int mixups, which is how buffer indexing goes wrong

# ASan and UBSan need their flags at both compile and link time.
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  target_compile_options(pocket_flags INTERFACE
    -fsanitize=address,undefined
    -fno-omit-frame-pointer        # keeps stack traces readable
    -fno-sanitize-recover=undefined)  # UB aborts instead of warning and continuing
  target_link_options(pocket_flags INTERFACE
    -fsanitize=address,undefined)
endif()

# ---------------------------------------------------------------------------
# engine/ and ui/ each fetch their own dependencies. Turning POCKET_BUILD_UI
# off builds the engine alone, without fetching GLFW and ImGui.
# ---------------------------------------------------------------------------
option(POCKET_BUILD_UI "Build the GUI app" ON)

# Has to be in the top-level file for ctest to find the tests.
enable_testing()

add_subdirectory(engine)

if(POCKET_BUILD_UI)
  add_subdirectory(ui)
endif()
