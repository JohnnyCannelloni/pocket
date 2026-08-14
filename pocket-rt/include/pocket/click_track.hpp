#pragma once

#include "pocket/audio_buffer.hpp"

namespace pocket {

// Synthesizes a short metronome click (no file dependency -- generated, not
// loaded) and mixes it additively into buffer at every beat for the given
// tempo. Every mixed sample is clamped to [-1, 1]: a loud passage plus a
// click peak can otherwise exceed that range, which is out of spec for the
// audio device and any DSP downstream of it (same reasoning as parse_wav's
// normalization).
//
// Pure, whole-buffer transform, same shape as wavtool's apply_gain/to_mono:
// runs once up front, not per audio callback, so there's no real-time
// concern here at all.
[[nodiscard]] AudioBuffer add_click_track(const AudioBuffer& buffer, double bpm);

}  // namespace pocket
