#include "wavtool/audio_ops.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace wavtool {

AudioBuffer apply_gain(const AudioBuffer& buffer, double factor) {
  constexpr double kMin = static_cast<double>(std::numeric_limits<std::int16_t>::min());
  constexpr double kMax = static_cast<double>(std::numeric_limits<std::int16_t>::max());

  std::vector<std::int16_t> out(buffer.samples().begin(), buffer.samples().end());
  for (std::int16_t& sample : out) {
    const double scaled = static_cast<double>(sample) * factor;
    const double clamped = std::clamp(scaled, kMin, kMax);
    sample = static_cast<std::int16_t>(std::lround(clamped));
  }
  return AudioBuffer(buffer.sample_rate(), buffer.channel_count(), std::move(out));
}

AudioBuffer to_mono(const AudioBuffer& buffer) {
  const auto channels = static_cast<std::size_t>(buffer.channel_count());
  const auto frames = buffer.frame_count();
  const auto in = buffer.samples();

  std::vector<std::int16_t> out(frames);
  for (std::size_t frame = 0; frame < frames; ++frame) {
    long sum = 0;
    for (std::size_t ch = 0; ch < channels; ++ch) {
      sum += in[frame * channels + ch];
    }
    const double average = static_cast<double>(sum) / static_cast<double>(channels);
    out[frame] = static_cast<std::int16_t>(std::lround(average));
  }
  return AudioBuffer(buffer.sample_rate(), 1, std::move(out));
}

AudioBuffer trim(const AudioBuffer& buffer, std::size_t start_frame, std::size_t end_frame) {
  assert(start_frame <= end_frame && end_frame <= buffer.frame_count());

  const auto channels = static_cast<std::size_t>(buffer.channel_count());
  const auto sub = buffer.samples().subspan(start_frame * channels,
                                             (end_frame - start_frame) * channels);
  std::vector<std::int16_t> out(sub.begin(), sub.end());
  return AudioBuffer(buffer.sample_rate(), buffer.channel_count(), std::move(out));
}

}  // namespace wavtool
