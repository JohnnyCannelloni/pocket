# pocket-rt -- the GUI app. Uses the engine only through its public headers,
# engine/include/pocket/*.hpp.

# ---------------------------------------------------------------------------
# GLFW -- windowing and input.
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
# Dear ImGui -- has no build files of its own, so we compile the core and the
# GLFW/OpenGL3 backends as our own library.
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
  ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
  ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp)  # text input into a std::string
target_include_directories(imgui PUBLIC
  ${imgui_SOURCE_DIR}
  ${imgui_SOURCE_DIR}/backends
  ${imgui_SOURCE_DIR}/misc/cpp)
target_link_libraries(imgui PUBLIC glfw)

find_package(OpenGL REQUIRED)

# ---------------------------------------------------------------------------
# stb_image -- single-header PNG decoder for the logo. No release tags, so
# this pins a commit.
# ---------------------------------------------------------------------------
FetchContent_Declare(stb
  GIT_REPOSITORY https://github.com/nothings/stb.git
  GIT_TAG        2c980bb59875b0d32144a71867fbdebb2f77cd20)
FetchContent_Populate(stb)

# ---------------------------------------------------------------------------
# nativefiledialog-extended -- the native "Open" panel.
# ---------------------------------------------------------------------------
FetchContent_Declare(nfd
  GIT_REPOSITORY https://github.com/btzy/nativefiledialog-extended.git
  GIT_TAG        v1.4.1
  GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(nfd)

# ---------------------------------------------------------------------------
add_executable(pocket-rt src/main.cpp src/app.cpp src/widgets.cpp)
target_include_directories(pocket-rt PRIVATE ${stb_SOURCE_DIR})
target_link_libraries(pocket-rt PRIVATE pocket_engine imgui OpenGL::GL nfd pocket_flags)
target_compile_definitions(pocket-rt PRIVATE
  POCKET_UI_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets")
