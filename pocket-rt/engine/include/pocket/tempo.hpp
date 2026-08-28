#pragma once

#include <optional>

#include "pocket/audio_buffer.hpp"

namespace pocket {

// Estimates the dominant tempo of `buffer`, in beats per minute, from the
// audio itself: a short-time energy envelope is autocorrelated across lags
// covering a plausible tempo range, and the strongest lag is reported back
// as a BPM. See tempo.cpp for the concrete hop size and search range.
//
// This is period estimation only, not beat tracking: it answers "how often
// does the pulse repeat" but not "where does beat one fall." A practice tool
// computing a speed multiplier for wsola_stretch only needs the former.
//
// Autocorrelation-based tempo detection has two well-known failure modes,
// inherent to the technique rather than specific to this implementation:
//   - octave errors: locking onto half or double the tempo a listener would
//     tap along to, when that's the stronger periodicity in the signal
//     (e.g. finding the eighth-note hi-hat instead of the quarter-note beat).
//   - no strong answer on material with no steady rhythmic pulse (ambient
//     pads, rubato solo playing, sparse arrangements) -- there's no
//     dominant periodicity in the search range for it to find.
//
// Returns nullopt if `buffer` is too short to analyze (under ~2 seconds) or
// its energy envelope shows no periodicity within the search range at all
// (e.g. silence).
[[nodiscard]] std::optional<double> detect_tempo_bpm(const AudioBuffer& buffer);

// Converts a detected source tempo and a desired practice tempo into the
// speed multiplier wsola_stretch/resample_speed expect. The arithmetic is
// trivial (target / source), but it has a name so callers don't inline the
// division and get the direction backwards.
//
// Precondition: source_bpm > 0.
[[nodiscard]] double speed_for_target_bpm(double source_bpm, double target_bpm);

}  // namespace pocket
