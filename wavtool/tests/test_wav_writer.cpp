#include <catch2/catch_test_macros.hpp>

#include <cstddef>

#include "wavtool/audio_buffer.hpp"
#include "wavtool/wav.hpp"
#include "wavtool/wav_writer.hpp"

using wavtool::AudioBuffer;

TEST_CASE("encode_wav produces bytes parse_wav reads back unchanged", "[wav_writer]") {
  const AudioBuffer original(44100, 2, {100, -200, 300, -400, 32767, -32768});

  const auto bytes = wavtool::encode_wav(original);
  const auto result = wavtool::parse_wav(bytes);

  REQUIRE(result.ok());
  const auto& decoded = result.value();
  CHECK(decoded.sample_rate() == original.sample_rate());
  CHECK(decoded.channel_count() == original.channel_count());
  REQUIRE(decoded.samples().size() == original.samples().size());
  for (std::size_t i = 0; i < original.samples().size(); ++i) {
    CHECK(decoded.samples()[i] == original.samples()[i]);
  }
}

TEST_CASE("encode_wav starts with a well-formed RIFF/WAVE header", "[wav_writer]") {
  const AudioBuffer buf(8000, 1, {0, 0});
  const auto bytes = wavtool::encode_wav(buf);

  REQUIRE(bytes.size() >= 12);
  CHECK(std::to_integer<char>(bytes[0]) == 'R');
  CHECK(std::to_integer<char>(bytes[1]) == 'I');
  CHECK(std::to_integer<char>(bytes[2]) == 'F');
  CHECK(std::to_integer<char>(bytes[3]) == 'F');
  CHECK(std::to_integer<char>(bytes[8]) == 'W');
  CHECK(std::to_integer<char>(bytes[9]) == 'A');
  CHECK(std::to_integer<char>(bytes[10]) == 'V');
  CHECK(std::to_integer<char>(bytes[11]) == 'E');
}
