#pragma once

#include "pocket/audio_buffer.hpp"

namespace pocket {

// Changes playback speed like resample_speed, but preserves pitch: output is
// built by overlap-adding short, Hann-windowed segments of the input, with
// each segment's placement nudged (within a small search window) to the
// offset that best cross-correlates with the tail of the segment before it.
// That alignment is what avoids the phase discontinuities -- audible clicks
// and buzzing -- that plain fixed-hop overlap-add would leave at the splice
// points; matching on waveform similarity is the "WS" in WSOLA.
//
// speed > 1.0 plays faster, speed < 1.0 plays slower. Sample rate and pitch
// are unchanged either way -- unlike resample_speed, which drags pitch along
// with tempo.
//
// Precondition: speed > 0.
[[nodiscard]] AudioBuffer wsola_stretch(const AudioBuffer& buffer, double speed);

}  // namespace pocket
