#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>

#include "pocket/audio_buffer.hpp"

// The palette, taken from the Pocket logo: near-black neutrals, teal for
// primary actions and lime green for "on". Use these, not new literals.
inline constexpr ImVec4 kColorBg(0.035f, 0.035f, 0.039f, 1.00f);
inline constexpr ImVec4 kColorPanel(0.098f, 0.102f, 0.110f, 1.00f);
inline constexpr ImVec4 kColorFrame(0.145f, 0.151f, 0.161f, 1.00f);
inline constexpr ImVec4 kColorFrameHover(0.184f, 0.192f, 0.204f, 1.00f);
inline constexpr ImVec4 kColorFrameActive(0.220f, 0.231f, 0.247f, 1.00f);
inline constexpr ImVec4 kColorBorder(0.30f, 0.32f, 0.34f, 0.60f);
inline constexpr ImVec4 kColorText(0.961f, 0.961f, 0.957f, 1.00f);
inline constexpr ImVec4 kColorTextMuted(0.55f, 0.57f, 0.58f, 1.00f);
inline constexpr ImVec4 kColorAccent(0.176f, 0.851f, 0.808f, 1.00f);
inline constexpr ImVec4 kColorAccentHover(0.30f, 0.91f, 0.87f, 1.00f);
inline constexpr ImVec4 kColorAccentActive(0.11f, 0.68f, 0.65f, 1.00f);
inline constexpr ImVec4 kColorOnAccent(0.02f, 0.06f, 0.06f, 1.00f);  // text on a teal-filled button
inline constexpr ImVec4 kColorLedOn(0.604f, 0.859f, 0.180f, 1.00f);
inline constexpr ImVec4 kColorLedOff(0.30f, 0.31f, 0.33f, 1.00f);
inline constexpr ImVec4 kColorError(0.90f, 0.36f, 0.36f, 1.00f);
inline constexpr ImVec4 kColorPlayhead(0.95f, 0.96f, 0.95f, 1.00f);

void apply_theme();

std::string format_duration(double seconds);  // "3:07.250"

// A small caps label with an accent tick, above each card.
void draw_section_label(const char* text);

// A bordered panel around a section's controls, as tall as its content. Lasts
// until the end of the scope it's declared in.
class Card {
 public:
  explicit Card(const char* id);
  ~Card();
  Card(const Card&) = delete;
  Card& operator=(const Card&) = delete;
};

// Tooltip for the last item, also while that item is disabled.
void tooltip(const char* text);

// A dot and a word: Stopped, Playing, Paused or Finished.
void draw_transport_led(bool has_player, bool session_active, bool paused);

// Reduces a song to one (min, max) pair per bucket, channels averaged, so
// drawing it doesn't touch millions of samples a frame.
using WaveformPeaks = std::vector<std::pair<float, float>>;
WaveformPeaks compute_waveform_peaks(const pocket::AudioBuffer& buffer);

// Waveform with beat ticks, the selection and the playhead. Dragging across
// it sets the selection, in frames so it survives a window resize. Returns
// true on the frame a drag ends.
bool draw_waveform(const WaveformPeaks& peaks, std::size_t frame_count, double duration_seconds,
                   std::span<const double> beat_seconds,
                   std::optional<std::size_t>& selection_start_frame,
                   std::optional<std::size_t>& selection_end_frame,
                   std::optional<float> playhead_fraction);

// The most recent hits as dots on a strip from early (left) to late (right),
// with the on-time band shaded. The newest dot is largest; older ones fade.
void draw_timing_bar(std::span<const double> offsets_ms);
