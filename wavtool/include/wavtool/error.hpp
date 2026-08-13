#pragma once

namespace wavtool {

// The real ways a WAV parse fails, not a generic "something went wrong". Each
// value maps to one message in to_string() and one path through the parser.
enum class ParseError {
  IoError,            // file missing, unreadable, or a read/seek failed
  NotRiff,            // first 4 bytes aren't "RIFF"
  NotWave,            // RIFF container isn't format "WAVE"
  MissingFmtChunk,    // walked the whole file, no "fmt " chunk
  MissingDataChunk,   // walked the whole file, no "data" chunk
  UnsupportedFormat,  // fmt chunk present but not 16-bit PCM
  TruncatedFile,      // a chunk claims a size the file doesn't have
};

[[nodiscard]] const char* to_string(ParseError error) noexcept;

}  // namespace wavtool
