#include "widgets.hpp"

#include <algorithm>
#include <cmath>
#include <format>

#include "pocket/timing.hpp"

namespace {

constexpr std::size_t kWaveformBucketCount = 600;
constexpr float kWaveformHeight = 96.0f;

constexpr double kTimingBarMs = 60.0;  // the bar spans +- this
constexpr std::size_t kShownHits = 16;
constexpr float kTimingBarHeight = 40.0f;

}  // namespace

void apply_theme() {
  ImGuiStyle& style = ImGui::GetStyle();

  style.WindowPadding = ImVec2(24.0f, 22.0f);
  style.FramePadding = ImVec2(10.0f, 6.0f);
  style.ItemSpacing = ImVec2(10.0f, 10.0f);
  style.ItemInnerSpacing = ImVec2(8.0f, 6.0f);
  style.IndentSpacing = 14.0f;
  style.ScrollbarSize = 14.0f;
  style.GrabMinSize = 10.0f;
  style.WindowBorderSize = 0.0f;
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
  return std::format("{}:{:02}.{:03}", total_ms / 60000, (total_ms / 1000) % 60,
                     total_ms % 1000);
}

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

Card::Card(const char* id) {
  ImGui::PushStyleColor(ImGuiCol_ChildBg, kColorPanel);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
  ImGui::BeginChild(id, ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::PopStyleVar();
}

Card::~Card() {
  ImGui::EndChild();
  ImGui::PopStyleColor();
}

void tooltip(const char* text) {
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    ImGui::SetTooltip("%s", text);
  }
}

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
    // Slow pulse.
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

WaveformPeaks compute_waveform_peaks(const pocket::AudioBuffer& buffer) {
  WaveformPeaks peaks(kWaveformBucketCount);

  const auto channels = static_cast<std::size_t>(buffer.channel_count());
  const std::size_t frame_count = buffer.frame_count();
  const auto samples = buffer.samples();
  for (std::size_t bucket = 0; bucket < kWaveformBucketCount; ++bucket) {
    const std::size_t start = bucket * frame_count / kWaveformBucketCount;
    const std::size_t end = (bucket + 1) * frame_count / kWaveformBucketCount;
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

bool draw_waveform(const WaveformPeaks& peaks, std::size_t frame_count, double duration_seconds,
                   std::span<const double> beat_seconds,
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

  // Tracks clicks and drags over the area just drawn.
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

  // Last, so the selection doesn't tint it.
  if (playhead_fraction.has_value() && width > 0.0f) {
    const float x = top_left.x + width * std::clamp(*playhead_fraction, 0.0f, 1.0f);
    draw_list->AddLine(ImVec2(x, top_left.y), ImVec2(x, bottom_right.y),
                        ImGui::GetColorU32(kColorPlayhead), 2.0f);
  }
  return drag_ended;
}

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
