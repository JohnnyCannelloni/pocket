#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <vector>

#include "pocket/error.hpp"
#include "pocket/io.hpp"

using pocket::ParseError;

namespace {

std::filesystem::path temp_path(const char* name) {
  return std::filesystem::temp_directory_path() / name;
}

}  // namespace

TEST_CASE("read_file returns the file's exact bytes", "[io]") {
  const auto path = temp_path("pocket_io_test.bin");
  const std::vector<std::byte> original{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{255}};

  std::ofstream(path, std::ios::binary)
      .write(reinterpret_cast<const char*>(original.data()),
             static_cast<std::streamsize>(original.size()));

  const auto read_result = pocket::read_file(path);
  REQUIRE(read_result.ok());
  const bool bytes_match = read_result.value() == original;  // avoid stringifying std::byte
  CHECK(bytes_match);

  std::filesystem::remove(path);
}

TEST_CASE("read_file reports IoError for a missing file", "[io]") {
  const auto path = temp_path("pocket_io_test_does_not_exist.bin");
  std::filesystem::remove(path);  // make sure it really doesn't exist

  const auto result = pocket::read_file(path);

  REQUIRE_FALSE(result.ok());
  CHECK(result.error() == ParseError::IoError);
}
