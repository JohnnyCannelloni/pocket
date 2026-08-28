#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>

// macOS has deprecated the whole OpenGL API in favor of Metal since 10.14,
// but it's still fully functional -- silence the warnings rather than
// switch backends before there's a reason to.
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include "pocket/audio_buffer.hpp"
#include "pocket/click_track.hpp"
#include "pocket/error.hpp"
#include "pocket/io.hpp"
#include "pocket/player.hpp"
#include "pocket/wav.hpp"
#include "pocket/wsola.hpp"

namespace {

void glfw_error_callback(int error, const char* description) {
  std::fprintf(stderr, "GLFW error %d: %s\n", error, description);
}

constexpr float kMinBpm = 20.0f;
constexpr float kMaxBpm = 300.0f;
constexpr float kMinSpeed = 0.25f;
constexpr float kMaxSpeed = 2.0f;

std::string format_duration(double seconds) {
  const int total_ms = static_cast<int>(seconds * 1000.0 + 0.5);
  char text[32];
  std::snprintf(text, sizeof(text), "%d:%02d.%03d", total_ms / 60000, (total_ms / 1000) % 60,
                total_ms % 1000);
  return text;
}

// A small round transport LED, the way a tape deck or mixer shows "playing"
// rather than a generic progress bar -- there's no real position to show
// (see the Player gap noted below), so this is deliberately indeterminate.
void draw_transport_led(bool playing) {
  const float radius = 5.0f;
  const ImVec2 top_left = ImGui::GetCursorScreenPos();
  const ImVec2 center(top_left.x + radius, top_left.y + ImGui::GetFrameHeight() * 0.5f);

  ImVec4 color = playing ? ImVec4(0.30f, 0.85f, 0.40f, 1.0f) : ImVec4(0.4f, 0.4f, 0.42f, 1.0f);
  if (playing) {
    // Slow pulse so the LED doesn't just look like a static dot -- makes
    // clear something is actively happening without claiming to measure it.
    color.w = 0.55f + 0.45f * static_cast<float>(0.5 + 0.5 * std::sin(ImGui::GetTime() * 4.0));
  }
  ImGui::GetWindowDrawList()->AddCircleFilled(center, radius, ImGui::ColorConvertFloat4ToU32(color));

  ImGui::Dummy(ImVec2(radius * 2.0f + 6.0f, ImGui::GetFrameHeight()));
  ImGui::SameLine();
  ImGui::TextUnformatted(playing ? "Playing" : "Stopped");
}

// Holds the loaded file, the buffer actually fed to playback (click track and
// speed applied), and the Player. Declaration order matters here:
// Player::create() stores a pointer into the AudioBuffer it's given, so
// processed_buffer_ has to outlive player_ -- members are destroyed in
// reverse declaration order, so processed_buffer_ is declared first.
class PocketApp {
 public:
  void draw();

 private:
  void load();
  void play();

  char path_buf_[512] = "";
  std::string load_error_;
  std::optional<pocket::AudioBuffer> loaded_buffer_;
  double duration_seconds_ = 0.0;

  bool click_track_enabled_ = false;
  float bpm_ = 120.0f;
  float speed_ = 1.0f;

  std::optional<pocket::AudioBuffer> processed_buffer_;
  std::optional<pocket::Player> player_;
  std::string play_error_;
};

void PocketApp::load() {
  // A fresh load invalidates any in-flight playback -- destroy the Player
  // before touching the buffers, since its audio thread may still be
  // reading through processed_buffer_ until then.
  player_.reset();
  processed_buffer_.reset();
  play_error_.clear();

  auto bytes = pocket::read_file(path_buf_);
  if (!bytes.ok()) {
    load_error_ = pocket::to_string(bytes.error());
    loaded_buffer_.reset();
    return;
  }
  auto audio = pocket::parse_wav(bytes.value());
  if (!audio.ok()) {
    load_error_ = pocket::to_string(audio.error());
    loaded_buffer_.reset();
    return;
  }

  loaded_buffer_ = std::move(audio).value();
  duration_seconds_ =
      static_cast<double>(loaded_buffer_->frame_count()) / loaded_buffer_->sample_rate();
  load_error_.clear();
}

void PocketApp::play() {
  if (!loaded_buffer_) {
    return;
  }
  // Same lifetime concern as load(): kill the old Player before replacing
  // the buffer it points into.
  player_.reset();

  pocket::AudioBuffer buffer = *loaded_buffer_;
  if (click_track_enabled_) {
    buffer = pocket::add_click_track(buffer, bpm_);
  }
  // Click track before stretch, not after -- matches engine/tools/main.cpp.
  // Stretching the combined buffer keeps the click locked to tempo changes
  // instead of drifting independently of the music.
  if (std::abs(speed_ - 1.0f) > 1e-4f) {
    buffer = pocket::wsola_stretch(buffer, speed_);
  }
  processed_buffer_ = std::move(buffer);

  auto player = pocket::Player::create(*processed_buffer_);
  if (!player) {
    play_error_ = "no audio output device available";
    processed_buffer_.reset();
    return;
  }
  play_error_.clear();
  player_ = std::move(player);
  player_->start();
}

void PocketApp::draw() {
  const ImGuiViewport* viewport = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport->WorkPos);
  ImGui::SetNextWindowSize(viewport->WorkSize);
  ImGui::Begin("Pocket", nullptr,
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse);

