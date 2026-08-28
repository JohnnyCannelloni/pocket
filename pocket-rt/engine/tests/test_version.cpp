#include <catch2/catch_test_macros.hpp>

#include <string_view>

#include "pocket/version.hpp"

TEST_CASE("version string identifies the tool", "[version]") {
  const std::string_view v = pocket::version();

  REQUIRE_FALSE(v.empty());
  REQUIRE(v.starts_with("pocket-rt"));
}
