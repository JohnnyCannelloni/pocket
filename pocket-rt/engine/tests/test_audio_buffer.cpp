#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <vector>

#include "pocket/audio_buffer.hpp"

using pocket::AudioBuffer;

TEST_CASE("AudioBuffer exposes sample rate, channel count, and samples", "[audio_buffer]") {
  AudioBuffer buf(44100, 2, {0.5f, -0.5f, 0.25f, -0.25f});

  CHECK(buf.sample_rate() == 44100);
  CHECK(buf.channel_count() == 2);
  CHECK(buf.samples().size() == 4);
  CHECK(buf.samples()[0] == Catch::Approx(0.5f));
}

TEST_CASE("frame_count divides sample count by channel count", "[audio_buffer]") {
  const AudioBuffer stereo(44100, 2, std::vector<float>(8, 0.0f));
  const AudioBuffer mono(44100, 1, std::vector<float>(8, 0.0f));

  CHECK(stereo.frame_count() == 4);
  CHECK(mono.frame_count() == 8);
}

TEST_CASE("copying an AudioBuffer deep-copies its samples", "[audio_buffer]") {
  const AudioBuffer original(44100, 1, {0.1f, 0.2f, 0.3f});
  AudioBuffer copy = original;  // Rule of 0: compiler-generated copy ctor

  copy.samples()[0] = 0.999f;

  CHECK(copy.samples()[0] == Catch::Approx(0.999f));
  CHECK(original.samples()[0] == Catch::Approx(0.1f));  // the copy owns independent storage
}
