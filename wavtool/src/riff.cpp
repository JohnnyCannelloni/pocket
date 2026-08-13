#include "wavtool/riff.hpp"

#include "byte_read.hpp"

namespace wavtool {

namespace {

constexpr std::size_t kRiffHeaderSize = 12;  // "RIFF" + u32 size + "WAVE"
constexpr std::size_t kChunkHeaderSize = 8;  // 4-byte id + u32 size

bool id_equals(std::span<const std::byte> bytes, std::size_t offset, const char* id) {
  for (std::size_t i = 0; i < 4; ++i) {
    if (std::to_integer<char>(bytes[offset + i]) != id[i]) {
      return false;
    }
  }
  return true;
}

}  // namespace

Result<WavChunks> find_chunks(std::span<const std::byte> bytes) {
  if (bytes.size() < kRiffHeaderSize) {
    return ParseError::TruncatedFile;
  }
  if (!id_equals(bytes, 0, "RIFF")) {
    return ParseError::NotRiff;
  }
  if (!id_equals(bytes, 8, "WAVE")) {
    return ParseError::NotWave;
  }

  WavChunks result{};
  bool has_fmt = false;
  bool has_data = false;

  std::size_t offset = kRiffHeaderSize;
  while (offset + kChunkHeaderSize <= bytes.size()) {
    const bool is_fmt = id_equals(bytes, offset, "fmt ");
    const bool is_data = id_equals(bytes, offset, "data");
    const std::uint32_t chunk_size = detail::read_u32le(bytes, offset + 4);
    const std::size_t payload_offset = offset + kChunkHeaderSize;

    if (chunk_size > bytes.size() - payload_offset) {
      return ParseError::TruncatedFile;
    }

    const auto payload = bytes.subspan(payload_offset, chunk_size);
    if (is_fmt) {
      result.fmt = payload;
      has_fmt = true;
    } else if (is_data) {
      result.data = payload;
      has_data = true;
    }

    // Chunks are word-aligned: an odd-sized payload is followed by one pad
    // byte that isn't counted in chunk_size.
    offset = payload_offset + chunk_size + (chunk_size % 2);
  }

  if (!has_fmt) {
    return ParseError::MissingFmtChunk;
  }
  if (!has_data) {
    return ParseError::MissingDataChunk;
  }
  return result;
}

}  // namespace wavtool
