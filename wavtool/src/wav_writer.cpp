#include "wavtool/wav_writer.hpp"

#include <cstdint>

namespace wavtool {

namespace {

void push_id(std::vector<std::byte>& out, const char* four_chars) {
  for (std::size_t i = 0; i < 4; ++i) {
    out.push_back(std::byte{static_cast<unsigned char>(four_chars[i])});
  }
}

void push_u16le(std::vector<std::byte>& out, std::uint16_t value) {
  out.push_back(std::byte{static_cast<unsigned char>(value & 0xFFU)});
  out.push_back(std::byte{static_cast<unsigned char>((value >> 8) & 0xFFU)});
}

void push_u32le(std::vector<std::byte>& out, std::uint32_t value) {
  for (std::size_t i = 0; i < 4; ++i) {
    out.push_back(std::byte{static_cast<unsigned char>((value >> (8 * i)) & 0xFFU)});
  }
}

}  // namespace

std::vector<std::byte> encode_wav(const AudioBuffer& buffer) {
  constexpr std::uint16_t kBitsPerSample = 16;
  constexpr std::uint32_t kFmtChunkSize = 16;

  const auto samples = buffer.samples();
  const auto block_align =
      static_cast<std::uint16_t>(buffer.channel_count() * (kBitsPerSample / 8U));
  const std::uint32_t byte_rate = buffer.sample_rate() * static_cast<std::uint32_t>(block_align);
  const auto data_size = static_cast<std::uint32_t>(samples.size() * sizeof(std::int16_t));
  const std::uint32_t riff_size =
      4 /* "WAVE" */ + (8 + kFmtChunkSize) + (8 + data_size);

  std::vector<std::byte> out;
  out.reserve(12 + 8 + kFmtChunkSize + 8 + data_size);

  push_id(out, "RIFF");
  push_u32le(out, riff_size);
  push_id(out, "WAVE");

  push_id(out, "fmt ");
  push_u32le(out, kFmtChunkSize);
  push_u16le(out, 1);  // PCM format tag
  push_u16le(out, buffer.channel_count());
  push_u32le(out, buffer.sample_rate());
  push_u32le(out, byte_rate);
  push_u16le(out, block_align);
  push_u16le(out, kBitsPerSample);

  push_id(out, "data");
  push_u32le(out, data_size);
  for (const std::int16_t sample : samples) {
    push_u16le(out, static_cast<std::uint16_t>(sample));
  }

  return out;
}

}  // namespace wavtool
