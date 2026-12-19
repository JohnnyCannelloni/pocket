#include "pocket/wsola.hpp"

#include <cassert>
#include <cstddef>
#include <utility>
#include <vector>

#include "pocket/playback_stream.hpp"

namespace pocket {

// One stretch implementation: the offline version is just the live stream
// rendered start to finish.
AudioBuffer wsola_stretch(const AudioBuffer& buffer, double speed) {
  assert(speed > 0.0);

  const auto channels = static_cast<std::size_t>(buffer.channel_count());
  // Same output length formula as resample_speed, so the two are
  // interchangeable from the caller's point of view.
  const auto out_frames =
      static_cast<std::size_t>(static_cast<double>(buffer.frame_count()) / speed);

  // Zero-initialized, so anything the stream doesn't fill stays silent.
  std::vector<float> out(out_frames * channels, 0.0f);
  if (!out.empty()) {
    PlaybackStream stream(buffer);
    stream.render(out, speed, false);
  }

  return AudioBuffer(buffer.sample_rate(), buffer.channel_count(), std::move(out));
}

}  // namespace pocket
