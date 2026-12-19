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
# stb_image -- single-header PNG decoder for the logo icon. Same
# header-only-drop-in idea as ImGui above, but there's nothing to compile as
# its own library: just make the source dir available on the include path
# and let main.cpp provide the STB_IMAGE_IMPLEMENTATION translation unit.
# No release tags, so this pins the exact commit we vetted -- same as dr_mp3
# in engine/CMakeLists.txt.
# ---------------------------------------------------------------------------
FetchContent_Declare(stb
  GIT_REPOSITORY https://github.com/nothings/stb.git
  GIT_TAG        2c980bb59875b0d32144a71867fbdebb2f77cd20)
FetchContent_Populate(stb)

# ---------------------------------------------------------------------------
# nativefiledialog-extended -- the native "Open" panel (AppKit on macOS).
# Ships its own CMakeLists.txt with an `nfd` target that links the system
# frameworks it needs; its tests are off by default as a subproject.
# ---------------------------------------------------------------------------
FetchContent_Declare(nfd
  GIT_REPOSITORY https://github.com/btzy/nativefiledialog-extended.git
  GIT_TAG        v1.4.1
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(nfd)

# ---------------------------------------------------------------------------
add_executable(pocket-rt src/main.cpp)
target_include_directories(pocket-rt PRIVATE ${stb_SOURCE_DIR})
target_link_libraries(pocket-rt PRIVATE pocket_engine imgui OpenGL::GL nfd pocket_flags)
target_compile_definitions(pocket-rt PRIVATE
  POCKET_UI_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets")
