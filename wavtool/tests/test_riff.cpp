#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "wav_builder.hpp"
#include "wavtool/error.hpp"
#include "wavtool/riff.hpp"

using wavtool::ParseError;

TEST_CASE("find_chunks locates fmt and data in a minimal valid WAV", "[riff]") {
  WavBuilder w;
  w.riff_header("WAVE")
      .chunk("fmt ", fill(16, std::byte{0xAB}))
      .chunk("data", fill(4, std::byte{0xCD}));

  auto result = wavtool::find_chunks(w.bytes());

  REQUIRE(result.ok());
  CHECK(result.value().fmt.size() == 16);
  CHECK(result.value().data.size() == 4);
  CHECK(std::to_integer<unsigned>(result.value().fmt[0]) == 0xAB);
  CHECK(std::to_integer<unsigned>(result.value().data[0]) == 0xCD);
}

TEST_CASE("find_chunks rejects a non-RIFF file", "[riff]") {
  WavBuilder w;
  w.chunk("fake", fill(4, std::byte{0}));  // first 4 bytes aren't "RIFF"

  auto result = wavtool::find_chunks(w.bytes());

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::NotRiff);
}

TEST_CASE("find_chunks rejects a RIFF that isn't WAVE", "[riff]") {
  WavBuilder w;
  w.riff_header("AVI ");

  auto result = wavtool::find_chunks(w.bytes());

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::NotWave);
}

TEST_CASE("find_chunks reports a missing fmt chunk", "[riff]") {
  WavBuilder w;
  w.riff_header("WAVE").chunk("data", fill(4, std::byte{0}));

  auto result = wavtool::find_chunks(w.bytes());

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::MissingFmtChunk);
}

TEST_CASE("find_chunks reports a missing data chunk", "[riff]") {
  WavBuilder w;
  w.riff_header("WAVE").chunk("fmt ", fill(16, std::byte{0}));

  auto result = wavtool::find_chunks(w.bytes());

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::MissingDataChunk);
}

TEST_CASE("find_chunks skips an odd-sized chunk's padding byte", "[riff]") {
  WavBuilder w;
  w.riff_header("WAVE")
      .chunk("LIST", fill(5, std::byte{0}))  // odd size -> 1 pad byte follows
      .chunk("fmt ", fill(16, std::byte{0}))
      .chunk("data", fill(4, std::byte{0xEE}));

  auto result = wavtool::find_chunks(w.bytes());

  REQUIRE(result.ok());
  CHECK(std::to_integer<unsigned>(result.value().data[0]) == 0xEE);
}

TEST_CASE("find_chunks rejects a chunk size larger than the buffer", "[riff]") {
  WavBuilder w;
  w.riff_header("WAVE").chunk_with_declared_size("data", 1000, fill(4, std::byte{0}));

  auto result = wavtool::find_chunks(w.bytes());

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::TruncatedFile);
}

TEST_CASE("find_chunks rejects a buffer shorter than the RIFF header", "[riff]") {
  const std::vector<std::byte> bytes(8, std::byte{0});

  auto result = wavtool::find_chunks(bytes);

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::TruncatedFile);
}
