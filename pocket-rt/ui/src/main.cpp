#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

// macOS has deprecated the whole OpenGL API in favor of Metal since 10.14,
// but it's still fully functional -- silence the warnings rather than
// switch backends before there's a reason to.
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <nfd.h>

// stb_image is a single-header, STB-style C library: this is the one
// translation unit where STB_IMAGE_IMPLEMENTATION is defined, generating the
// actual decoder. STBI_ONLY_PNG drops the other format decoders -- the only
// asset this app loads is assets/logo_icon.png.
//
// The header is C, compiled here under our -Wall -Wextra -Wpedantic -Wshadow
// -Wconversion -Wsign-conversion -Werror flags, and it is not warning-clean
// under those (implicit int/size_t signedness changes throughout its
// buffer-handling internals). Silencing that is scoped to just this
// #include, not the whole file, so -Werror still applies in full to the code
// below -- same treatment as dr_mp3.h in engine/src/mp3.cpp.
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

#include "pocket/audio_buffer.hpp"
#include "pocket/audio_file.hpp"
#include "pocket/error.hpp"
#include "pocket/io.hpp"
#include "pocket/player.hpp"
#include "pocket/tempo.hpp"
#include "pocket/timing.hpp"

namespace {

void glfw_error_callback(int error, const char* description) {
  std::fprintf(stderr, "GLFW error %d: %s\n", error, description);
}

constexpr float kMinSpeed = 0.25f;
constexpr float kMaxSpeed = 2.0f;
constexpr std::size_t kCountInBeats = 4;

// Trainer: the timing bar spans +-kTimingBarMs, the last kShownHits hits
// show on it, and Calibrate averages kCalibrationHits hits.
constexpr double kTimingBarMs = 60.0;
constexpr std::size_t kShownHits = 16;
constexpr std::size_t kCalibrationHits = 8;
// A calibration spread above this says the delay itself isn't steady.
constexpr double kUnsteadyLatencyMs = 15.0;
constexpr float kTimingBarHeight = 40.0f;

// A small, deliberate palette lifted from the Pocket logo -- near-black
// neutrals (closer to a hardware mixer panel than a generic dashboard) with
// two accents: teal/cyan (the drum head) for primary actions, and a
// lime-green (the beat-grid/needle) reserved for "on/active" state. Kept as
// named constants so every widget pulls from the same small set of colors
// instead of literals scattered per call site.
constexpr ImVec4 kColorBg(0.035f, 0.035f, 0.039f, 1.00f);
constexpr ImVec4 kColorPanel(0.098f, 0.102f, 0.110f, 1.00f);
constexpr ImVec4 kColorFrame(0.145f, 0.151f, 0.161f, 1.00f);
constexpr ImVec4 kColorFrameHover(0.184f, 0.192f, 0.204f, 1.00f);
constexpr ImVec4 kColorFrameActive(0.220f, 0.231f, 0.247f, 1.00f);
constexpr ImVec4 kColorBorder(0.30f, 0.32f, 0.34f, 0.60f);
constexpr ImVec4 kColorText(0.961f, 0.961f, 0.957f, 1.00f);
constexpr ImVec4 kColorTextMuted(0.55f, 0.57f, 0.58f, 1.00f);
constexpr ImVec4 kColorAccent(0.176f, 0.851f, 0.808f, 1.00f);
constexpr ImVec4 kColorAccentHover(0.30f, 0.91f, 0.87f, 1.00f);
constexpr ImVec4 kColorAccentActive(0.11f, 0.68f, 0.65f, 1.00f);
constexpr ImVec4 kColorOnAccent(0.02f, 0.06f, 0.06f, 1.00f);  // text on a teal-filled button
constexpr ImVec4 kColorLedOn(0.604f, 0.859f, 0.180f, 1.00f);
constexpr ImVec4 kColorLedOff(0.30f, 0.31f, 0.33f, 1.00f);
constexpr ImVec4 kColorError(0.90f, 0.36f, 0.36f, 1.00f);
// A near-white for the waveform playhead -- distinct from both the muted
// waveform line and the teal selection highlight, and deliberately not the
// transport LED's lime-green so "this is live position on the timeline"
// doesn't get conflated with "the device is producing audio".
constexpr ImVec4 kColorPlayhead(0.95f, 0.96f, 0.95f, 1.00f);

constexpr ImVec2 kButtonSize(112.0f, 0.0f);
constexpr float kCardGap = 18.0f;

// The header logo icon is a real lockup mark, not a favicon -- sized well
// past the "POCKET" text's own line height so the drum-in-pocket
// illustration actually reads at a glance instead of shrinking to a blurry
// square. Width is derived from the source asset's aspect ratio.
constexpr float kHeaderLogoHeight = 72.0f;

// Bucket count for the waveform peaks display -- enough to look like a real
// waveform at typical window widths without redrawing thousands of lines a
// frame; see compute_waveform_peaks().
constexpr std::size_t kWaveformBucketCount = 600;
constexpr float kWaveformHeight = 96.0f;

// Set once in main() after the font atlas is built -- see the font-loading
// comment there. Left null (falling back to the default font) if the file
// couldn't be loaded, so a missing font never turns into a crash.
ImFont* g_display_font = nullptr;

// Set once in main() by load_logo_icon_texture() -- see its comment. Left 0
// (nothing drawn, header falls back to text alone) if the image couldn't be
// loaded or decoded, so a missing/corrupt asset never turns into a crash.
GLuint g_logo_icon_texture = 0;
float g_logo_icon_aspect = 0.8f;  // width / height, used as a fallback if decoding fails after upload

// Loads assets/logo_icon.png and uploads it as an OpenGL texture for
// ImGui::Image() to reference by GLuint. Must run after the GL context is
// current (glfwMakeContextCurrent) but can happen any time before the first
// frame that draws the header. Purely decorative, so any failure (missing
// file, bad PNG, ...) just leaves g_logo_icon_texture at 0 and the caller
// skips drawing it -- never worth crashing or logging loudly over.
void load_logo_icon_texture() {
  const std::string path = std::string(POCKET_UI_ASSETS_DIR) + "/logo_icon.png";
  int width = 0;
  int height = 0;
  int channels = 0;
  stbi_uc* pixels = stbi_load(path.c_str(), &width, &height, &channels, 4);
  if (pixels == nullptr) {
    return;
  }

  GLuint texture = 0;
  glGenTextures(1, &texture);
  glBindTexture(GL_TEXTURE_2D, texture);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
  stbi_image_free(pixels);

  g_logo_icon_texture = texture;
  if (height > 0) {
    g_logo_icon_aspect = static_cast<float>(width) / static_cast<float>(height);
  }
}

void apply_theme() {
  ImGuiStyle& style = ImGui::GetStyle();

  style.WindowPadding = ImVec2(24.0f, 22.0f);
  style.FramePadding = ImVec2(10.0f, 6.0f);
  style.ItemSpacing = ImVec2(10.0f, 10.0f);
  style.ItemInnerSpacing = ImVec2(8.0f, 6.0f);
  style.IndentSpacing = 14.0f;
  style.ScrollbarSize = 14.0f;
  style.GrabMinSize = 10.0f;
  style.WindowBorderSize = 0.0f;  // the root window fills the whole viewport; an edge border has nothing to set off
  style.ChildBorderSize = 1.0f;
  style.FrameBorderSize = 1.0f;
  style.PopupBorderSize = 1.0f;
  style.FrameRounding = 4.0f;
  style.GrabRounding = 4.0f;
  style.ChildRounding = 6.0f;
  style.PopupRounding = 4.0f;
  style.ScrollbarRounding = 6.0f;

  ImVec4* colors = style.Colors;
  colors[ImGuiCol_WindowBg] = kColorBg;
  colors[ImGuiCol_ChildBg] = kColorPanel;
  colors[ImGuiCol_PopupBg] = kColorPanel;
  colors[ImGuiCol_Border] = kColorBorder;
  colors[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
  colors[ImGuiCol_FrameBg] = kColorFrame;
  colors[ImGuiCol_FrameBgHovered] = kColorFrameHover;
  colors[ImGuiCol_FrameBgActive] = kColorFrameActive;
  colors[ImGuiCol_Text] = kColorText;
  colors[ImGuiCol_TextDisabled] = kColorTextMuted;
  colors[ImGuiCol_TextSelectedBg] = ImVec4(kColorAccent.x, kColorAccent.y, kColorAccent.z, 0.35f);
  colors[ImGuiCol_CheckMark] = kColorAccent;
  colors[ImGuiCol_SliderGrab] = kColorAccent;
  colors[ImGuiCol_SliderGrabActive] = kColorAccentHover;
  colors[ImGuiCol_Button] = kColorFrame;
  colors[ImGuiCol_ButtonHovered] = kColorFrameHover;
  colors[ImGuiCol_ButtonActive] = kColorFrameActive;
  colors[ImGuiCol_Separator] = kColorBorder;
  colors[ImGuiCol_SeparatorHovered] = kColorAccent;
  colors[ImGuiCol_SeparatorActive] = kColorAccent;
  colors[ImGuiCol_ScrollbarBg] = kColorBg;
  colors[ImGuiCol_ScrollbarGrab] = kColorFrame;
  colors[ImGuiCol_ScrollbarGrabHovered] = kColorFrameHover;
  colors[ImGuiCol_ScrollbarGrabActive] = kColorFrameActive;
  colors[ImGuiCol_NavCursor] = kColorAccent;
}

std::string format_duration(double seconds) {
  const int total_ms = static_cast<int>(seconds * 1000.0 + 0.5);
  char text[32];
  std::snprintf(text, sizeof(text), "%d:%02d.%03d", total_ms / 60000, (total_ms / 1000) % 60,
                total_ms % 1000);
  return text;
}

// Reduces a (possibly multi-million-sample) buffer down to bucket_count
// min/max pairs for waveform display. Channels are averaged per-sample first
// -- same idea as the onset envelope in tempo.cpp -- rather than picking a
// single channel, so a signal panned hard to one side still shows up.
// Buckets are frame_count / bucket_count wide, with the remainder folded
// into the last bucket; a bucket with no frames in it (buffer shorter than
// bucket_count) is left at {0, 0}, which just draws as a flat line there.
std::vector<std::pair<float, float>> compute_waveform_peaks(const pocket::AudioBuffer& buffer,
                                                              std::size_t bucket_count) {
  std::vector<std::pair<float, float>> peaks(bucket_count, std::pair<float, float>(0.0f, 0.0f));

  const auto channels = static_cast<std::size_t>(buffer.channel_count());
  const std::size_t frame_count = buffer.frame_count();
  if (channels == 0 || frame_count == 0 || bucket_count == 0) {
    return peaks;
  }

  const auto samples = buffer.samples();
  for (std::size_t bucket = 0; bucket < bucket_count; ++bucket) {
    const std::size_t start = bucket * frame_count / bucket_count;
    const std::size_t end = (bucket + 1) * frame_count / bucket_count;
    float min_value = 0.0f;
    float max_value = 0.0f;
    for (std::size_t frame = start; frame < end; ++frame) {
      float sum = 0.0f;
      for (std::size_t ch = 0; ch < channels; ++ch) {
        sum += samples[frame * channels + ch];
      }
      const float average = sum / static_cast<float>(channels);
      min_value = std::min(min_value, average);
      max_value = std::max(max_value, average);
    }
    peaks[bucket] = {min_value, max_value};
  }
  return peaks;
}

// A small round transport LED, the way a tape deck or mixer shows transport
// state rather than a generic status pill. Four states: never played /
// reloaded (off, "Stopped"), played to the end of the song but the
// Player wasn't torn down (off, "Finished" -- see the has_active_session()
// comment for why that's a distinct state from Stopped), paused (steady
// teal), and actually playing (pulsing green). Pairs with the waveform's
// playhead once a Player exists: this is state, that is position.
void draw_transport_led(bool has_player, bool session_active, bool paused) {
  const float radius = 5.0f;
  const ImVec2 top_left = ImGui::GetCursorScreenPos();
  const ImVec2 center(top_left.x + radius, top_left.y + ImGui::GetFrameHeight() * 0.5f);

  ImVec4 color = kColorLedOff;
  const char* label = "Stopped";
  if (session_active && paused) {
    color = kColorAccent;
    label = "Paused";
  } else if (session_active) {
    color = kColorLedOn;
    // Slow pulse so the LED doesn't just look like a static dot -- makes
    // clear something is actively happening without claiming to measure it.
    color.w = 0.55f + 0.45f * static_cast<float>(0.5 + 0.5 * std::sin(ImGui::GetTime() * 4.0));
    label = "Playing";
  } else if (has_player) {
    label = "Finished";
  }
  ImGui::GetWindowDrawList()->AddCircleFilled(center, radius, ImGui::ColorConvertFloat4ToU32(color));

  ImGui::Dummy(ImVec2(radius * 2.0f + 6.0f, ImGui::GetFrameHeight()));
  ImGui::SameLine();
  ImGui::TextUnformatted(label);
}

// Draws the cached peaks as a vertical line per bucket (min to max), custom
// drawn like the LED above, plus the loop selection highlight and the
// playback playhead. Selection is written back as frame indices, not pixel
// coordinates, so it's stable across resizes. beat_seconds (from
// track_beats) are drawn as faint ticks so you can see whether the detected
// beats sit on the transients. Returns true on the frame a drag ends, so the
// caller can hand the finished selection to the Player once rather than on
// every mouse move.
bool draw_waveform(const std::vector<std::pair<float, float>>& peaks, std::size_t frame_count,
                    double duration_seconds, std::span<const double> beat_seconds,
                    std::optional<std::size_t>& selection_start_frame,
                    std::optional<std::size_t>& selection_end_frame,
                    std::optional<float> playhead_fraction) {
  const float width = ImGui::GetContentRegionAvail().x;
  const ImVec2 top_left = ImGui::GetCursorScreenPos();
  const ImVec2 bottom_right(top_left.x + width, top_left.y + kWaveformHeight);
  const float mid_y = top_left.y + kWaveformHeight * 0.5f;

  ImDrawList* draw_list = ImGui::GetWindowDrawList();
  draw_list->AddRectFilled(top_left, bottom_right, ImGui::GetColorU32(kColorFrame));

  if (!peaks.empty() && width > 0.0f) {
    const float bucket_width = width / static_cast<float>(peaks.size());
    const ImU32 line_color = ImGui::GetColorU32(kColorTextMuted);
    for (std::size_t i = 0; i < peaks.size(); ++i) {
      const float x = top_left.x + (static_cast<float>(i) + 0.5f) * bucket_width;
      const auto [min_value, max_value] = peaks[i];
      // Amplitude is [-1, 1]; flip sign mapping to screen Y since screen Y
      // grows downward while positive amplitude should draw upward.
      const float y_top = mid_y - max_value * kWaveformHeight * 0.5f;
      const float y_bottom = mid_y - min_value * kWaveformHeight * 0.5f;
      draw_list->AddLine(ImVec2(x, y_top), ImVec2(x, y_bottom), line_color);
    }
  }

  if (duration_seconds > 0.0 && width > 0.0f) {
    ImVec4 tick = kColorLedOn;
    tick.w = 0.35f;
    const ImU32 tick_color = ImGui::GetColorU32(tick);
    for (const double beat : beat_seconds) {
      const float x = top_left.x + width * static_cast<float>(beat / duration_seconds);
      draw_list->AddLine(ImVec2(x, top_left.y), ImVec2(x, bottom_right.y), tick_color);
    }
  }

  // An invisible button gives hover/active/drag tracking over the region
  // the waveform was just drawn into, without ImGui rendering anything of
  // its own on top of it.
  ImGui::InvisibleButton("##waveform", ImVec2(width, kWaveformHeight));

  const auto x_to_frame = [&](float x) -> std::size_t {
    const float t = std::clamp((x - top_left.x) / width, 0.0f, 1.0f);
    return static_cast<std::size_t>(t * static_cast<float>(frame_count));
  };

  if (ImGui::IsItemActivated()) {
    const std::size_t frame = x_to_frame(ImGui::GetMousePos().x);
    selection_start_frame = frame;
    selection_end_frame = frame;
  } else if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
    selection_end_frame = x_to_frame(ImGui::GetMousePos().x);
  }
  const bool drag_ended = ImGui::IsItemDeactivated();

  if (selection_start_frame && selection_end_frame && frame_count > 0 && width > 0.0f) {
    const std::size_t lo = std::min(*selection_start_frame, *selection_end_frame);
    const std::size_t hi = std::max(*selection_start_frame, *selection_end_frame);
    const float x_lo =
        top_left.x + width * (static_cast<float>(lo) / static_cast<float>(frame_count));
    const float x_hi =
        top_left.x + width * (static_cast<float>(hi) / static_cast<float>(frame_count));
    ImVec4 highlight = kColorAccent;
    highlight.w = 0.28f;
    draw_list->AddRectFilled(ImVec2(x_lo, top_left.y), ImVec2(x_hi, bottom_right.y),
                              ImGui::GetColorU32(highlight));
  }

  // Drawn last so it stays on top of the selection highlight rather than
  // being tinted by it where the two overlap -- live position is the one
  // thing on this surface that should always read clearly.
  if (playhead_fraction.has_value() && width > 0.0f) {
    const float x = top_left.x + width * std::clamp(*playhead_fraction, 0.0f, 1.0f);
    draw_list->AddLine(ImVec2(x, top_left.y), ImVec2(x, bottom_right.y),
                        ImGui::GetColorU32(kColorPlayhead), 2.0f);
  }
  return drag_ended;
}

// A strip from early (left) to late (right) with the on-time band shaded
// around the center, and the most recent hits as dots -- the newest larger
// and fully opaque, older ones fading out. Hits beyond the strip's range
// sit at its edge.
void draw_timing_bar(std::span<const double> offsets_ms) {
  ImDrawList* draw_list = ImGui::GetWindowDrawList();
  const ImVec2 top_left = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const ImVec2 bottom_right(top_left.x + width, top_left.y + kTimingBarHeight);
  const float center = top_left.x + width * 0.5f;
  const float half = width * 0.5f;
  const float mid_y = top_left.y + kTimingBarHeight * 0.5f;

  draw_list->AddRectFilled(top_left, bottom_right, ImGui::GetColorU32(kColorFrame), 4.0f);
  ImVec4 band = kColorLedOn;
  band.w = 0.14f;
  const float band_half = half * static_cast<float>(pocket::kOnTimeMs / kTimingBarMs);
  draw_list->AddRectFilled(ImVec2(center - band_half, top_left.y),
                            ImVec2(center + band_half, bottom_right.y), ImGui::GetColorU32(band));
  draw_list->AddLine(ImVec2(center, top_left.y), ImVec2(center, bottom_right.y),
                      ImGui::GetColorU32(kColorTextMuted));

  const ImU32 label_color = ImGui::GetColorU32(kColorTextMuted);
  const float label_y = mid_y - ImGui::GetTextLineHeight() * 0.5f;
  draw_list->AddText(ImVec2(top_left.x + 8.0f, label_y), label_color, "early");
  const float late_width = ImGui::CalcTextSize("late").x;
  draw_list->AddText(ImVec2(bottom_right.x - late_width - 8.0f, label_y), label_color, "late");

  const std::size_t shown = std::min(offsets_ms.size(), kShownHits);
  for (std::size_t i = offsets_ms.size() - shown; i < offsets_ms.size(); ++i) {
    const double offset = offsets_ms[i];
    const float t = static_cast<float>(std::clamp(offset / kTimingBarMs, -1.0, 1.0));
    const float x = center + t * (half - 6.0f);
    const bool newest = i + 1 == offsets_ms.size();
    ImVec4 color = std::abs(offset) <= pocket::kOnTimeMs ? kColorLedOn : kColorError;
    // Oldest shown hit at 0.2 alpha, rising to 1 for the newest.
    const auto age = static_cast<float>(offsets_ms.size() - 1 - i);
    color.w = 1.0f - 0.8f * age / static_cast<float>(kShownHits);
    draw_list->AddCircleFilled(ImVec2(x, mid_y), newest ? 7.0f : 4.5f, ImGui::GetColorU32(color));
  }

  ImGui::Dummy(ImVec2(width, kTimingBarHeight));
}

// "12 ms late", "8 ms early" or "on the beat", for one hit.
std::string describe_offset(double offset_ms) {
  const long rounded = std::lround(offset_ms);
  if (rounded == 0) {
    return "on the beat";
  }
  return std::to_string(std::abs(rounded)) + (rounded > 0 ? " ms late" : " ms early");
}

// One line on what to work on, from simple rules over the session so far.
const char* timing_tip(const pocket::TimingStats& stats) {
  if (stats.mean_ms < -10.0) {
    return "You're rushing: let the beat come to you";
  }
  if (stats.mean_ms > 10.0) {
    return "You're dragging: lean into the beat";
  }
  if (stats.spread_ms > 20.0) {
    return "Uneven: loop a short section at 0.75x until it's tight";
  }
  return "In the pocket";
}

// A small caps label with an accent tick, in place of ImGui::SeparatorText,
// marking the start of a section (Source, Playback) above its card.
void draw_section_label(const char* text) {
  const ImVec2 pos = ImGui::GetCursorScreenPos();
  const float tick_height = ImGui::GetTextLineHeight();
  ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + 3.0f, pos.y + tick_height),
                                             ImGui::GetColorU32(kColorAccent));
  ImGui::Indent(10.0f);
  ImGui::TextColored(kColorTextMuted, "%s", text);
  ImGui::Unindent(10.0f);
  ImGui::Spacing();
}

