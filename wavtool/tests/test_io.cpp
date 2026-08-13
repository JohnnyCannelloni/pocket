#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <filesystem>
#include <vector>

#include "wavtool/error.hpp"
#include "wavtool/io.hpp"

using wavtool::ParseError;

namespace {

std::filesystem::path temp_path(const char* name) {
  return std::filesystem::temp_directory_path() / name;
}

}  // namespace

TEST_CASE("write_file then read_file round-trips the same bytes", "[io]") {
  const auto path = temp_path("wavtool_io_test.bin");
  const std::vector<std::byte> original{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{255}};

  const auto write_result = wavtool::write_file(path, original);
  REQUIRE(write_result.ok());

  const auto read_result = wavtool::read_file(path);
  REQUIRE(read_result.ok());
  const bool bytes_match = read_result.value() == original;  // avoid stringifying std::byte
  CHECK(bytes_match);

  std::filesystem::remove(path);
}

TEST_CASE("read_file reports IoError for a missing file", "[io]") {
  const auto path = temp_path("wavtool_io_test_does_not_exist.bin");
  std::filesystem::remove(path);  // make sure it really doesn't exist

  const auto result = wavtool::read_file(path);

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::IoError);
}
