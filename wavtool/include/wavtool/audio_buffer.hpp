#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace wavtool {

// Decoded PCM samples plus the metadata needed to interpret them. Rule of 0:
// no destructor, copy, or move is declared here -- std::vector already owns
// and manages the sample storage correctly, so the compiler-generated
// special members are exactly right and there is nothing to write by hand.
class AudioBuffer {
 public:
  AudioBuffer(std::uint32_t sample_rate, std::uint16_t channel_count,
              std::vector<std::int16_t> samples);

  [[nodiscard]] std::uint32_t sample_rate() const noexcept { return sample_rate_; }
  [[nodiscard]] std::uint16_t channel_count() const noexcept { return channel_count_; }

  // One frame = one sample per channel. Storage is interleaved, so frame N's
  // channels live at samples()[N * channel_count, (N + 1) * channel_count).
  [[nodiscard]] std::size_t frame_count() const noexcept;

  [[nodiscard]] std::span<const std::int16_t> samples() const noexcept { return samples_; }
  [[nodiscard]] std::span<std::int16_t> samples() noexcept { return samples_; }

 private:
  std::uint32_t sample_rate_;
  std::uint16_t channel_count_;
  std::vector<std::int16_t> samples_;
};

}  // namespace wavtool
