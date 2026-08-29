#pragma once

#include <cstddef>
#include <span>

#include "pocket/audio_buffer.hpp"
#include "pocket/result.hpp"

namespace pocket {

// Parses a complete MP3 file already in memory via dr_mp3. Decoded straight
// to float PCM -- dr_mp3 works in the float/MDCT domain internally
// regardless of the requested output format, so asking for f32 avoids an
// unnecessary (and lossy) int16 round-trip. dr_mp3's f32 conversion divides
// by 32768, so samples land in [-1, 1], matching AudioBuffer's contract.
[[nodiscard]] Result<AudioBuffer> parse_mp3(std::span<const std::byte> bytes);

}  // namespace pocket
