# pocket-rt -- the GUI app. Links pocket_engine for playback/DSP and only
# ever includes engine/include/pocket/*.hpp -- nothing under engine/src is
# fair game from here.

# ---------------------------------------------------------------------------
# GLFW -- windowing and input. Ships its own CMakeLists.txt, so
# FetchContent_MakeAvailable just works.
# ---------------------------------------------------------------------------
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(glfw
  GIT_REPOSITORY https://github.com/glfw/glfw.git
  GIT_TAG        3.4
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(glfw)

# ---------------------------------------------------------------------------
# Dear ImGui -- ships no build system at all (deliberately: it's meant to be
# dropped into whatever build already exists), so we populate the source
# without add_subdirectory-ing it, and compile the small set of files we
# need (core + GLFW/OpenGL3 backends) as our own library.
# ---------------------------------------------------------------------------
FetchContent_Declare(imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG        v1.92.9
  GIT_SHALLOW    TRUE)
FetchContent_Populate(imgui)

add_library(imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/imgui_demo.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui PUBLIC
  ${imgui_SOURCE_DIR}
  ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC glfw)

find_package(OpenGL REQUIRED)

# ---------------------------------------------------------------------------
add_executable(pocket-rt src/main.cpp)
target_link_libraries(pocket-rt PRIVATE pocket_engine imgui OpenGL::GL pocket_flags)