// Wraps a section's controls in a bordered, tinted card instead of leaving
// them flush against the window background -- gives Source and Playback a
// visible boundary instead of relying on the label text alone.
// AutoResizeY means each card sizes itself to its own content (a fixed
// height would either clip a wrapped error line or leave dead space when
// there isn't one), so callers don't need to know their own content height.
void begin_card(const char* id) {
  ImGui::PushStyleColor(ImGuiCol_ChildBg, kColorPanel);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
  ImGui::BeginChild(id, ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::PopStyleVar();
}

void end_card() {
  ImGui::EndChild();
  ImGui::PopStyleColor();
}

// Holds the loaded file and the Player that streams it. Declaration order
// matters: Player::create() stores a pointer to loaded_buffer_, so it has to
// outlive player_ -- members are destroyed in reverse declaration order.
class PocketApp {
 public:
  void draw();

  // Same load path as typing a path and pressing Load/Enter -- used by the
  // Open dialog and the GLFW drop callback in main().
  void load_file(const char* path);

 private:
  bool has_active_session() const;
  void load();
  void open_file_dialog();
  void play();
  std::optional<std::pair<std::size_t, std::size_t>> selection() const;
  void apply_loop();
  void update_timing();
  void draw_trainer();

  char path_buf_[512] = "";
  std::string load_error_;
  std::optional<pocket::AudioBuffer> loaded_buffer_;
  double duration_seconds_ = 0.0;

  // Computed once per successful load(); never recomputed per frame.
  std::vector<std::pair<float, float>> waveform_peaks_;
  // The current click-drag selection, in frame indices against
  // loaded_buffer_ -- not pixel coordinates, so it stays valid across
  // window resizes. Both set together on mouse-down and nullopt until then;
  // see draw_waveform(). Looped when loop_enabled_.
  std::optional<std::size_t> selection_start_frame_;
  std::optional<std::size_t> selection_end_frame_;
  bool loop_enabled_ = false;

  bool click_track_enabled_ = false;
  // One bar of clicks before Play and Resume, so you can come in on time.
  bool count_in_enabled_ = false;
  // Set by load() from track_beats(), against
  // loaded_buffer_. nullopt whenever the source has no clear rhythmic pulse
  // (too short, ambient, rubato, ...) -- see tempo.hpp. The metronome clicks
  // on beat_seconds; Practice BPM links against bpm.
  std::optional<pocket::BeatGrid> beat_grid_;
  // beat_grid_->bpm * speed_, kept in sync with Speed both directions -- see
  // the Practice BPM / Speed widgets in draw() for the propagation rule.
  float practice_bpm_ = 120.0f;
  float speed_ = 1.0f;

  std::optional<pocket::Player> player_;
  // Player has no getter for "is the device currently running" -- pause()
  // and resume() are fire-and-forget on ma_device, so the UI has to track
  // which one it last called itself.
  bool paused_ = false;
  std::string play_error_;

  // Trainer. Listen is read on Play, like Count-in: it decides whether the
  // Player opens the input at all. scorer_ is set while a listening Player
  // exists, and kept after Stop so the session's numbers stay readable.
  bool listen_enabled_ = false;
  int grid_index_ = 0;  // 1/4, 1/8, 1/16
  float sensitivity_ = 0.5f;
  float latency_ms_ = 0.0f;
  std::optional<pocket::TimingScorer> scorer_;
  // Set while Calibrate collects hits: no latency, quarter-note grid.
  std::optional<pocket::TimingScorer> calibration_;
  // How much the delay wobbled during the last calibration; a large one
  // means the setup (Bluetooth, typically) can't be scored reliably.
  std::optional<double> calibration_spread_ms_;
  std::vector<pocket::TimingEvent> timing_events_;  // reused every frame
};

// True from the moment Play succeeds until the song plays out (finished())
// or Stop/load()/play() tears the Player down. Stays true while paused: a
// paused Player still points into loaded_buffer_, so Load stays locked.
bool PocketApp::has_active_session() const {
  return player_.has_value() && !player_->finished();
}

void PocketApp::load_file(const char* path) {
  if (has_active_session()) {
    return;
  }
  std::snprintf(path_buf_, sizeof(path_buf_), "%s", path);
  load();
}

// Blocks the UI thread while the native panel is open, which is fine: it's
// only reachable while nothing is playing (see the Source card in draw()).
void PocketApp::open_file_dialog() {
  nfdu8char_t* path = nullptr;
  const nfdu8filteritem_t filter{"Audio", "wav,mp3"};
  const nfdresult_t result = NFD_OpenDialogU8(&path, &filter, 1, nullptr);
  if (result == NFD_OKAY) {
    load_file(path);
    NFD_FreePathU8(path);
  } else if (result == NFD_ERROR) {
    load_error_ = NFD_GetError();
  }
}

void PocketApp::load() {
  // A fresh load invalidates any in-flight playback -- destroy the Player
  // before touching loaded_buffer_, since its audio thread reads from it.
  player_.reset();
  play_error_.clear();
  loop_enabled_ = false;
  scorer_.reset();
  calibration_.reset();

  // Typed or pasted paths routinely carry leading/trailing whitespace (a
  // stray newline from a copy-paste is the common case) that read_file
  // would otherwise treat as part of the filename and fail to open.
  const auto not_space = [](unsigned char c) { return std::isspace(c) == 0; };
  std::string trimmed_path(path_buf_);
  trimmed_path.erase(trimmed_path.begin(),
                      std::find_if(trimmed_path.begin(), trimmed_path.end(), not_space));
  trimmed_path.erase(std::find_if(trimmed_path.rbegin(), trimmed_path.rend(), not_space).base(),
                      trimmed_path.end());

  auto bytes = pocket::read_file(trimmed_path);
  if (!bytes.ok()) {
    load_error_ = pocket::to_string(bytes.error());
    loaded_buffer_.reset();
    waveform_peaks_.clear();
    selection_start_frame_.reset();
    selection_end_frame_.reset();
    return;
  }
  auto audio = pocket::parse_audio_file(bytes.value(), trimmed_path);
  if (!audio.ok()) {
    load_error_ = pocket::to_string(audio.error());
    loaded_buffer_.reset();
    waveform_peaks_.clear();
    selection_start_frame_.reset();
    selection_end_frame_.reset();
    return;
  }

  loaded_buffer_ = std::move(audio).value();
  duration_seconds_ =
      static_cast<double>(loaded_buffer_->frame_count()) / loaded_buffer_->sample_rate();
  load_error_.clear();

  // A new file also clears any selection left over from the previous one,
  // since frame indices from one buffer are meaningless against another.
  waveform_peaks_ = compute_waveform_peaks(*loaded_buffer_, kWaveformBucketCount);
  selection_start_frame_.reset();
  selection_end_frame_.reset();

  beat_grid_ = pocket::track_beats(*loaded_buffer_);
  if (beat_grid_) {
    practice_bpm_ = static_cast<float>(beat_grid_->bpm * speed_);
  } else {
    // Nothing to click along to without a source tempo -- see the Metronome
    // checkbox in draw(), which is disabled in this state anyway, but a
    // metronome left checked from a previous file would otherwise mix in a
    // click at a stale, unrelated BPM.
    click_track_enabled_ = false;
  }
}

void PocketApp::play() {
  if (!loaded_buffer_) {
    return;
  }
  player_.reset();
  paused_ = false;
  scorer_.reset();
  calibration_.reset();

  const std::span<const double> beats =
      beat_grid_ ? std::span<const double>(beat_grid_->beat_seconds) : std::span<const double>();
  // Without beats there's nothing to score against, so don't open the mic.
  const bool listen = listen_enabled_ && beat_grid_.has_value();
  auto player = pocket::Player::create(*loaded_buffer_, beats, listen);
  if (!player) {
    play_error_ = "no audio output device available";
    return;
  }
  play_error_.clear();
  player_ = std::move(player);
  player_->set_speed(speed_);
  player_->set_metronome(click_track_enabled_);
  if (player_->listening()) {
    player_->set_sensitivity(sensitivity_);
    scorer_.emplace(loaded_buffer_->sample_rate());
    scorer_->set_latency_ms(latency_ms_);
    scorer_->set_subdivision(1 << grid_index_);
  }
  apply_loop();
  if (count_in_enabled_) {
    player_->count_in(kCountInBeats);
  }
  player_->start();
}

// The selection as an ordered [lo, hi) range, or nullopt if nothing (or
// only a click with no drag) is selected.
std::optional<std::pair<std::size_t, std::size_t>> PocketApp::selection() const {
  if (!selection_start_frame_ || !selection_end_frame_) {
    return std::nullopt;
  }
  const std::size_t lo = std::min(*selection_start_frame_, *selection_end_frame_);
  const std::size_t hi = std::max(*selection_start_frame_, *selection_end_frame_);
  if (hi <= lo) {
    return std::nullopt;
  }
  return std::pair(lo, hi);
}

void PocketApp::apply_loop() {
  if (!player_) {
    return;
  }
  const auto range = selection();
  if (loop_enabled_ && range) {
    player_->set_loop(range->first, range->second);
  } else {
    player_->clear_loop();
  }
}

// Moves this frame's beats and hits from the Player into the scorer (and the
// calibration, while it runs). Once calibration has its hits, their median
// offset becomes the latency and the session restarts with it applied.
void PocketApp::update_timing() {
  if (!player_ || !scorer_) {
    return;
  }
  timing_events_.clear();
  player_->drain_timing(timing_events_);
  for (const auto& event : timing_events_) {
    scorer_->add(event);
    if (calibration_) {
      calibration_->add(event);
    }
  }

  if (calibration_ && calibration_->offsets_ms().size() >= kCalibrationHits && beat_grid_) {
    // The beat as heard right now, at the practice speed.
    const double beat_ms = 60000.0 / (beat_grid_->bpm * static_cast<double>(speed_));
    const auto estimate = pocket::estimate_latency(
        std::span(calibration_->offsets_ms()).first(kCalibrationHits), beat_ms);
    latency_ms_ = static_cast<float>(estimate.latency_ms);
    calibration_spread_ms_ = estimate.spread_ms;
    calibration_.reset();
    scorer_->reset();
    scorer_->set_latency_ms(latency_ms_);
  }
}

void PocketApp::draw_trainer() {
  draw_section_label("TRAINER");
  begin_card("##trainer_card");
  ImGui::BeginDisabled(!loaded_buffer_ || !beat_grid_.has_value());

  ImGui::BeginDisabled(has_active_session());
  ImGui::Checkbox("Listen", &listen_enabled_);
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    ImGui::SetTooltip(beat_grid_ ? "Uses your default input (set in macOS Sound settings).\n"
                                   "Wear headphones: with speakers the mic hears the song.\n"
                                   "Takes effect on Play."
                                 : "No detected tempo to score against");
  }

  ImGui::SameLine(0.0f, 20.0f);
  ImGui::SetNextItemWidth(80.0f);
  if (ImGui::Combo("Grid", &grid_index_, "1/4\0" "1/8\0" "1/16\0") && scorer_) {
    scorer_->set_subdivision(1 << grid_index_);
  }

  ImGui::SameLine(0.0f, 20.0f);
  ImGui::SetNextItemWidth(120.0f);
  if (ImGui::SliderFloat("Sensitivity", &sensitivity_, 0.0f, 1.0f, "%.2f") && player_) {
    player_->set_sensitivity(sensitivity_);
  }
  ImGui::SameLine();
  ImGui::PushStyleColor(ImGuiCol_PlotHistogram, kColorLedOn);
  ImGui::ProgressBar(player_ ? player_->input_level() : 0.0f, ImVec2(70.0f, 0.0f), "");
  ImGui::PopStyleColor();
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Input level");
  }

  ImGui::SameLine(0.0f, 20.0f);
  ImGui::SetNextItemWidth(120.0f);
  if (ImGui::SliderFloat("Latency", &latency_ms_, 0.0f, 600.0f, "%.0f ms") && scorer_) {
    scorer_->set_latency_ms(latency_ms_);
  }

  ImGui::SameLine();
  const bool can_calibrate = scorer_.has_value() && has_active_session() && !paused_;
  ImGui::BeginDisabled(!can_calibrate || calibration_.has_value());
  if (ImGui::Button("Calibrate")) {
    calibration_.emplace(loaded_buffer_->sample_rate());
    calibration_spread_ms_.reset();
    // Calibration plays along with the clicks, so make sure they're on.
    click_track_enabled_ = true;
    player_->set_metronome(true);
  }
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    ImGui::SetTooltip("While listening, play along with the metronome clicks for %zu beats\n"
                      "to measure your setup's delay.",
                      kCalibrationHits);
  }

  ImGui::Spacing();
  if (player_ && listen_enabled_ && !player_->listening() && beat_grid_) {
    ImGui::TextColored(kColorError,
                       "Couldn't open the audio input. Check System Settings > Privacy & "
                       "Security > Microphone.");
  }
  if (calibration_) {
    ImGui::TextColored(kColorAccent, "Calibrating: play along with the clicks... %zu/%zu",
                       calibration_->offsets_ms().size(), kCalibrationHits);
  } else if (calibration_spread_ms_ && *calibration_spread_ms_ > kUnsteadyLatencyMs) {
    ImGui::TextColored(kColorError,
                       "Your setup's delay wobbles by +-%.0f ms, so scores won't be reliable. "
                       "Bluetooth headphones do that: use wired ones or an audio interface.",
                       *calibration_spread_ms_);
  }

  const std::span<const double> offsets =
      scorer_ ? std::span<const double>(scorer_->offsets_ms()) : std::span<const double>();
  draw_timing_bar(offsets);
  ImGui::Spacing();

  if (offsets.empty()) {
    ImGui::TextColored(kColorTextMuted, listen_enabled_
                                            ? "Press Play and play along -- your hits show up here."
                                            : "Tick Listen, wear headphones, and press Play.");
  } else {
    const pocket::TimingStats stats = scorer_->stats();
    if (g_display_font != nullptr) {
      ImGui::PushFont(g_display_font);
    }
    ImGui::TextColored(kColorText, "%s", describe_offset(offsets.back()).c_str());
    if (g_display_font != nullptr) {
      ImGui::PopFont();
    }
    const char* tendency =
        stats.mean_ms < -10.0 ? "rushing" : (stats.mean_ms > 10.0 ? "dragging" : "centered");
    ImGui::TextColored(kColorTextMuted,
                       "Average %+.0f ms, %s     Consistency +-%.0f ms     On time %.0f%% of %zu hits",
                       stats.mean_ms, tendency, stats.spread_ms, stats.on_time * 100.0, stats.count);
    const float reset_x = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - 70.0f;
    ImGui::TextColored(kColorAccent, "%s", timing_tip(stats));
    ImGui::SameLine(reset_x);
    if (ImGui::Button("Reset", ImVec2(70.0f, 0.0f))) {
      scorer_->reset();
    }
  }

  ImGui::EndDisabled();
  end_card();
}

