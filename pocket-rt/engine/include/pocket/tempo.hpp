#pragma once

#include <optional>
#include <vector>

#include "pocket/audio_buffer.hpp"

namespace pocket {

// Estimates the dominant tempo of `buffer`, in beats per minute, from the
// audio itself: a log-compressed onset envelope (5 ms hops) is
// autocorrelated across lags covering 60-200 BPM, each lag weighted by a
// prior favoring tempos near 120 BPM, and the peak is interpolated between
// hops for sub-BPM precision. See tempo.cpp for the constants.
//
// This is one global tempo for the whole buffer. For where the beats
// actually fall -- including a human player drifting around that tempo --
// use track_beats.
//
// Remaining failure modes, inherent to the technique:
//   - octave errors: the prior makes double/half-tempo mistakes rarer, but
//     a signal whose eighth notes are much stronger than its quarter notes
//     can still lock onto the faster pulse (or a sparse one onto the slower).
//   - no strong answer on material with no steady rhythmic pulse (ambient
//     pads, rubato solo playing, sparse arrangements).
//
// Returns nullopt if `buffer` is too short to analyze (under ~2 seconds) or
// its onset envelope shows no periodicity within the search range at all
// (e.g. silence).
[[nodiscard]] std::optional<double> detect_tempo_bpm(const AudioBuffer& buffer);

struct BeatGrid {
  double bpm;                        // 60 / median inter-beat interval
  std::vector<double> beat_seconds;  // every beat, in source time, ascending
};

// Finds the time of every beat in `buffer`, so a click can follow the song
// rather than a fixed grid from t = 0. Uses the same onset envelope and
// tempo estimate as detect_tempo_bpm, then the Ellis 2007 dynamic-programming
// beat tracker (as in librosa): picks the beat sequence that best lands on
// strong onsets while keeping inter-beat intervals close to the estimated
// period. Small tempo drift is followed; beats in leading/trailing silence
// are dropped. Beat times are accurate to a few ms on clean attacks.
//
// Shares detect_tempo_bpm's failure modes: an octave error in the tempo
// estimate yields beats at double or half the felt rate, and material with
// no clear pulse yields a grid that's steady but not musically meaningful.
// It also can't tell which beat is "one" -- there's no downbeat detection.
// Large sudden tempo changes (more than ~25% between sections) aren't
// followed.
//
// Returns nullopt in the same cases as detect_tempo_bpm, or if fewer than
// two beats remain.
[[nodiscard]] std::optional<BeatGrid> track_beats(const AudioBuffer& buffer);

// Converts a detected source tempo and a desired practice tempo into the
// speed multiplier wsola_stretch/resample_speed expect. The arithmetic is
// trivial (target / source), but it has a name so callers don't inline the
// division and get the direction backwards.
//
// Precondition: source_bpm > 0.
[[nodiscard]] double speed_for_target_bpm(double source_bpm, double target_bpm);

}  // namespace pocket
