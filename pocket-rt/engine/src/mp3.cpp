#include "pocket/mp3.hpp"

// dr_mp3 is a single-header, STB-style C library: this is the one
// translation unit where DR_MP3_IMPLEMENTATION is defined, generating the
// actual decoder. DR_MP3_NO_STDIO drops its file-path API -- we only ever
// decode bytes already read into memory by pocket::read_file, matching
// parse_wav's shape.
//
// The header is C, compiled here under our -Wall -Wextra -Wpedantic -Wshadow
// -Wconversion -Wsign-conversion -Werror flags, and it is not warning-clean
// under those (implicit int/float narrowing and signedness changes
// throughout its bit-reading internals). Silencing that is scoped to just
// this #include, not the whole file, so -Werror still applies in full to the
// wrapper code below.
#define DR_MP3_NO_STDIO
#define DR_MP3_IMPLEMENTATION
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wsign-conversion"
#pragma clang diagnostic ignored "-Wimplicit-int-float-conversion"
#pragma clang diagnostic ignored "-Wstring-conversion"
#endif
#include <dr_mp3.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#include <cstdint>
#include <vector>

namespace pocket {

Result<AudioBuffer> parse_mp3(std::span<const std::byte> bytes) {
  drmp3_config config{};
  drmp3_uint64 frame_count = 0;
  float* frames = drmp3_open_memory_and_read_pcm_frames_f32(bytes.data(), bytes.size(), &config,
                                                              &frame_count, nullptr);
  if (frames == nullptr) {
    return ParseError::UnsupportedFormat;
  }

  const auto sample_count = static_cast<std::size_t>(frame_count) * config.channels;
  std::vector<float> samples(frames, frames + sample_count);
  drmp3_free(frames, nullptr);

  return AudioBuffer(static_cast<std::uint32_t>(config.sampleRate),
                      static_cast<std::uint16_t>(config.channels), std::move(samples));
}

}  // namespace pocket
