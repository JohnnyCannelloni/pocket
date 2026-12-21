#pragma once

#include <cstddef>
#include <filesystem>
#include <vector>

#include "pocket/result.hpp"

namespace pocket {

[[nodiscard]] Result<std::vector<std::byte>> read_file(const std::filesystem::path& path);

}  // namespace pocket
