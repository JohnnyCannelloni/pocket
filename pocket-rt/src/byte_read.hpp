#pragma once

// Internal helper, not part of pocket's public API -- lives in src/, not
// include/pocket/. Shared by riff.cpp (chunk sizes) and (eventually) wav.cpp
// (fmt chunk fields), which is what justifies pulling it out at all: two real
// callers, not a preemptive one.

#include <cstddef>
#include <cstdint>
#include <span>

namespace pocket::detail {

[[nodiscard]] inline std::uint16_t read_u16le(std::span<const std::byte> bytes,
                                               std::size_t offset) {
  return static_cast<std::uint16_t>(
      static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(bytes[offset])) |
      static_cast<std::uint16_t>(static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(
                                      bytes[offset + 1]))
                                  << 8));
}

[[nodiscard]] inline std::uint32_t read_u32le(std::span<const std::byte> bytes,
                                               std::size_t offset) {
  std::uint32_t value = 0;
  for (std::size_t i = 0; i < 4; ++i) {
    value |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset + i]))
             << (8 * i);
  }
  return value;
}

}  // namespace pocket::detail