  // Player::finished() is safe to poll from any thread (see player.hpp) --
  // this is the only playback state the engine currently exposes.
  const bool playing = player_.has_value() && !player_->finished();

  ImGui::SeparatorText("Source");
  ImGui::BeginDisabled(playing);
  ImGui::SetNextItemWidth(-110.0f);
  const bool enter_pressed =
      ImGui::InputTextWithHint("##path", "path to .wav file", path_buf_, sizeof(path_buf_),
                                ImGuiInputTextFlags_EnterReturnsTrue);
  ImGui::SameLine();
  const bool load_pressed = ImGui::Button("Load", ImVec2(100.0f, 0.0f));
  ImGui::EndDisabled();
  if (!playing && (enter_pressed || load_pressed)) {
    load();
  }

  if (!load_error_.empty()) {
    ImGui::TextColored(ImVec4(0.9f, 0.35f, 0.35f, 1.0f), "%s", load_error_.c_str());
  } else if (loaded_buffer_) {
    ImGui::TextDisabled("%s   %u Hz   %u ch", format_duration(duration_seconds_).c_str(),
                         loaded_buffer_->sample_rate(), loaded_buffer_->channel_count());
  } else {
    ImGui::TextDisabled("No file loaded");
  }

  ImGui::SeparatorText("Playback");
  ImGui::BeginDisabled(playing || !loaded_buffer_);

  ImGui::Checkbox("Click track", &click_track_enabled_);
  ImGui::SameLine();
  ImGui::BeginDisabled(!click_track_enabled_);
  ImGui::SetNextItemWidth(100.0f);
  ImGui::DragFloat("BPM", &bpm_, 1.0f, kMinBpm, kMaxBpm, "%.0f");
  ImGui::EndDisabled();

  ImGui::SetNextItemWidth(140.0f);
  ImGui::DragFloat("Speed", &speed_, 0.01f, kMinSpeed, kMaxSpeed, "%.2fx");

  ImGui::EndDisabled();

  ImGui::Spacing();
  ImGui::BeginDisabled(playing || !loaded_buffer_);
  const bool play_pressed = ImGui::Button("Play", ImVec2(100.0f, 0.0f));
  ImGui::EndDisabled();
  if (play_pressed) {
    play();
  }

  ImGui::SameLine();
  ImGui::BeginDisabled(true);
  ImGui::Button("Pause", ImVec2(100.0f, 0.0f));
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    // Known engine gap -- see the summary handed back with this change:
    // Player has no pause()/resume(), only create/start/finished.
    ImGui::SetTooltip("Not supported yet -- Player has no pause/resume.");
  }

  ImGui::SameLine();
  draw_transport_led(playing);

  if (!play_error_.empty()) {
    ImGui::TextColored(ImVec4(0.9f, 0.35f, 0.35f, 1.0f), "%s", play_error_.c_str());
  }

  ImGui::End();
}

}  // namespace

int main() {
  glfwSetErrorCallback(glfw_error_callback);
  if (!glfwInit()) {
    return 1;
  }

  // GLSL 150 matches the OpenGL 3.2 core profile context below -- the
  // combination ImGui's OpenGL3 backend expects on macOS.
  const char* glsl_version = "#version 150";
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);

  GLFWwindow* window = glfwCreateWindow(1280, 720, "Pocket", nullptr, nullptr);
  if (window == nullptr) {
    glfwTerminate();
    return 1;
  }
  glfwMakeContextCurrent(window);
  glfwSwapInterval(1);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::StyleColorsDark();
  ImGui_ImplGlfw_InitForOpenGL(window, true);
  ImGui_ImplOpenGL3_Init(glsl_version);

  PocketApp app;

  while (!glfwWindowShouldClose(window)) {
    glfwPollEvents();

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    app.draw();

    ImGui::Render();
    int display_w = 0;
    int display_h = 0;
    glfwGetFramebufferSize(window, &display_w, &display_h);
    glViewport(0, 0, display_w, display_h);
    glClearColor(0.1f, 0.1f, 0.12f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    glfwSwapBuffers(window);
  }

  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();

  glfwDestroyWindow(window);
  glfwTerminate();
  return 0;
}
