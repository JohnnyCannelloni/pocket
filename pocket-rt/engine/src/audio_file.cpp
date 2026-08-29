#include "pocket/audio_file.hpp"

#include <algorithm>
#include <cctype>
#include <string>

#include "pocket/mp3.hpp"
#include "pocket/wav.hpp"

namespace pocket {

namespace {

std::string lowercase_extension(const std::filesystem::path& path) {
  std::string ext = path.extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(),
                  [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return ext;
}

}  // namespace

Result<AudioBuffer> parse_audio_file(std::span<const std::byte> bytes,
                                      const std::filesystem::path& path) {
  const std::string ext = lowercase_extension(path);
  if (ext == ".wav") {
    return parse_wav(bytes);
  }
  if (ext == ".mp3") {
    return parse_mp3(bytes);
  }
  return ParseError::UnsupportedFormat;
}

}  // namespace pocket
