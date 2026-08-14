#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include "pocket/error.hpp"
#include "pocket/wav.hpp"
#include "wav_builder.hpp"

using pocket::ParseError;

namespace {

std::vector<std::byte> pack_s16le(std::initializer_list<std::int16_t> values) {
  std::vector<std::byte> out;
  for (const std::int16_t v : values) {
    const auto u = static_cast<std::uint16_t>(v);
    out.push_back(std::byte{static_cast<unsigned char>(u & 0xFFU)});
    out.push_back(std::byte{static_cast<unsigned char>((u >> 8) & 0xFFU)});
  }
  return out;
}

}  // namespace

TEST_CASE("parse_wav normalizes 16-bit PCM samples to float in [-1, 1]", "[wav]") {
  WavBuilder w;
  w.riff_header("WAVE")
      .chunk("fmt ", pcm_fmt_payload(1, 44100, 16))
      .chunk("data", pack_s16le({16384, -16384, 32767, -32768, 0}));

  const auto result = pocket::parse_wav(w.bytes());

  REQUIRE(result.ok());
  const auto& buf = result.value();
  REQUIRE(buf.samples().size() == 5);
  CHECK(buf.samples()[0] == Catch::Approx(0.5f));
  CHECK(buf.samples()[1] == Catch::Approx(-0.5f));
  CHECK(buf.samples()[2] == Catch::Approx(32767.0f / 32768.0f));
  CHECK(buf.samples()[3] == Catch::Approx(-1.0f));  // exact: -32768 / 32768
  CHECK(buf.samples()[4] == Catch::Approx(0.0f));
}

TEST_CASE("parse_wav rejects a non-PCM format tag", "[wav]") {
  auto fmt_payload = pcm_fmt_payload(2, 44100, 16);
  fmt_payload[0] = std::byte{3};  // IEEE float format tag, not PCM

  WavBuilder w;
  w.riff_header("WAVE").chunk("fmt ", fmt_payload).chunk("data", fill(8, std::byte{0}));

  const auto result = pocket::parse_wav(w.bytes());

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::UnsupportedFormat);
}

TEST_CASE("parse_wav rejects a bit depth other than 16", "[wav]") {
  WavBuilder w;
  w.riff_header("WAVE")
      .chunk("fmt ", pcm_fmt_payload(1, 44100, 8))
      .chunk("data", fill(4, std::byte{0}));

  const auto result = pocket::parse_wav(w.bytes());

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::UnsupportedFormat);
}

TEST_CASE("parse_wav rejects a fmt chunk shorter than 16 bytes", "[wav]") {
  WavBuilder w;
  w.riff_header("WAVE").chunk("fmt ", fill(10, std::byte{0})).chunk("data", fill(4, std::byte{0}));

  const auto result = pocket::parse_wav(w.bytes());

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::TruncatedFile);
}

TEST_CASE("parse_wav rejects a data chunk that isn't a whole number of frames", "[wav]") {
  WavBuilder w;
  w.riff_header("WAVE")
      .chunk("fmt ", pcm_fmt_payload(2, 44100, 16))
      .chunk("data", fill(3, std::byte{0}));  // 3 bytes, not a multiple of 4 (2ch * 2 bytes)

  const auto result = pocket::parse_wav(w.bytes());

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::TruncatedFile);
}

TEST_CASE("parse_wav propagates RIFF-level errors like a missing data chunk", "[wav]") {
  WavBuilder w;
  w.riff_header("WAVE").chunk("fmt ", pcm_fmt_payload(2, 44100, 16));

  const auto result = pocket::parse_wav(w.bytes());

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::MissingDataChunk);
}