void PocketApp::draw() {
  update_timing();

  const ImGuiViewport* viewport = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport->WorkPos);
  ImGui::SetNextWindowSize(viewport->WorkSize);
  ImGui::Begin("Pocket", nullptr,
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse);

  const bool session_active = has_active_session();

  if (g_display_font != nullptr) {
    ImGui::PushFont(g_display_font);
  }
  if (g_logo_icon_texture != 0) {
    // The icon is the tall item on this line -- draw it first, then drop the
    // "POCKET" text's baseline down to sit at the icon's vertical center,
    // rather than the other way around (see kHeaderLogoHeight).
    const float icon_width = kHeaderLogoHeight * g_logo_icon_aspect;
    const float row_top = ImGui::GetCursorPosY();
    ImGui::Image(static_cast<ImTextureID>(g_logo_icon_texture),
                 ImVec2(icon_width, kHeaderLogoHeight));
    ImGui::SameLine(0.0f, 12.0f);
    ImGui::SetCursorPosY(row_top + (kHeaderLogoHeight - ImGui::GetTextLineHeight()) * 0.5f);
  }
  ImGui::TextColored(kColorAccent, "POCKET");
  if (g_display_font != nullptr) {
    ImGui::PopFont();
  }

  ImGui::Dummy(ImVec2(0.0f, 14.0f));
  ImGui::Separator();
  ImGui::Dummy(ImVec2(0.0f, kCardGap));

  draw_section_label("SOURCE");
  begin_card("##source_card");
  ImGui::BeginDisabled(session_active);
  ImGui::SetNextItemWidth(-(2.0f * kButtonSize.x + 30.0f));
  const bool enter_pressed =
      ImGui::InputTextWithHint("##path", "path to .wav or .mp3 file, or drop one here", path_buf_,
                                sizeof(path_buf_), ImGuiInputTextFlags_EnterReturnsTrue);
  ImGui::SameLine();
  const bool load_pressed = ImGui::Button("Load", kButtonSize);
  ImGui::SameLine();
  const bool open_pressed = ImGui::Button("Open...", kButtonSize);
  ImGui::EndDisabled();
  if (!session_active && (enter_pressed || load_pressed)) {
    load();
  }
  if (!session_active && open_pressed) {
    open_file_dialog();
  }

  ImGui::Spacing();
  if (!load_error_.empty()) {
    ImGui::TextColored(kColorError, "%s", load_error_.c_str());
  } else if (loaded_buffer_) {
    // The duration is the one number a player screen is built around --
    // worth the larger display font, the way a duration/BPM readout reads
    // larger than its own label in most audio software.
    if (g_display_font != nullptr) {
      ImGui::PushFont(g_display_font);
    }
    ImGui::TextColored(kColorText, "%s", format_duration(duration_seconds_).c_str());
    if (g_display_font != nullptr) {
      ImGui::PopFont();
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(kColorTextMuted, "%u Hz   %u ch", loaded_buffer_->sample_rate(),
                        loaded_buffer_->channel_count());
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    if (beat_grid_) {
      ImGui::TextColored(kColorTextMuted, "%.1f BPM", beat_grid_->bpm);
    } else {
      // Detection was attempted and came back empty -- say so rather than
      // just omitting the field, so it doesn't read as "not implemented".
      ImGui::TextColored(kColorTextMuted, "tempo: unknown");
    }
  } else {
    ImGui::TextColored(kColorTextMuted, "No file loaded");
  }
  end_card();

  ImGui::Dummy(ImVec2(0.0f, kCardGap));

  draw_section_label("WAVEFORM");
  begin_card("##waveform_card");
  if (loaded_buffer_) {
    // position_frames() is an index into loaded_buffer_ whatever the speed,
    // so it maps straight onto this waveform.
    std::optional<float> playhead_fraction;
    if (player_ && loaded_buffer_->frame_count() > 0) {
      playhead_fraction = static_cast<float>(player_->position_frames()) /
                          static_cast<float>(loaded_buffer_->frame_count());
    }

    const std::span<const double> beats =
        beat_grid_ ? std::span<const double>(beat_grid_->beat_seconds) : std::span<const double>();
    const bool drag_ended =
        draw_waveform(waveform_peaks_, loaded_buffer_->frame_count(), duration_seconds_, beats,
                      selection_start_frame_, selection_end_frame_, playhead_fraction);
    if (drag_ended) {
      // A click with no drag clears the selection, and with it the loop.
      if (!selection()) {
        loop_enabled_ = false;
      }
      apply_loop();
    }

    ImGui::Spacing();
    if (const auto range = selection()) {
      const double sample_rate = static_cast<double>(loaded_buffer_->sample_rate());
      ImGui::TextColored(kColorTextMuted, "%s - %s selected",
                          format_duration(static_cast<double>(range->first) / sample_rate).c_str(),
                          format_duration(static_cast<double>(range->second) / sample_rate).c_str());
    } else {
      ImGui::TextColored(kColorTextMuted, "Drag across the waveform to select a section to loop");
    }
  } else {
    ImGui::TextColored(kColorTextMuted, "No file loaded");
  }
  end_card();

  ImGui::Dummy(ImVec2(0.0f, kCardGap));

  draw_section_label("PLAYBACK");
  begin_card("##playback_card");
  // Everything here applies live while playing; see play() for where the
  // current values reach a freshly created Player.
  ImGui::BeginDisabled(!loaded_buffer_);

  // Metronome needs a target BPM to click along to, and practice_bpm_ only
  // means anything once a source tempo was detected -- see load().
  const auto explain_if_no_tempo = [this] {
    if (!beat_grid_.has_value() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      ImGui::SetTooltip("No detected tempo to click along to");
    }
  };
  ImGui::BeginDisabled(!beat_grid_.has_value());
  if (ImGui::Checkbox("Metronome", &click_track_enabled_) && player_) {
    player_->set_metronome(click_track_enabled_);
  }
  explain_if_no_tempo();
  ImGui::SameLine();
  // Not live like the others: it's read when Play or Resume is pressed.
  ImGui::Checkbox("Count-in", &count_in_enabled_);
  explain_if_no_tempo();
  ImGui::EndDisabled();

  ImGui::SameLine();
  ImGui::SetNextItemWidth(100.0f);
  if (beat_grid_) {
    // Practice BPM's own drag range mirrors what Speed can reach
    // (kMinSpeed/kMaxSpeed), since the two are just two views of the same
    // number: practice_bpm_ == beat_grid_->bpm * speed_.
    const float min_practice_bpm = static_cast<float>(beat_grid_->bpm * kMinSpeed);
    const float max_practice_bpm = static_cast<float>(beat_grid_->bpm * kMaxSpeed);
    if (ImGui::DragFloat("Practice BPM", &practice_bpm_, 1.0f, min_practice_bpm, max_practice_bpm,
                          "%.0f")) {
      // Only propagate from Practice BPM to Speed when this widget is the
      // one the user just changed -- recomputing both directions every
      // frame regardless of which one moved would fight the mouse mid-drag.
      const float new_speed =
          static_cast<float>(pocket::speed_for_target_bpm(beat_grid_->bpm, practice_bpm_));
      speed_ = std::clamp(new_speed, kMinSpeed, kMaxSpeed);
      // Reflect the clamp (if any) back so the two controls never disagree.
      practice_bpm_ = static_cast<float>(beat_grid_->bpm * speed_);
      if (player_) {
        player_->set_speed(speed_);
      }
    }
  } else {
    // No source tempo to link against -- plain disabled placeholder rather
    // than a live control with nothing to drive it.
    float unused = 0.0f;
    ImGui::BeginDisabled(true);
    ImGui::DragFloat("Practice BPM", &unused, 0.0f, 0.0f, 0.0f, "--");
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Couldn't detect a tempo for this file -- nothing to link Speed to");
    }
  }

  ImGui::SetNextItemWidth(180.0f);
  if (ImGui::SliderFloat("Speed", &speed_, kMinSpeed, kMaxSpeed, "%.2fx")) {
    // Same rule in the other direction: only propagate when Speed is the
    // widget that just changed.
    if (beat_grid_) {
      practice_bpm_ = static_cast<float>(beat_grid_->bpm * speed_);
    }
    if (player_) {
      player_->set_speed(speed_);
    }
  }

  ImGui::SameLine(0.0f, 20.0f);
  ImGui::BeginDisabled(!selection().has_value());
  if (ImGui::Checkbox("Loop", &loop_enabled_)) {
    apply_loop();
  }
  ImGui::EndDisabled();
  if (!selection().has_value() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    ImGui::SetTooltip("Drag across the waveform to select a section first");
  }

  ImGui::EndDisabled();
  end_card();

  ImGui::Dummy(ImVec2(0.0f, kCardGap));
  ImGui::Separator();
  ImGui::Dummy(ImVec2(0.0f, 12.0f));

  ImGui::BeginDisabled(session_active || !loaded_buffer_);
  ImGui::PushStyleColor(ImGuiCol_Button, kColorAccent);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kColorAccentHover);
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, kColorAccentActive);
  ImGui::PushStyleColor(ImGuiCol_Text, kColorOnAccent);
  const bool play_pressed = ImGui::Button("Play", kButtonSize);
  ImGui::PopStyleColor(4);
  ImGui::EndDisabled();
  if (play_pressed) {
    play();
  }

  // One toggle rather than separate always-visible Pause/Resume buttons --
  // only one of the two actions is ever valid at a time, so swapping the
  // label in place reads clearer than graying out whichever doesn't apply.
  ImGui::SameLine();
  ImGui::BeginDisabled(!session_active);
  const bool pause_resume_pressed = ImGui::Button(paused_ ? "Resume" : "Pause", kButtonSize);
  ImGui::EndDisabled();
  if (pause_resume_pressed) {
    if (paused_) {
      if (count_in_enabled_) {
        player_->count_in(kCountInBeats);
      }
      player_->resume();
    } else {
      player_->pause();
    }
    paused_ = !paused_;
  }

  // Stop ends the session (the only way to unlock Load mid-song); Play then
  // starts again from the top, or from the loop start when looping.
  ImGui::SameLine();
  ImGui::BeginDisabled(!session_active);
  const bool stop_pressed = ImGui::Button("Stop", kButtonSize);
  ImGui::EndDisabled();
  if (stop_pressed) {
    player_.reset();
    paused_ = false;
    calibration_.reset();
  }

  ImGui::SameLine(0.0f, 24.0f);
  draw_transport_led(player_.has_value(), session_active, paused_);

  if (player_) {
    const double sample_rate = static_cast<double>(loaded_buffer_->sample_rate());
    const double elapsed_seconds = static_cast<double>(player_->position_frames()) / sample_rate;
    ImGui::Dummy(ImVec2(0.0f, 10.0f));
    ImGui::TextColored(kColorTextMuted, "%s / %s", format_duration(elapsed_seconds).c_str(),
                        format_duration(duration_seconds_).c_str());
  }

  if (!play_error_.empty()) {
    ImGui::Dummy(ImVec2(0.0f, 6.0f));
    ImGui::TextColored(kColorError, "%s", play_error_.c_str());
  }

  ImGui::Dummy(ImVec2(0.0f, kCardGap));
  draw_trainer();

  ImGui::End();
}

