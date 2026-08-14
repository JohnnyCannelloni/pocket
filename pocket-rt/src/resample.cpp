#include "pocket/resample.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <utility>
#include <vector>

namespace pocket {

AudioBuffer resample_speed(const AudioBuffer& buffer, double speed) {
  assert(speed > 0.0);

  const auto channels = static_cast<std::size_t>(buffer.channel_count());
  const auto in_frames = buffer.frame_count();
  const auto in = buffer.samples();

  const auto out_frames = static_cast<std::size_t>(static_cast<double>(in_frames) / speed);

  std::vector<float> out(out_frames * channels);
  for (std::size_t i = 0; i < out_frames; ++i) {
    const double input_pos = static_cast<double>(i) * speed;
    const auto floor_idx = static_cast<std::size_t>(input_pos);
    const auto next_idx = std::min(floor_idx + 1, in_frames - 1);
    const double frac = input_pos - static_cast<double>(floor_idx);

    for (std::size_t ch = 0; ch < channels; ++ch) {
      const double a = static_cast<double>(in[floor_idx * channels + ch]);
      const double b = static_cast<double>(in[next_idx * channels + ch]);
      out[i * channels + ch] = static_cast<float>(a * (1.0 - frac) + b * frac);
    }
  }

  return AudioBuffer(buffer.sample_rate(), buffer.channel_count(), std::move(out));
}

}  // namespace pocket
