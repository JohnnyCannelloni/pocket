#include "pocket/tempo.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <span>
#include <vector>

namespace pocket {

namespace {

// 5 ms hops: short enough that a single note/drum attack (typically a few
// ms) shows up as a sharp rise in one or two hops rather than being smeared
// across several, and that a beat placed on a hop boundary is within a few
// ms of the real attack. A multi-minute track still reduces to a few tens of
// thousands of envelope samples.
constexpr double kHopSeconds = 0.005;

// Log compression gain for per-hop RMS before differencing. Rises are then
// measured as loudness ratios rather than absolute amplitude, so a quiet
// attack in a dense mix counts for nearly as much as a loud one. The gain
// sets the floor: below an RMS of about 1/kLogGain (-40 dBFS) the curve is
// linear and near zero, so background noise doesn't register as onsets.
constexpr double kLogGain = 100.0;

// Tempo search range: covers a slow ballad up through a fast punk/metal
// backbeat. Lags outside this range are never scored, so a strong but
// musically irrelevant periodicity elsewhere (e.g. a 16th-note hi-hat) can't
// be mistaken for the beat.
constexpr double kMinBpm = 60.0;
constexpr double kMaxBpm = 200.0;

// Log-Gaussian prior on tempo: lags are weighted by how plausible their BPM
// is as a tapped-along beat. Centered at 120 BPM, one octave wide, as in
// Ellis 2007 / librosa. Between two equally strong periodicities an octave
// apart (quarter vs. eighth notes), it tips the choice toward the one nearer
// 120 instead of letting a near-tie fall either way.
constexpr double kPriorBpm = 120.0;
constexpr double kPriorOctaves = 1.0;

// How strongly the beat tracker resists deviating from the estimated
// period, in units of normalized onset strength per squared log-ratio.
// Ellis 2007's value: at 100, a 10% tempo deviation costs ~0.9, i.e. less
// than one typical onset -- so the tracker follows a drifting drummer
// but won't jump onto an off-beat to catch a single loud hit.
constexpr double kTightness = 100.0;

// The onset envelope's rise lands in the hop containing the bulk of the
// attack's first few ms, which is on average half a hop after the attack's
// true start. Measured against synthetic click trains (see test_tempo.cpp):
// reporting hop index + 0.5 centers the timing error on zero.
constexpr double kBeatOffsetHops = 0.5;

struct OnsetEnvelope {
  std::vector<double> onset;
  double hop_seconds = 0.0;
};

// Log-compressed short-time RMS energy per hop, then half-wave rectified
// frame-to-frame difference -- a standard onset-strength function. Rises in
// energy (attacks) score positively; sustained loudness or decay contributes
// nothing, so the analysis below responds to *when notes start* rather than
// to "the track is loud right now."
//
// Returns nullopt only for a degenerate buffer (no frames or no sample rate).
std::optional<OnsetEnvelope> onset_envelope(const AudioBuffer& buffer) {
  const auto channels = static_cast<std::size_t>(buffer.channel_count());
  const auto frame_count = buffer.frame_count();
  const auto sample_rate = buffer.sample_rate();
  if (channels == 0 || frame_count == 0 || sample_rate == 0) {
    return std::nullopt;
  }

  const std::size_t hop_frames = std::max<std::size_t>(
      1, static_cast<std::size_t>(kHopSeconds * static_cast<double>(sample_rate)));
  const std::size_t num_hops = frame_count / hop_frames;
  const auto samples = buffer.samples();

  std::vector<double> energy(num_hops);
  for (std::size_t h = 0; h < num_hops; ++h) {
    double sum_sq = 0.0;
    const std::size_t start = h * hop_frames;
    for (std::size_t i = 0; i < hop_frames; ++i) {
      for (std::size_t ch = 0; ch < channels; ++ch) {
        const double s = samples[(start + i) * channels + ch];
        sum_sq += s * s;
      }
    }
    const double rms = std::sqrt(sum_sq / static_cast<double>(hop_frames * channels));
    energy[h] = std::log1p(kLogGain * rms);
  }

  OnsetEnvelope envelope;
  envelope.hop_seconds = static_cast<double>(hop_frames) / static_cast<double>(sample_rate);
  envelope.onset.assign(num_hops, 0.0);
  for (std::size_t h = 1; h < num_hops; ++h) {
    envelope.onset[h] = std::max(0.0, energy[h] - energy[h - 1]);
  }
  return envelope;
}

// Beat period in hops (fractional), from the autocorrelation of the onset
// envelope weighted by the tempo prior. Returns nullopt if the envelope is
// too short to score the slowest tempo, or shows no periodicity at all.
std::optional<double> estimate_period_hops(std::span<const double> onset, double hop_seconds) {
  const auto min_lag =
      std::max<std::size_t>(1, static_cast<std::size_t>(60.0 / kMaxBpm / hop_seconds));
  const auto max_lag = static_cast<std::size_t>(60.0 / kMinBpm / hop_seconds);

  // Need at least two full periods at the slowest tempo searched to get a
  // meaningful score at the largest lag -- short of that, "too short to
  // analyze" is a real limit, not just caution.
  if (onset.size() < 2 * max_lag) {
    return std::nullopt;
  }

  // Autocorrelation, averaged rather than summed: the number of overlapping
  // pairs shrinks as lag grows, so a plain sum would favor small lags for
  // having more terms rather than for being a better period.
  std::vector<double> scores(max_lag + 1, 0.0);
  std::size_t best_lag = min_lag;
  for (std::size_t lag = min_lag; lag <= max_lag; ++lag) {
    const std::size_t n = onset.size() - lag;
    double sum = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
      sum += onset[i] * onset[i + lag];
    }
    const double bpm = 60.0 / (static_cast<double>(lag) * hop_seconds);
    const double octaves = std::log2(bpm / kPriorBpm) / kPriorOctaves;
    scores[lag] = sum / static_cast<double>(n) * std::exp(-0.5 * octaves * octaves);
    if (scores[lag] > scores[best_lag]) {
      best_lag = lag;
    }
  }

