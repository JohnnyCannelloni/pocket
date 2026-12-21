#pragma once

#include <cstddef>
#include <span>

#include "pocket/audio_buffer.hpp"
#include "pocket/result.hpp"

namespace pocket {

// Parses a complete MP3 file already in memory, using dr_mp3. Decodes
// straight to float, which avoids a lossy trip through int16.
[[nodiscard]] Result<AudioBuffer> parse_mp3(std::span<const std::byte> bytes);

}  // namespace pocket
