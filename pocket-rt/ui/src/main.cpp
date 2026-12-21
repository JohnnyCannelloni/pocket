#include <cstdio>
#include <memory>
#include <string>

// macOS deprecated OpenGL but still supports it.
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <nfd.h>

// This is the one file that compiles stb_image's implementation. It isn't
// warning-clean under our flags, so a few are silenced for this include only.
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wsign-conversion"
#pragma clang diagnostic ignored "-Wconversion"
#pragma clang diagnostic ignored "-Wshadow"
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#include <stb_image.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#include "app.hpp"
#include "widgets.hpp"

namespace {

void glfw_error_callback(int error, const char* description) {
  std::fprintf(stderr, "GLFW error %d: %s\n", error, description);
}

// Loads a file dropped on the window; if there are several, the first.
void drop_callback(GLFWwindow* window, int count, const char** paths) {
  if (count > 0) {
    static_cast<PocketApp*>(glfwGetWindowUserPointer(window))->load_file(paths[0]);
  }
}

// Each of these holds one library or resource for as long as it's in scope.
// main() declares them in order, so they're released in reverse.

class GlfwLibrary {
 public:
  GlfwLibrary() {
    glfwSetErrorCallback(glfw_error_callback);
    ok_ = glfwInit() == GLFW_TRUE;
  }
  ~GlfwLibrary() { glfwTerminate(); }  // does nothing if init failed
  GlfwLibrary(const GlfwLibrary&) = delete;
  GlfwLibrary& operator=(const GlfwLibrary&) = delete;

  bool ok() const { return ok_; }

 private:
  bool ok_ = false;
};

struct WindowDestroy {
  void operator()(GLFWwindow* window) const { glfwDestroyWindow(window); }
};
using Window = std::unique_ptr<GLFWwindow, WindowDestroy>;

// Null if the window can't be created.
Window create_window() {
  // OpenGL 3.2 core, which pairs with GLSL 150 in ImGuiSession.
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
  return Window(glfwCreateWindow(1280, 900, "Pocket", nullptr, nullptr));
}

// Needs the window's OpenGL context to be current.
class ImGuiSession {
 public:
  explicit ImGuiSession(GLFWwindow* window) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 150");
  }
  ~ImGuiSession() {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
  }
  ImGuiSession(const ImGuiSession&) = delete;
  ImGuiSession& operator=(const ImGuiSession&) = delete;
};

// The native Open panel. If init fails, the Open button shows an error and
// everything else works.
class FileDialogs {
 public:
  FileDialogs() : ok_(NFD_Init() == NFD_OKAY) {}
  ~FileDialogs() {
    if (ok_) {
      NFD_Quit();
    }
  }
  FileDialogs(const FileDialogs&) = delete;
  FileDialogs& operator=(const FileDialogs&) = delete;

 private:
  bool ok_;
};

struct ImageFree {
  void operator()(stbi_uc* pixels) const { stbi_image_free(pixels); }
};

// The logo as an OpenGL texture. Needs a current OpenGL context. If the image
// can't be loaded, logo() is empty; the app works without it.
class LogoTexture {
 public:
  LogoTexture() {
    const std::string path = std::string(POCKET_UI_ASSETS_DIR) + "/logo_icon.png";
    int width = 0;
    int height = 0;
    int channels = 0;
    const std::unique_ptr<stbi_uc, ImageFree> pixels(
        stbi_load(path.c_str(), &width, &height, &channels, 4));
    if (!pixels) {
      return;
    }
    glGenTextures(1, &texture_);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 pixels.get());
    aspect_ = static_cast<float>(width) / static_cast<float>(height);
  }
  ~LogoTexture() { glDeleteTextures(1, &texture_); }  // ignores texture 0
  LogoTexture(const LogoTexture&) = delete;
  LogoTexture& operator=(const LogoTexture&) = delete;

  Logo logo() const { return {texture_, aspect_}; }

 private:
  GLuint texture_ = 0;
  float aspect_ = 1.0f;
};

void draw_frame(GLFWwindow* window, PocketApp& app) {
  ImGui_ImplOpenGL3_NewFrame();
  ImGui_ImplGlfw_NewFrame();
  ImGui::NewFrame();

  app.draw();

  ImGui::Render();
  int width = 0;
  int height = 0;
  glfwGetFramebufferSize(window, &width, &height);
  glViewport(0, 0, width, height);
  glClearColor(kColorBg.x, kColorBg.y, kColorBg.z, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

}  // namespace

int main() {
  const GlfwLibrary glfw;
  if (!glfw.ok()) {
    return 1;
  }
  const Window window = create_window();
  if (!window) {
    return 1;
  }
  glfwMakeContextCurrent(window.get());
  glfwSwapInterval(1);

  const ImGuiSession imgui(window.get());
  apply_theme();

  // macOS's own system fonts. If they're missing, ImGui's default is used.
  ImGuiIO& io = ImGui::GetIO();
  ImFont* body_font = io.Fonts->AddFontFromFileTTF("/System/Library/Fonts/SFNS.ttf", 17.0f);
  ImFont* display_font = io.Fonts->AddFontFromFileTTF("/System/Library/Fonts/SFNSMono.ttf", 28.0f);
  if (body_font != nullptr) {
    io.FontDefault = body_font;
  }

  const FileDialogs file_dialogs;
  const LogoTexture logo_texture;

  PocketApp app(display_font, logo_texture.logo());
  glfwSetWindowUserPointer(window.get(), &app);
  glfwSetDropCallback(window.get(), drop_callback);

  while (!glfwWindowShouldClose(window.get())) {
    glfwPollEvents();
    draw_frame(window.get(), app);
    glfwSwapBuffers(window.get());
  }
  return 0;
}