  // Onset values are never negative, so scores are never negative either; a
  // best score of zero means nothing in range correlated with anything --
  // silence, or a signal with no attacks.
  if (scores[best_lag] <= 0.0) {
    return std::nullopt;
  }

  // Parabolic interpolation through the peak and its neighbors: a true
  // period rarely falls on a whole number of hops, and at 5 ms hops the
  // integer lags near 120 BPM are ~1.2 BPM apart.
  auto period = static_cast<double>(best_lag);
  if (best_lag > min_lag && best_lag < max_lag) {
    const double left = scores[best_lag - 1];
    const double mid = scores[best_lag];
    const double right = scores[best_lag + 1];
    const double curvature = left - 2.0 * mid + right;
    if (curvature < 0.0) {
      period += 0.5 * (left - right) / curvature;
    }
  }
  return period;
}

// Ellis 2007 dynamic-programming beat tracker. Each hop's cumulative score
// is its own (normalized) onset strength plus the best score reachable from
// a previous beat 0.5..2 periods back, penalized by how far that spacing is
// from the period on a log scale. Backtracking from the best score in the
// final period gives the beat sequence that best trades off "land on
// onsets" against "keep a steady tempo." O(N * period).
std::vector<std::size_t> dp_beat_hops(std::span<const double> onset, double period) {
  constexpr std::size_t kNone = std::numeric_limits<std::size_t>::max();

  const auto min_gap = std::max<std::size_t>(1, static_cast<std::size_t>(std::round(period / 2)));
  const auto max_gap = static_cast<std::size_t>(std::round(period * 2));

  std::vector<double> score(onset.size());
  std::vector<std::size_t> backlink(onset.size(), kNone);
  for (std::size_t t = 0; t < onset.size(); ++t) {
    // Starting a new chain here (no predecessor) is worth 0. Until the
    // first beat has a well-spaced predecessor, every link scores below
    // that -- so the first beat isn't dragged into a penalized link to
    // whatever came before it. Later on, cumulative scores are positive
    // and a chain is never broken this way.
    double best = 0.0;
    if (t >= min_gap) {
      const std::size_t first = t > max_gap ? t - max_gap : 0;
      for (std::size_t tau = first; tau <= t - min_gap; ++tau) {
        const double log_ratio = std::log(static_cast<double>(t - tau) / period);
        const double candidate = score[tau] - kTightness * log_ratio * log_ratio;
        if (candidate > best) {
          best = candidate;
          backlink[t] = tau;
        }
      }
    }
    score[t] = onset[t] + best;
  }

  const auto last_period = static_cast<std::size_t>(std::round(period));
  const std::size_t search_from = onset.size() > last_period ? onset.size() - last_period : 0;
  std::size_t t = static_cast<std::size_t>(
      std::max_element(score.begin() + static_cast<std::ptrdiff_t>(search_from), score.end()) -
      score.begin());

  std::vector<std::size_t> beats;
  for (; t != kNone; t = backlink[t]) {
    beats.push_back(t);
  }
  std::reverse(beats.begin(), beats.end());
  return beats;
}

}  // namespace

