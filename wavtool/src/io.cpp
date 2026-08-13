#include "wavtool/io.hpp"

#include <fstream>

namespace wavtool {

Result<std::vector<std::byte>> read_file(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file) {
    return ParseError::IoError;
  }

  const std::streamoff size = file.tellg();
  if (size < 0) {
    return ParseError::IoError;
  }
  file.seekg(0);

  std::vector<std::byte> bytes(static_cast<std::size_t>(size));
  if (!bytes.empty()) {
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
    if (!file) {
      return ParseError::IoError;
    }
  }
  return bytes;
}

Result<std::monostate> write_file(const std::filesystem::path& path,
                                   std::span<const std::byte> bytes) {
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  if (!file) {
    return ParseError::IoError;
  }
  if (!bytes.empty()) {
    file.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
    if (!file) {
      return ParseError::IoError;
    }
  }
  return std::monostate{};
}

}  // namespace wavtool
