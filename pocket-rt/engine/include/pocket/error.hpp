#pragma once

namespace pocket {

// Why loading an audio file failed. to_string() gives the message to show.
enum class ParseError {
  IoError,            // file missing, unreadable, or a read/seek failed
  NotRiff,            // first 4 bytes aren't "RIFF"
  NotWave,            // RIFF container isn't format "WAVE"
  MissingFmtChunk,    // walked the whole file, no "fmt " chunk
  MissingDataChunk,   // walked the whole file, no "data" chunk
  UnsupportedFormat,  // codec/bit depth we don't decode, or an unrecognized file extension
  TruncatedFile,      // a chunk claims a size the file doesn't have
};

[[nodiscard]] const char* to_string(ParseError error) noexcept;

}  // namespace pocket
