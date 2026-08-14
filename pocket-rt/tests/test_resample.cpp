#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <vector>

#include "pocket/audio_buffer.hpp"
#include "pocket/resample.hpp"

using pocket::AudioBuffer;

TEST_CASE("resample_speed shortens playback when speed > 1", "[resample]") {
  const AudioBuffer buf(44100, 1, std::vector<float>(1000, 0.0f));

  const auto out = pocket::resample_speed(buf, 2.0);

  CHECK(out.frame_count() == 500);
  // Same sample rate on purpose: playing the shorter buffer back normally
  // is exactly what makes it sound faster.
  CHECK(out.sample_rate() == buf.sample_rate());
}

TEST_CASE("resample_speed lengthens playback when speed < 1", "[resample]") {
  const AudioBuffer buf(44100, 1, std::vector<float>(1000, 0.0f));

  const auto out = pocket::resample_speed(buf, 0.5);

  CHECK(out.frame_count() == 2000);
}

TEST_CASE("resample_speed linearly interpolates between input samples", "[resample]") {
  // A perfect ramp (value == frame index) is a strong test: linear
  // interpolation of a line reproduces the line exactly, so output[i]
  // should equal i * speed exactly, up to float precision.
  std::vector<float> ramp(10);
  for (std::size_t i = 0; i < ramp.size(); ++i) {
    ramp[i] = static_cast<float>(i);
  }
  const AudioBuffer buf(44100, 1, ramp);

  const auto out = pocket::resample_speed(buf, 1.5);

  REQUIRE(out.frame_count() == 6);
  for (std::size_t i = 0; i < out.frame_count(); ++i) {
    CHECK(out.samples()[i] == Catch::Approx(static_cast<double>(i) * 1.5));
  }
}

TEST_CASE("resample_speed preserves channel count and interleaving", "[resample]") {
  // 4 stereo frames: (0,100), (1,101), (2,102), (3,103).
  const AudioBuffer buf(44100, 2, {0.0f, 100.0f, 1.0f, 101.0f, 2.0f, 102.0f, 3.0f, 103.0f});

  const auto out = pocket::resample_speed(buf, 2.0);

  REQUIRE(out.channel_count() == 2);
  REQUIRE(out.frame_count() == 2);
  CHECK(out.samples()[0] == Catch::Approx(0.0f));    // left, frame 0
  CHECK(out.samples()[1] == Catch::Approx(100.0f));  // right, frame 0
  CHECK(out.samples()[2] == Catch::Approx(2.0f));    // left, frame 1 (input_pos == 2)
  CHECK(out.samples()[3] == Catch::Approx(102.0f));  // right, frame 1
}
