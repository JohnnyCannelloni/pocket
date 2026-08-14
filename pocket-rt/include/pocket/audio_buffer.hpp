#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace pocket {

// Decoded PCM samples, normalized to float in [-1, 1], plus the metadata
// needed to interpret them. Rule of 0, same reasoning as wavtool's version:
// std::vector already owns the storage correctly, nothing to write by hand.
//
// float instead of int16_t: this feeds the WSOLA time-stretch and
// click-track mixing later, both of which do real arithmetic (resampling,
// overlap-add gain windows) that's naturally lossy and awkward in
// fixed-point. This buffer is filled once at load time, off the real-time
// thread -- the audio callback itself never touches a std::vector, it reads
// from separate preallocated/ring buffers fed by this one.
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
