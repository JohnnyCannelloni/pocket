#include "pocket/mp3.hpp"

// This is the one file that compiles dr_mp3's implementation. It isn't
// warning-clean under our flags, so a few are silenced for this include only.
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
#include <memory>
#include <utility>
#include <vector>

namespace pocket {

namespace {

struct Mp3Free {
  void operator()(float* frames) const { drmp3_free(frames, nullptr); }
};

}  // namespace

Result<AudioBuffer> parse_mp3(std::span<const std::byte> bytes) {
  drmp3_config config{};
  drmp3_uint64 frame_count = 0;
  const std::unique_ptr<float, Mp3Free> frames(drmp3_open_memory_and_read_pcm_frames_f32(
      bytes.data(), bytes.size(), &config, &frame_count, nullptr));
  if (frames == nullptr) {
    return ParseError::UnsupportedFormat;
  }

  const auto sample_count = static_cast<std::size_t>(frame_count) * config.channels;
  std::vector<float> samples(frames.get(), frames.get() + sample_count);

  return AudioBuffer(static_cast<std::uint32_t>(config.sampleRate),
                      static_cast<std::uint16_t>(config.channels), std::move(samples));
}

}  // namespace pocket
