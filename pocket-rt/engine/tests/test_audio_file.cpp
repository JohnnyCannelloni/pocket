#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <filesystem>
#include <vector>

#include "pocket/audio_file.hpp"
#include "pocket/error.hpp"
#include "pocket/io.hpp"
#include "wav_builder.hpp"

using pocket::ParseError;

namespace {

std::vector<std::byte> minimal_wav_bytes() {
  WavBuilder w;
  w.riff_header("WAVE")
      .chunk("fmt ", pcm_fmt_payload(1, 44100, 16))
      .chunk("data", fill(4, std::byte{0}));
  return w.bytes();
}

}  // namespace

TEST_CASE("parse_audio_file dispatches .wav to parse_wav", "[audio_file]") {
  const auto result = pocket::parse_audio_file(minimal_wav_bytes(), "song.wav");

  REQUIRE(result.ok());
  CHECK(result.value().sample_rate() == 44100);
}

TEST_CASE("parse_audio_file matches the extension case-insensitively", "[audio_file]") {
  const auto result = pocket::parse_audio_file(minimal_wav_bytes(), "SONG.WAV");

  REQUIRE(result.ok());
  CHECK(result.value().sample_rate() == 44100);
}

TEST_CASE("parse_audio_file dispatches .mp3 to parse_mp3", "[audio_file]") {
  const auto path = std::filesystem::path(POCKET_TEST_FIXTURES_DIR) / "tone_440hz.mp3";
  const auto bytes = pocket::read_file(path);
  REQUIRE(bytes.ok());

  const auto result = pocket::parse_audio_file(bytes.value(), path);

  REQUIRE(result.ok());
  CHECK(result.value().sample_rate() == 44100);
  CHECK(result.value().channel_count() == 1);
}

TEST_CASE("parse_audio_file rejects an unrecognized extension", "[audio_file]") {
  const auto result = pocket::parse_audio_file(minimal_wav_bytes(), "song.flac");

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::UnsupportedFormat);
}

TEST_CASE("parse_audio_file rejects a path with no extension", "[audio_file]") {
  const auto result = pocket::parse_audio_file(minimal_wav_bytes(), "song");

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::UnsupportedFormat);
}
