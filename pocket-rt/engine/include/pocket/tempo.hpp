#pragma once

#include <optional>
#include <vector>

#include "pocket/audio_buffer.hpp"

namespace pocket {

struct BeatGrid {
  double bpm;                        // 60 / median inter-beat interval
  std::vector<double> beat_seconds;  // every beat, in source time, ascending
};

// Finds the time of every beat in `buffer`, so the click can follow the song
// rather than a fixed grid from t = 0. It estimates one overall tempo
// (60-200 BPM), then picks the beats that best land on strong onsets while
// staying close to that tempo (Ellis 2007, as in librosa). Small drift is
// followed, and beats are accurate to a few ms on clean attacks.
//
// Limits:
//   - It can lock onto double or half the felt tempo.
//   - Music with no steady pulse gives a steady but meaningless grid.
//   - Sudden tempo changes of more than ~25% aren't followed.
//   - It doesn't know which beat is "one".
//
// Returns nullopt if the buffer is too short (under ~2 seconds) or has no
// periodic onsets at all (e.g. silence).
[[nodiscard]] std::optional<BeatGrid> track_beats(const AudioBuffer& buffer);

}  // namespace pocket
