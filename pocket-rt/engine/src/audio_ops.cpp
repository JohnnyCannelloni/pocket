#include "pocket/audio_ops.hpp"

#include <cassert>
#include <cstddef>
#include <utility>
#include <vector>

namespace pocket {

AudioBuffer trim(const AudioBuffer& buffer, std::size_t start_frame, std::size_t end_frame) {
  assert(start_frame <= end_frame && end_frame <= buffer.frame_count());

  const auto channels = static_cast<std::size_t>(buffer.channel_count());
  const auto samples = buffer.samples();

  std::vector<float> out(samples.begin() + static_cast<std::ptrdiff_t>(start_frame * channels),
                          samples.begin() + static_cast<std::ptrdiff_t>(end_frame * channels));

  return AudioBuffer(buffer.sample_rate(), buffer.channel_count(), std::move(out));
}

AudioBuffer concat(const AudioBuffer& a, const AudioBuffer& b) {
  assert(a.sample_rate() == b.sample_rate() && a.channel_count() == b.channel_count());

  std::vector<float> out;
  out.reserve(a.samples().size() + b.samples().size());
  out.insert(out.end(), a.samples().begin(), a.samples().end());
  out.insert(out.end(), b.samples().begin(), b.samples().end());

  return AudioBuffer(a.sample_rate(), a.channel_count(), std::move(out));
}

}  // namespace pocket
