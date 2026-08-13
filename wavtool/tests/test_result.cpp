#include <catch2/catch_test_macros.hpp>

#include <string>

#include "wavtool/error.hpp"
#include "wavtool/result.hpp"

using wavtool::ParseError;
using wavtool::Result;

TEST_CASE("Result holds a value on success", "[result]") {
  Result<int> r(42);

  REQUIRE(r.ok());
  REQUIRE(static_cast<bool>(r));
  REQUIRE(r.value() == 42);
}

TEST_CASE("Result holds an error on failure", "[result]") {
  Result<int> r(ParseError::NotRiff);

  REQUIRE_FALSE(r.ok());
  REQUIRE_FALSE(static_cast<bool>(r));
  REQUIRE(r.error() == ParseError::NotRiff);
}

TEST_CASE("Result works with a non-trivial value type", "[result]") {
  Result<std::string> r(std::string("wavtool"));

  REQUIRE(r.ok());
  REQUIRE(r.value() == "wavtool");
}

TEST_CASE("to_string covers every ParseError with a distinct message", "[error]") {
  // One case per enumerator, so this fails loudly if a new ParseError value
  // is added to the enum but not to the switch in to_string().
  CHECK(std::string(wavtool::to_string(ParseError::IoError)) == "could not read file");
  CHECK(std::string(wavtool::to_string(ParseError::NotRiff)) == "not a RIFF file");
  CHECK(std::string(wavtool::to_string(ParseError::NotWave)) ==
        "RIFF file is not WAVE format");
  CHECK(std::string(wavtool::to_string(ParseError::MissingFmtChunk)) ==
        "missing 'fmt ' chunk");
  CHECK(std::string(wavtool::to_string(ParseError::MissingDataChunk)) ==
        "missing 'data' chunk");
  CHECK(std::string(wavtool::to_string(ParseError::UnsupportedFormat)) ==
        "unsupported format (only 16-bit PCM is supported)");
  CHECK(std::string(wavtool::to_string(ParseError::TruncatedFile)) == "file is truncated");
}
