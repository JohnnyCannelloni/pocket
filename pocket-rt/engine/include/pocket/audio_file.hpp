#pragma once

#include <cstddef>
#include <filesystem>
#include <span>

#include "pocket/audio_buffer.hpp"
#include "pocket/result.hpp"

namespace pocket {

// Parses `bytes` as WAV or MP3, going by path's extension (any case).
[[nodiscard]] Result<AudioBuffer> parse_audio_file(std::span<const std::byte> bytes,
                                                     const std::filesystem::path& path);

}  // namespace pocket
