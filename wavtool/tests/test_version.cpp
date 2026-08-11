#include <catch2/catch_test_macros.hpp>

#include <string_view>

#include "wavtool/version.hpp"

// This test is deliberately trivial. It is not testing version(); it is testing
// that the build works -- that wavlib compiles, that the test binary links it,
// that the public header is on the include path, and that ctest finds the case.
TEST_CASE("version string identifies the tool", "[version]") {
  const std::string_view v = wavtool::version();

  REQUIRE_FALSE(v.empty());
  REQUIRE(v.starts_with("wavtool"));  // starts_with is C++20; also proves the
                                      // language standard is actually applied
}
