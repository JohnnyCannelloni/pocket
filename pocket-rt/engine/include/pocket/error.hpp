#pragma once

namespace pocket {

// The real ways parsing an audio file fails, not a generic "something went
// wrong". Each value maps to one message in to_string() and one path through
// a parser -- NotRiff/NotWave/MissingFmtChunk/MissingDataChunk are WAV
// container specifics, while UnsupportedFormat and TruncatedFile are shared
// across formats (WAV, MP3, and an unrecognized file extension in
// parse_audio_file all report UnsupportedFormat).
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
