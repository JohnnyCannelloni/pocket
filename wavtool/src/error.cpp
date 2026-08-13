#include "wavtool/error.hpp"

namespace wavtool {

const char* to_string(ParseError error) noexcept {
  switch (error) {
    case ParseError::IoError:
      return "could not read file";
    case ParseError::NotRiff:
      return "not a RIFF file";
    case ParseError::NotWave:
      return "RIFF file is not WAVE format";
    case ParseError::MissingFmtChunk:
      return "missing 'fmt ' chunk";
    case ParseError::MissingDataChunk:
      return "missing 'data' chunk";
    case ParseError::UnsupportedFormat:
      return "unsupported format (only 16-bit PCM is supported)";
    case ParseError::TruncatedFile:
      return "file is truncated";
  }
  // No default case: -Wswitch keeps this exhaustive as ParseError grows, and
  // -Werror turns a missed case into a build failure instead of a silent gap.
  return "unknown error";
}

}  // namespace wavtool
