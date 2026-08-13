#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <vector>

#include "wavtool/audio_buffer.hpp"

using wavtool::AudioBuffer;

TEST_CASE("AudioBuffer exposes sample rate, channel count, and samples", "[audio_buffer]") {
  AudioBuffer buf(44100, 2, {1, 2, 3, 4});

  CHECK(buf.sample_rate() == 44100);
  CHECK(buf.channel_count() == 2);
  CHECK(buf.samples().size() == 4);
  CHECK(buf.samples()[0] == 1);
}

TEST_CASE("frame_count divides sample count by channel count", "[audio_buffer]") {
  const AudioBuffer stereo(44100, 2, std::vector<std::int16_t>(8, 0));
  const AudioBuffer mono(44100, 1, std::vector<std::int16_t>(8, 0));

  CHECK(stereo.frame_count() == 4);
  CHECK(mono.frame_count() == 8);
}

TEST_CASE("copying an AudioBuffer deep-copies its samples", "[audio_buffer]") {
  const AudioBuffer original(44100, 1, {10, 20, 30});
  AudioBuffer copy = original;  // Rule of 0: compiler-generated copy ctor

  copy.samples()[0] = 999;

  CHECK(copy.samples()[0] == 999);
  CHECK(original.samples()[0] == 10);  // the copy owns independent storage
}
