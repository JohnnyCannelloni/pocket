#pragma once

#include "pocket/audio_buffer.hpp"

namespace pocket {

// Changes playback speed via linear-interpolation resampling, at the same
// sample rate. speed > 1.0 plays faster and higher-pitched; speed < 1.0
// plays slower and lower-pitched.
//
// Naive baseline for WSOLA, which removes the pitch shift but reuses this
// same interpolation.
//
// Precondition: speed > 0.
[[nodiscard]] AudioBuffer resample_speed(const AudioBuffer& buffer, double speed);

}  // namespace pocket
