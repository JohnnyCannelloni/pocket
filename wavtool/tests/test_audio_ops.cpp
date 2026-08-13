#include <catch2/catch_test_macros.hpp>

#include <cstdint>

#include "wavtool/audio_ops.hpp"

using wavtool::AudioBuffer;

TEST_CASE("apply_gain scales samples by the given factor", "[audio_ops]") {
  const AudioBuffer buf(44100, 1, {100, -100, 1000});

  const auto out = wavtool::apply_gain(buf, 2.0);

  CHECK(out.samples()[0] == 200);
  CHECK(out.samples()[1] == -200);
  CHECK(out.samples()[2] == 2000);
  CHECK(out.sample_rate() == buf.sample_rate());
  CHECK(out.channel_count() == buf.channel_count());
}

TEST_CASE("apply_gain saturates instead of overflowing", "[audio_ops]") {
  const AudioBuffer buf(44100, 1, {30000, -30000});

  const auto out = wavtool::apply_gain(buf, 2.0);

  CHECK(out.samples()[0] == 32767);   // int16_t max, not a wrapped negative
  CHECK(out.samples()[1] == -32768);  // int16_t min
}

TEST_CASE("to_mono averages channels per frame", "[audio_ops]") {
  // Two stereo frames: (100, 200) and (100, 101).
  const AudioBuffer stereo(44100, 2, {100, 200, 100, 101});

  const auto mono = wavtool::to_mono(stereo);

  REQUIRE(mono.channel_count() == 1);
  REQUIRE(mono.samples().size() == 2);
  CHECK(mono.samples()[0] == 150);  // exact average
  CHECK(mono.samples()[1] == 101);  // 100.5 rounds away from zero
}

TEST_CASE("trim extracts the requested frame range", "[audio_ops]") {
  // 4 mono frames, one distinct value each.
  const AudioBuffer buf(44100, 1, {10, 20, 30, 40});

  const auto out = wavtool::trim(buf, 1, 3);

  REQUIRE(out.frame_count() == 2);
  CHECK(out.samples()[0] == 20);
  CHECK(out.samples()[1] == 30);
  CHECK(out.sample_rate() == buf.sample_rate());
  CHECK(out.channel_count() == buf.channel_count());
}

TEST_CASE("trim preserves per-frame channel layout", "[audio_ops]") {
  // 3 stereo frames.
  const AudioBuffer buf(44100, 2, {1, 2, 3, 4, 5, 6});

  const auto out = wavtool::trim(buf, 1, 2);

  REQUIRE(out.frame_count() == 1);
  CHECK(out.samples()[0] == 3);
  CHECK(out.samples()[1] == 4);
}
