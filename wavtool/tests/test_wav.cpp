#include <catch2/catch_test_macros.hpp>

#include <cstddef>

#include "wav_builder.hpp"
#include "wavtool/error.hpp"
#include "wavtool/wav.hpp"

using wavtool::ParseError;

TEST_CASE("parse_wav builds an AudioBuffer from a valid 16-bit PCM file", "[wav]") {
  WavBuilder w;
  w.riff_header("WAVE")
      .chunk("fmt ", pcm_fmt_payload(2, 44100, 16))
      .chunk("data", fill(8, std::byte{0}));  // 2 stereo frames of silence

  const auto result = wavtool::parse_wav(w.bytes());

  REQUIRE(result.ok());
  const auto& buf = result.value();
  CHECK(buf.sample_rate() == 44100);
  CHECK(buf.channel_count() == 2);
  CHECK(buf.frame_count() == 2);
}

TEST_CASE("parse_wav rejects a non-PCM format tag", "[wav]") {
  auto fmt_payload = pcm_fmt_payload(2, 44100, 16);
  fmt_payload[0] = std::byte{3};  // IEEE float format tag, not PCM

  WavBuilder w;
  w.riff_header("WAVE").chunk("fmt ", fmt_payload).chunk("data", fill(8, std::byte{0}));

  const auto result = wavtool::parse_wav(w.bytes());

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::UnsupportedFormat);
}

TEST_CASE("parse_wav rejects a bit depth other than 16", "[wav]") {
  WavBuilder w;
  w.riff_header("WAVE")
      .chunk("fmt ", pcm_fmt_payload(1, 44100, 8))
      .chunk("data", fill(4, std::byte{0}));

  const auto result = wavtool::parse_wav(w.bytes());

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::UnsupportedFormat);
}

TEST_CASE("parse_wav rejects a fmt chunk shorter than 16 bytes", "[wav]") {
  WavBuilder w;
  w.riff_header("WAVE").chunk("fmt ", fill(10, std::byte{0})).chunk("data", fill(4, std::byte{0}));

  const auto result = wavtool::parse_wav(w.bytes());

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::TruncatedFile);
}

TEST_CASE("parse_wav rejects a data chunk that isn't a whole number of frames", "[wav]") {
  WavBuilder w;
  w.riff_header("WAVE")
      .chunk("fmt ", pcm_fmt_payload(2, 44100, 16))
      .chunk("data", fill(3, std::byte{0}));  // 3 bytes, not a multiple of 4 (2ch * 2 bytes)

  const auto result = wavtool::parse_wav(w.bytes());

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::TruncatedFile);
}

TEST_CASE("parse_wav propagates RIFF-level errors like a missing data chunk", "[wav]") {
  WavBuilder w;
  w.riff_header("WAVE").chunk("fmt ", pcm_fmt_payload(2, 44100, 16));

  const auto result = wavtool::parse_wav(w.bytes());

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::MissingDataChunk);
}
