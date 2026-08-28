#pragma once

#include "pocket/audio_buffer.hpp"

namespace pocket {

// Synthesizes a metronome click and mixes it into buffer at every beat.
// Output is clamped to [-1, 1] -- a loud passage plus a click peak can
// otherwise exceed that range.
//
// Pure, whole-buffer transform: runs once up front, not per audio
// callback, so there's no real-time concern here.
[[nodiscard]] AudioBuffer add_click_track(const AudioBuffer& buffer, double bpm);

}  // namespace pocket
