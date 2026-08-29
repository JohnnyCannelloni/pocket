#pragma once

#include <cstddef>

#include "pocket/audio_buffer.hpp"

namespace pocket {

// Extracts frames [start_frame, end_frame) as a new buffer, same
// sample_rate/channel_count as buffer.
//
// Precondition: start_frame <= end_frame <= buffer.frame_count(). Out-of-range
// arguments are a caller bug (e.g. a UI selection computed from stale frame
// counts), not something a Result should surface at runtime -- same reasoning
// as AudioBuffer's own frame-alignment assert.
[[nodiscard]] AudioBuffer trim(const AudioBuffer& buffer, std::size_t start_frame,
                                std::size_t end_frame);

// Joins two buffers end to end: a's frames followed by b's.
//
// Precondition: a.sample_rate() == b.sample_rate() && a.channel_count() ==
// b.channel_count(). Concatenating incompatible buffers is a caller bug, not
// a runtime condition -- same reasoning as trim's range assert.
[[nodiscard]] AudioBuffer concat(const AudioBuffer& a, const AudioBuffer& b);

}  // namespace pocket
