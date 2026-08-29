#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <vector>

#include "pocket/audio_buffer.hpp"
#include "pocket/audio_ops.hpp"
#include "pocket/wsola.hpp"

using pocket::AudioBuffer;

namespace {

// A ramp (value == frame index) makes it trivial to tell which source frames
// ended up where after trim/concat, without needing a separate "expected"
// buffer built by hand.
std::vector<float> ramp(std::size_t frame_count) {
  std::vector<float> samples(frame_count);
  for (std::size_t i = 0; i < frame_count; ++i) {
    samples[i] = static_cast<float>(i);
  }
  return samples;
}

}  // namespace

TEST_CASE("trim extracts the requested frame range", "[audio_ops]") {
  const AudioBuffer buf(44100, 1, ramp(10));

  const auto out = pocket::trim(buf, 3, 7);

  REQUIRE(out.frame_count() == 4);
  CHECK(out.sample_rate() == buf.sample_rate());
  CHECK(out.channel_count() == buf.channel_count());
  CHECK(out.samples()[0] == Catch::Approx(3.0f));
  CHECK(out.samples()[3] == Catch::Approx(6.0f));
}

TEST_CASE("trim preserves interleaving for multi-channel buffers", "[audio_ops]") {
  // 4 stereo frames: (0,100), (1,101), (2,102), (3,103).
  const AudioBuffer buf(44100, 2, {0.0f, 100.0f, 1.0f, 101.0f, 2.0f, 102.0f, 3.0f, 103.0f});

  const auto out = pocket::trim(buf, 1, 3);

  REQUIRE(out.channel_count() == 2);
  REQUIRE(out.frame_count() == 2);
  CHECK(out.samples()[0] == Catch::Approx(1.0f));    // left, frame 0
  CHECK(out.samples()[1] == Catch::Approx(101.0f));  // right, frame 0
  CHECK(out.samples()[2] == Catch::Approx(2.0f));    // left, frame 1
  CHECK(out.samples()[3] == Catch::Approx(102.0f));  // right, frame 1
}

TEST_CASE("trim with start == end returns an empty buffer", "[audio_ops]") {
  const AudioBuffer buf(44100, 1, ramp(10));

  const auto out = pocket::trim(buf, 5, 5);

  CHECK(out.frame_count() == 0);
}

TEST_CASE("trim of the full range reproduces the source", "[audio_ops]") {
  const AudioBuffer buf(44100, 1, ramp(10));

  const auto out = pocket::trim(buf, 0, buf.frame_count());

  REQUIRE(out.frame_count() == buf.frame_count());
  for (std::size_t i = 0; i < out.frame_count(); ++i) {
    CHECK(out.samples()[i] == Catch::Approx(buf.samples()[i]));
  }
}

TEST_CASE("concat joins two buffers end to end", "[audio_ops]") {
  const AudioBuffer a(44100, 1, ramp(3));               // 0, 1, 2
  const AudioBuffer b(44100, 1, {10.0f, 11.0f, 12.0f});  // 10, 11, 12

  const auto out = pocket::concat(a, b);

  REQUIRE(out.frame_count() == 6);
  CHECK(out.sample_rate() == a.sample_rate());
  CHECK(out.channel_count() == a.channel_count());
  const std::vector<float> expected{0.0f, 1.0f, 2.0f, 10.0f, 11.0f, 12.0f};
  for (std::size_t i = 0; i < expected.size(); ++i) {
    CHECK(out.samples()[i] == Catch::Approx(expected[i]));
  }
}

TEST_CASE("concat with an empty first buffer reproduces the second", "[audio_ops]") {
  const AudioBuffer empty(44100, 1, std::vector<float>{});
  const AudioBuffer b(44100, 1, ramp(5));

  const auto out = pocket::concat(empty, b);

  REQUIRE(out.frame_count() == b.frame_count());
  for (std::size_t i = 0; i < out.frame_count(); ++i) {
    CHECK(out.samples()[i] == Catch::Approx(b.samples()[i]));
  }
}

TEST_CASE("concat with an empty second buffer reproduces the first", "[audio_ops]") {
  const AudioBuffer a(44100, 1, ramp(5));
  const AudioBuffer empty(44100, 1, std::vector<float>{});

  const auto out = pocket::concat(a, empty);

  REQUIRE(out.frame_count() == a.frame_count());
  for (std::size_t i = 0; i < out.frame_count(); ++i) {
    CHECK(out.samples()[i] == Catch::Approx(a.samples()[i]));
  }
}

// Exercises the exact composition the UI will use to change one segment's
// speed in place: trim out the segment, stretch just that piece, and stitch
// the three pieces back together. The before/after regions should pass
// through untouched; only the middle should differ from the source.
TEST_CASE("trim + wsola_stretch + concat edits only the selected segment", "[audio_ops]") {
  constexpr std::size_t kSourceFrames = 1000;
  constexpr std::size_t kSegStart = 300;
  constexpr std::size_t kSegEnd = 700;
  constexpr double kSegmentSpeed = 2.0;

  const AudioBuffer source(44100, 1, ramp(kSourceFrames));

  const auto before = pocket::trim(source, 0, kSegStart);
  const auto segment = pocket::trim(source, kSegStart, kSegEnd);
  const auto after = pocket::trim(source, kSegEnd, source.frame_count());

  const auto stretched = pocket::wsola_stretch(segment, kSegmentSpeed);
  const auto edited = pocket::concat(pocket::concat(before, stretched), after);

  // Segment is 400 frames; wsola_stretch at speed 2.0 halves it, matching
  // resample_speed's out_frames = floor(in_frames / speed) convention.
  const std::size_t expected_stretched_frames = 200;
  REQUIRE(stretched.frame_count() == expected_stretched_frames);

  const std::size_t expected_total =
      kSegStart + expected_stretched_frames + (kSourceFrames - kSegEnd);
  REQUIRE(expected_total == 800);
  REQUIRE(edited.frame_count() == expected_total);

  // Before the segment: edited[0, 300) must be byte-identical to source[0, 300).
  for (std::size_t i = 0; i < kSegStart; ++i) {
    CHECK(edited.samples()[i] == source.samples()[i]);
  }

  // After the segment: edited[500, 800) must be byte-identical to
  // source[700, 1000) -- the stretched segment shifted the splice point but
  // didn't touch this region's content.
  const std::size_t after_start_in_edited = kSegStart + expected_stretched_frames;
  for (std::size_t i = 0; i < after.frame_count(); ++i) {
    CHECK(edited.samples()[after_start_in_edited + i] == source.samples()[kSegEnd + i]);
  }

  // The middle region is exactly the stretched segment's own output -- this
  // is what the concat composition is responsible for placing correctly.
  for (std::size_t i = 0; i < stretched.frame_count(); ++i) {
    CHECK(edited.samples()[kSegStart + i] == stretched.samples()[i]);
  }
}
