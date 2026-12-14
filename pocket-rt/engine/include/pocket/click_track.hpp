#pragma once

#include <span>

#include "pocket/audio_buffer.hpp"

namespace pocket {

// Synthesizes a metronome click and mixes it into buffer at every beat.
// Output is clamped to [-1, 1] -- a loud passage plus a click peak can
// otherwise exceed that range.
//
// Pure, whole-buffer transform: runs once up front, not per audio
// callback, so there's no real-time concern here.
[[nodiscard]] AudioBuffer add_click_track(const AudioBuffer& buffer, double bpm);

// Same click, mixed in at each of `beat_seconds` (source time, e.g. from
// track_beats) instead of on a fixed grid from t = 0, so it can follow a
// song whose beats don't start at zero or whose tempo drifts. Each time is
// rounded to the nearest frame; times that are negative or at/past the end
// of the buffer are skipped.
[[nodiscard]] AudioBuffer add_click_track(const AudioBuffer& buffer,
                                          std::span<const double> beat_seconds);

}  // namespace pocket
