#pragma once

#include <cstddef>
#include <span>

#include "pocket/audio_buffer.hpp"
#include "pocket/result.hpp"

namespace pocket {

// Parses a complete WAV file already in memory: validates the RIFF/WAVE
// container, checks the format is 16-bit PCM (the only format pocket
// supports), and assembles the sample data into an AudioBuffer, normalized
// to float in [-1, 1].
[[nodiscard]] Result<AudioBuffer> parse_wav(std::span<const std::byte> bytes);

}  // namespace pocket
