#pragma once

// Internal helper, not part of pocket's public API. Shared by click_track.cpp
// (offline click mixing) and playback_stream.cpp (live metronome) so both
// play the exact same click.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

namespace pocket::detail {

inline constexpr double kClickFrequencyHz = 1000.0;
inline constexpr double kClickDurationSeconds = 0.03;  // a short tick, not a tone
// ~5 time constants over the click's duration decays it to near-silence by
// the end, so truncating the tail at kClickDurationSeconds isn't audible.
inline constexpr double kClickDecayTimeConstant = kClickDurationSeconds / 5.0;
inline constexpr float kClickAmplitude = 0.5f;

[[nodiscard]] inline std::vector<float> synthesize_click(std::uint32_t sample_rate) {
  const auto frame_count =
      static_cast<std::size_t>(kClickDurationSeconds * static_cast<double>(sample_rate));

  std::vector<float> click(frame_count);
  for (std::size_t i = 0; i < frame_count; ++i) {
    const double t = static_cast<double>(i) / static_cast<double>(sample_rate);
    const double envelope = std::exp(-t / kClickDecayTimeConstant);
    const double wave = std::sin(2.0 * std::numbers::pi * kClickFrequencyHz * t);
    click[i] = static_cast<float>(kClickAmplitude * envelope * wave);
  }
  return click;
}

}  // namespace pocket::detail