std::optional<double> detect_tempo_bpm(const AudioBuffer& buffer) {
  const auto envelope = onset_envelope(buffer);
  if (!envelope) {
    return std::nullopt;
  }
  const auto period = estimate_period_hops(envelope->onset, envelope->hop_seconds);
  if (!period) {
    return std::nullopt;
  }
  return 60.0 / (*period * envelope->hop_seconds);
}

std::optional<BeatGrid> track_beats(const AudioBuffer& buffer) {
  auto envelope = onset_envelope(buffer);
  if (!envelope) {
    return std::nullopt;
  }
  const auto period = estimate_period_hops(envelope->onset, envelope->hop_seconds);
  if (!period) {
    return std::nullopt;
  }

  // Normalizing by the standard deviation puts onset strength on a scale
  // independent of the track's loudness, which kTightness is tuned against.
  // Non-zero here: estimate_period_hops found a non-zero onset somewhere.
  auto& onset = envelope->onset;
  const double n = static_cast<double>(onset.size());
  const double mean = std::accumulate(onset.begin(), onset.end(), 0.0) / n;
  double variance = 0.0;
  for (const double v : onset) {
    variance += (v - mean) * (v - mean);
  }
  const double stddev = std::sqrt(variance / n);
  for (double& v : onset) {
    v /= stddev;
  }

  const auto beat_hops = dp_beat_hops(onset, *period);

  // The DP chain always runs on to the end of the buffer, spacing beats
  // through any trailing silence at the period, and can start on a faint
  // blip before the music proper. Only keep the stretch between the first
  // and last onset that stands out from the envelope's overall level (half
  // its RMS, as in librosa).
  double sum_sq = 0.0;
  for (const double v : onset) {
    sum_sq += v * v;
  }
  const double threshold = 0.5 * std::sqrt(sum_sq / n);
  // Both loops stop: the envelope's peak is at least its RMS, which is above
  // the threshold.
  std::size_t first_onset = 0;
  while (onset[first_onset] < threshold) {
    ++first_onset;
  }
  std::size_t last_onset = onset.size() - 1;
  while (onset[last_onset] < threshold) {
    --last_onset;
  }

  BeatGrid grid;
  for (const std::size_t hop : beat_hops) {
    if (hop >= first_onset && hop <= last_onset) {
      grid.beat_seconds.push_back((static_cast<double>(hop) + kBeatOffsetHops) *
                                  envelope->hop_seconds);
    }
  }
  if (grid.beat_seconds.size() < 2) {
    return std::nullopt;
  }

  std::vector<double> intervals;
  for (std::size_t i = 1; i < grid.beat_seconds.size(); ++i) {
    intervals.push_back(grid.beat_seconds[i] - grid.beat_seconds[i - 1]);
  }
  const auto middle = intervals.begin() + static_cast<std::ptrdiff_t>(intervals.size() / 2);
  std::nth_element(intervals.begin(), middle, intervals.end());
  grid.bpm = 60.0 / *middle;
  return grid;
}

double speed_for_target_bpm(double source_bpm, double target_bpm) {
  assert(source_bpm > 0.0);
  return target_bpm / source_bpm;
}

}  // namespace pocket
