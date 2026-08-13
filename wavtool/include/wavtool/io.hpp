#pragma once

#include <cstddef>
#include <filesystem>
#include <span>
#include <variant>
#include <vector>

#include "wavtool/result.hpp"

namespace wavtool {

[[nodiscard]] Result<std::vector<std::byte>> read_file(const std::filesystem::path& path);

// std::monostate stands in for "no value, just success" -- Result<T> needs a
// T, and void isn't usable as one, but monostate (from <variant>) is exactly
// the empty placeholder type built for this.
[[nodiscard]] Result<std::monostate> write_file(const std::filesystem::path& path,
                                                 std::span<const std::byte> bytes);

}  // namespace wavtool
