#include "pocket/click_track.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <utility>
#include <vector>

namespace pocket {

namespace {

constexpr double kClickFrequencyHz = 1000.0;
constexpr double kClickDurationSeconds = 0.03;  // a short tick, not a tone
// ~5 time constants over the click's duration decays it to near-silence by
// the end, so truncating the tail at kClickDurationSeconds isn't audible.
constexpr double kClickDecayTimeConstant = kClickDurationSeconds / 5.0;
constexpr float kClickAmplitude = 0.5f;

std::vector<float> synthesize_click(std::uint32_t sample_rate) {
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

}  // namespace

AudioBuffer add_click_track(const AudioBuffer& buffer, double bpm) {
  const auto channels = static_cast<std::size_t>(buffer.channel_count());
  const auto frame_count = buffer.frame_count();
  const double frames_per_beat = static_cast<double>(buffer.sample_rate()) * 60.0 / bpm;
  const std::vector<float> click = synthesize_click(buffer.sample_rate());

  std::vector<float> out(buffer.samples().begin(), buffer.samples().end());

  for (double beat_frame_d = 0.0; static_cast<std::size_t>(beat_frame_d) < frame_count;
       beat_frame_d += frames_per_beat) {
    const auto beat_start = static_cast<std::size_t>(beat_frame_d);
    const std::size_t click_frames = std::min(click.size(), frame_count - beat_start);

    for (std::size_t i = 0; i < click_frames; ++i) {
      const std::size_t frame = beat_start + i;
      for (std::size_t ch = 0; ch < channels; ++ch) {
        const std::size_t idx = frame * channels + ch;
        out[idx] = std::clamp(out[idx] + click[i], -1.0f, 1.0f);
      }
    }
  }

  return AudioBuffer(buffer.sample_rate(), buffer.channel_count(), std::move(out));
}

}  // namespace pocket
