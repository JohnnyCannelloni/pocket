#pragma once

#include <cstddef>

#include "wavtool/audio_buffer.hpp"

namespace wavtool {

// Multiplies every sample by factor, saturating at int16_t's range instead
// of wrapping on overflow (factor > 1 clipping is expected, not a bug).
[[nodiscard]] AudioBuffer apply_gain(const AudioBuffer& buffer, double factor);

// Downmixes to a single channel by averaging all channels per frame,
// rounding to the nearest integer.
[[nodiscard]] AudioBuffer to_mono(const AudioBuffer& buffer);

// Extracts frames [start_frame, end_frame).
// Precondition: start_frame <= end_frame <= buffer.frame_count(). Validate
// user-supplied ranges at the CLI layer before calling this -- by the time
// we're here, an out-of-range index is a programmer error, not a bad file.
[[nodiscard]] AudioBuffer trim(const AudioBuffer& buffer, std::size_t start_frame,
                                std::size_t end_frame);

}  // namespace wavtool
