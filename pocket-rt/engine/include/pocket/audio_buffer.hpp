#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace pocket {

// Decoded PCM samples (float, normalized to [-1, 1]) plus the metadata to
// interpret them. Rule of 0 -- std::vector already manages the storage.
//
// float, not int16_t: feeds resampling/mixing math that's awkward in
// fixed-point. Filled once at load time; the real-time audio callback
// never touches this directly, only preallocated buffers fed from it.
class AudioBuffer {
 public:
  AudioBuffer(std::uint32_t sample_rate, std::uint16_t channel_count,
              std::vector<float> samples);

  [[nodiscard]] std::uint32_t sample_rate() const noexcept { return sample_rate_; }
  [[nodiscard]] std::uint16_t channel_count() const noexcept { return channel_count_; }

  // One frame = one sample per channel. Storage is interleaved, so frame N's
  // channels live at samples()[N * channel_count, (N + 1) * channel_count).
  [[nodiscard]] std::size_t frame_count() const noexcept;

  [[nodiscard]] std::span<const float> samples() const noexcept { return samples_; }
  [[nodiscard]] std::span<float> samples() noexcept { return samples_; }

 private:
  std::uint32_t sample_rate_;
  std::uint16_t channel_count_;
  std::vector<float> samples_;
};

}  // namespace pocket
