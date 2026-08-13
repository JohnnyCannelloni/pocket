#pragma once

#include <cstddef>
#include <vector>

#include "wavtool/audio_buffer.hpp"

namespace wavtool {

// Serializes buffer as a minimal 16-bit PCM WAV file: RIFF/WAVE container, a
// 16-byte fmt chunk, then the raw interleaved samples as the data chunk.
// Pure and total -- an AudioBuffer already satisfies every invariant this
// needs, so there's no failure mode here and nothing to wrap in a Result.
[[nodiscard]] std::vector<std::byte> encode_wav(const AudioBuffer& buffer);

}  // namespace wavtool