// Lets a Finder drag-and-drop stand in for typing a full path -- GLFW hands
// us the dropped paths directly, and ImGui's GLFW backend doesn't touch this
// callback (it only hooks input/window callbacks), so installing our own
// alongside it is safe.
void drop_callback(GLFWwindow* window, int count, const char** paths) {
  if (count <= 0) {
    return;
  }
  // Only the first dropped file is used -- there's nowhere in this UI to
  // queue more than one.
  auto* app = static_cast<PocketApp*>(glfwGetWindowUserPointer(window));
  app->load_file(paths[0]);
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

  GLFWwindow* window = glfwCreateWindow(1280, 900, "Pocket", nullptr, nullptr);
  if (window == nullptr) {
    glfwTerminate();
    return 1;
  }
  glfwMakeContextCurrent(window);
  glfwSwapInterval(1);

  load_logo_icon_texture();

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  apply_theme();

  // San Francisco is macOS's own system UI font, loaded straight from disk
  // rather than vendored via FetchContent -- this project only ever builds
  // on macOS (see root README), so the path is as reliable as any dependency
  // fetched from the network, and it avoids a second font license/binary
  // living in the repo. The tradeoff: this specific path only exists on
  // macOS, so it'd need to become a real vendored font (e.g. Inter, fetched
  // the way GLFW/ImGui/RtMidi are) the day this stops being macOS-only.
  // stb_truetype can't evaluate a variable font's weight axis, but it still
  // renders the default (regular) master outlines fine -- confirmed by
  // build, not by eye, since this environment has no display; check on a
  // real run that text isn't rendering as tofu/missing glyphs.
  // AddFontFromFileTTF() must run before the first NewFrame() call below,
  // since that's when the font atlas texture gets built.
  ImGuiIO& io = ImGui::GetIO();
  constexpr float kBodyFontSize = 17.0f;
  constexpr float kDisplayFontSize = 28.0f;
  ImFont* body_font = io.Fonts->AddFontFromFileTTF("/System/Library/Fonts/SFNS.ttf", kBodyFontSize);
  g_display_font =
      io.Fonts->AddFontFromFileTTF("/System/Library/Fonts/SFNSMono.ttf", kDisplayFontSize);
  if (body_font != nullptr) {
    io.FontDefault = body_font;
  }

  ImGui_ImplGlfw_InitForOpenGL(window, true);
  ImGui_ImplOpenGL3_Init(glsl_version);

  // Without it the Open button reports an error instead of crashing, so a
  // failure here isn't fatal.
  const bool dialogs_ready = NFD_Init() == NFD_OKAY;

  PocketApp app;
  glfwSetWindowUserPointer(window, &app);
  glfwSetDropCallback(window, drop_callback);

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
    glClearColor(kColorBg.x, kColorBg.y, kColorBg.z, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    glfwSwapBuffers(window);
  }

  if (dialogs_ready) {
    NFD_Quit();
  }
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();

  glfwDestroyWindow(window);
  glfwTerminate();
  return 0;
}
