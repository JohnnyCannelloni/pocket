#pragma once

#include <cstddef>
#include <span>

#include "wavtool/result.hpp"

namespace wavtool {

// The two chunks the parser actually needs, as views into the caller's
// buffer -- find_chunks() never copies, so these spans are only valid for as
// long as the input span they were taken from is.
struct WavChunks {
  std::span<const std::byte> fmt;
  std::span<const std::byte> data;
};

// Validates the RIFF/WAVE container and locates the 'fmt ' and 'data'
// sub-chunks, skipping over anything else (LIST, fact, ...) along the way.
// Does no format-specific validation -- whether fmt describes 16-bit PCM is
// a later increment's problem.
[[nodiscard]] Result<WavChunks> find_chunks(std::span<const std::byte> bytes);

}  // namespace wavtool
