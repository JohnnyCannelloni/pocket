#include "pocket/wav.hpp"

#include <cstdint>
#include <utility>
#include <vector>

#include "byte_read.hpp"
#include "pocket/riff.hpp"

namespace pocket {

namespace {

// A PCM fmt chunk is at minimum: format tag, channels, sample rate, byte
// rate, block align, bits per sample -- 2+2+4+4+2+2 bytes. WAVE_FORMAT_EXTENSIBLE
// and friends add more fields after this, which we don't need and ignore.
constexpr std::size_t kMinFmtChunkSize = 16;
constexpr std::uint16_t kPcmFormatTag = 1;
constexpr std::uint16_t kSupportedBitsPerSample = 16;

// int16_t's range is asymmetric ([-32768, 32767]); dividing by 32768 keeps
// -32768 landing exactly on -1.0f instead of letting +32767 overshoot past
// +1.0f under the other common convention (divide by 32767).
constexpr float kInt16Scale = 32768.0f;

}  // namespace

Result<AudioBuffer> parse_wav(std::span<const std::byte> bytes) {
  const auto chunks = find_chunks(bytes);
  if (!chunks.ok()) {
    return chunks.error();
  }

  const auto fmt = chunks.value().fmt;
  if (fmt.size() < kMinFmtChunkSize) {
    return ParseError::TruncatedFile;
  }

  const std::uint16_t format_tag = detail::read_u16le(fmt, 0);
  const std::uint16_t channel_count = detail::read_u16le(fmt, 2);
  const std::uint32_t sample_rate = detail::read_u32le(fmt, 4);
  const std::uint16_t bits_per_sample = detail::read_u16le(fmt, 14);

  if (format_tag != kPcmFormatTag || bits_per_sample != kSupportedBitsPerSample ||
      channel_count == 0) {
    return ParseError::UnsupportedFormat;
  }

  const auto data = chunks.value().data;
  const auto bytes_per_frame = static_cast<std::size_t>(channel_count) * sizeof(std::int16_t);
  if (data.size() % bytes_per_frame != 0) {
    return ParseError::TruncatedFile;
  }

  std::vector<float> samples(data.size() / sizeof(std::int16_t));
  for (std::size_t i = 0; i < samples.size(); ++i) {
    const auto raw =
        static_cast<std::int16_t>(detail::read_u16le(data, i * sizeof(std::int16_t)));
    samples[i] = static_cast<float>(raw) / kInt16Scale;
  }

  return AudioBuffer(sample_rate, channel_count, std::move(samples));
}

}  // namespace pocket
