#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <vector>

#include "pocket/error.hpp"
#include "pocket/io.hpp"
#include "pocket/mp3.hpp"

using pocket::ParseError;

namespace {

// A genuine MP3 can't be hand-built byte-by-byte the way the WAV tests build
// one with WavBuilder -- it's an entropy-coded format. This fixture is a
// real 2-second, 440 Hz mono tone encoded at 44100 Hz with libmp3lame.
std::filesystem::path fixture_path() {
  return std::filesystem::path(POCKET_TEST_FIXTURES_DIR) / "tone_440hz.mp3";
}

}  // namespace

TEST_CASE("parse_mp3 decodes a real MP3 fixture to float PCM in [-1, 1]", "[mp3]") {
  const auto bytes = pocket::read_file(fixture_path());
  REQUIRE(bytes.ok());

  const auto result = pocket::parse_mp3(bytes.value());

  REQUIRE(result.ok());
  const auto& buf = result.value();
  CHECK(buf.sample_rate() == 44100);
  CHECK(buf.channel_count() == 1);

  // Encoder priming/padding samples mean the decoded length isn't exactly
  // 2.0s -- this CBR file carries no Xing/LAME tag for dr_mp3 to trim
  // against, so allow slack rather than pinning an exact frame count.
  const double duration_seconds =
      static_cast<double>(buf.frame_count()) / static_cast<double>(buf.sample_rate());
  CHECK(duration_seconds > 1.9);
  CHECK(duration_seconds < 2.2);

  REQUIRE_FALSE(buf.samples().empty());
  const bool all_in_range =
      std::all_of(buf.samples().begin(), buf.samples().end(),
                  [](float s) { return s >= -1.0f && s <= 1.0f; });
  CHECK(all_in_range);

  // A real sine tone isn't silence -- confirms we decoded actual audio, not
  // a buffer of zeros from a decoder that silently gave up early.
  const bool any_nonzero =
      std::any_of(buf.samples().begin(), buf.samples().end(), [](float s) { return s != 0.0f; });
  CHECK(any_nonzero);
}

TEST_CASE("parse_mp3 rejects data that isn't a valid MP3 bitstream", "[mp3]") {
  const std::array<std::byte, 8> garbage{std::byte{'n'}, std::byte{'o'}, std::byte{'t'},
                                          std::byte{'m'}, std::byte{'p'}, std::byte{'3'},
                                          std::byte{0},   std::byte{0}};

  const auto result = pocket::parse_mp3(garbage);

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::UnsupportedFormat);
}
