#pragma once

#include "pocket/audio_buffer.hpp"

namespace pocket {

// Changes playback speed by linear-interpolation resampling: reading
// through buffer at `speed` input frames per output frame, at the same
// sample rate. speed > 1.0 plays faster (and higher-pitched); speed < 1.0
// plays slower (and lower-pitched).
//
// This is the naive baseline WSOLA improves on: WSOLA changes tempo
// *without* the pitch shift this introduces, but still needs this same
// interpolation machinery internally, so it's not wasted work.
//
// Precondition: speed > 0.
[[nodiscard]] AudioBuffer resample_speed(const AudioBuffer& buffer, double speed);

}  // namespace pocket
