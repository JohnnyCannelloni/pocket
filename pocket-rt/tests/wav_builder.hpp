#pragma once

// Shared by test_riff.cpp and (eventually) test_wav.cpp -- both need to
// hand-build raw WAV byte buffers to exercise the parsing code without
// touching a real file. Not part of pocket itself, just test scaffolding.

#include <cstddef>
#include <cstdint>
#include <vector>

class WavBuilder {
 public:
  WavBuilder& riff_header(const char* form) {
    id("RIFF");
    u32(0);  // find_chunks() doesn't validate this field, see riff.cpp
    id(form);
    return *this;
  }

  WavBuilder& chunk(const char* chunk_id, std::vector<std::byte> payload) {
    id(chunk_id);
    u32(static_cast<std::uint32_t>(payload.size()));
    bytes_.insert(bytes_.end(), payload.begin(), payload.end());
    if (payload.size() % 2 != 0) {
      bytes_.push_back(std::byte{0});  // RIFF word-alignment padding
    }
    return *this;
  }

  // Writes a chunk header with a size that doesn't match the payload that
  // follows it, for exercising truncation.
  WavBuilder& chunk_with_declared_size(const char* chunk_id, std::uint32_t declared_size,
                                        std::vector<std::byte> payload) {
    id(chunk_id);
    u32(declared_size);
    bytes_.insert(bytes_.end(), payload.begin(), payload.end());
    return *this;
  }

  [[nodiscard]] const std::vector<std::byte>& bytes() const { return bytes_; }

 private:
  void id(const char* four_chars) {
    for (std::size_t i = 0; i < 4; ++i) {
      bytes_.push_back(std::byte{static_cast<unsigned char>(four_chars[i])});
    }
  }

  void u32(std::uint32_t value) {
    for (std::size_t i = 0; i < 4; ++i) {
      bytes_.push_back(std::byte{static_cast<unsigned char>((value >> (8 * i)) & 0xFFU)});
    }
  }

  std::vector<std::byte> bytes_;
};

inline std::vector<std::byte> fill(std::size_t n, std::byte value) {
  return std::vector<std::byte>(n, value);
}

// A minimal valid PCM fmt chunk payload: format tag 1, then channels, sample
// rate, byte rate, block align, bits per sample.
inline std::vector<std::byte> pcm_fmt_payload(std::uint16_t channels, std::uint32_t sample_rate,
                                               std::uint16_t bits_per_sample) {
  std::vector<std::byte> payload;

  auto push_u16 = [&payload](std::uint16_t v) {
    payload.push_back(std::byte{static_cast<unsigned char>(v & 0xFFU)});
    payload.push_back(std::byte{static_cast<unsigned char>((v >> 8) & 0xFFU)});
  };
  auto push_u32 = [&payload](std::uint32_t v) {
    for (std::size_t i = 0; i < 4; ++i) {
      payload.push_back(std::byte{static_cast<unsigned char>((v >> (8 * i)) & 0xFFU)});
    }
  };

  const auto bytes_per_sample = static_cast<std::uint32_t>(bits_per_sample / 8U);
  const auto channels_u32 = static_cast<std::uint32_t>(channels);

  push_u16(1);  // PCM format tag
  push_u16(channels);
  push_u32(sample_rate);
  push_u32(sample_rate * channels_u32 * bytes_per_sample);              // byte rate
  push_u16(static_cast<std::uint16_t>(channels_u32 * bytes_per_sample));  // block align
  push_u16(bits_per_sample);
  return payload;
}
