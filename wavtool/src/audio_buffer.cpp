#include "wavtool/audio_buffer.hpp"

#include <cassert>
#include <utility>

namespace wavtool {

AudioBuffer::AudioBuffer(std::uint32_t sample_rate, std::uint16_t channel_count,
                          std::vector<std::int16_t> samples)
    : sample_rate_(sample_rate), channel_count_(channel_count), samples_(std::move(samples)) {
  // Interleaved storage only makes sense with a whole number of frames. A
  // caller passing a partial frame is a bug in the caller (e.g. the WAV
  // parser miscounting), not a malformed file -- assert, don't route it
  // through ParseError.
  assert(channel_count_ > 0 &&
         samples_.size() % static_cast<std::size_t>(channel_count_) == 0);
}

std::size_t AudioBuffer::frame_count() const noexcept {
  return samples_.size() / static_cast<std::size_t>(channel_count_);
}

}  // namespace wavtool
