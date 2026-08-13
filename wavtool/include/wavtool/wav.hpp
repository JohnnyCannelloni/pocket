#pragma once

#include <cstddef>
#include <span>

#include "wavtool/audio_buffer.hpp"
#include "wavtool/result.hpp"

namespace wavtool {

// Parses a complete WAV file already in memory: validates the RIFF/WAVE
// container, checks the format is 16-bit PCM (the only format wavtool
// supports), and assembles the sample data into an AudioBuffer.
[[nodiscard]] Result<AudioBuffer> parse_wav(std::span<const std::byte> bytes);

}  // namespace wavtool
