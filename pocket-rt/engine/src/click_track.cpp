#include "pocket/click_track.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

#include "click.hpp"

namespace pocket {

namespace {

// Mixes one click into interleaved `out` starting at `beat_start`, cut short
// if it would run past the last frame.
void mix_click(std::vector<float>& out, std::size_t channels, std::span<const float> click,
               std::size_t beat_start) {
  const std::size_t frame_count = out.size() / channels;
  const std::size_t click_frames = std::min(click.size(), frame_count - beat_start);

  for (std::size_t i = 0; i < click_frames; ++i) {
    const std::size_t frame = beat_start + i;
    for (std::size_t ch = 0; ch < channels; ++ch) {
      const std::size_t idx = frame * channels + ch;
      out[idx] = std::clamp(out[idx] + click[i], -1.0f, 1.0f);
    }
  }
}

}  // namespace

AudioBuffer add_click_track(const AudioBuffer& buffer, double bpm) {
  const auto channels = static_cast<std::size_t>(buffer.channel_count());
  const auto frame_count = buffer.frame_count();
  const double frames_per_beat = static_cast<double>(buffer.sample_rate()) * 60.0 / bpm;
  const std::vector<float> click = detail::synthesize_click(buffer.sample_rate());

  std::vector<float> out(buffer.samples().begin(), buffer.samples().end());

  for (double beat_frame_d = 0.0; static_cast<std::size_t>(beat_frame_d) < frame_count;
       beat_frame_d += frames_per_beat) {
    mix_click(out, channels, click, static_cast<std::size_t>(beat_frame_d));
  }

  return AudioBuffer(buffer.sample_rate(), buffer.channel_count(), std::move(out));
}

AudioBuffer add_click_track(const AudioBuffer& buffer, std::span<const double> beat_seconds) {
  const auto channels = static_cast<std::size_t>(buffer.channel_count());
  const auto frame_count = buffer.frame_count();
  const auto sample_rate = static_cast<double>(buffer.sample_rate());
  const std::vector<float> click = detail::synthesize_click(buffer.sample_rate());

  std::vector<float> out(buffer.samples().begin(), buffer.samples().end());

  for (const double seconds : beat_seconds) {
    const double beat_frame_d = std::round(seconds * sample_rate);
    // Written as a negated in-range test so NaN is skipped too.
    if (!(seconds >= 0.0 && beat_frame_d < static_cast<double>(frame_count))) {
      continue;
    }
    mix_click(out, channels, click, static_cast<std::size_t>(beat_frame_d));
  }

  return AudioBuffer(buffer.sample_rate(), buffer.channel_count(), std::move(out));
}

}  // namespace pocket
