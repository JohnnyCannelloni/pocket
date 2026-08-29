#pragma once

#include <cstddef>
#include <filesystem>
#include <span>

#include "pocket/audio_buffer.hpp"
#include "pocket/result.hpp"

namespace pocket {

// Dispatches to parse_wav or parse_mp3 based on path's extension (matched
// case-insensitively, so .WAV/.wav/.Mp3 all work). This is the entry point
// callers should use when loading a file whose format isn't already known --
// call parse_wav/parse_mp3 directly only when the format is a given.
[[nodiscard]] Result<AudioBuffer> parse_audio_file(std::span<const std::byte> bytes,
                                                     const std::filesystem::path& path);

}  // namespace pocket
