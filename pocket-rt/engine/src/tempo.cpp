#include "pocket/tempo.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace pocket {

namespace {

// 10 ms hops: short enough that a single note/drum attack (typically a few
// ms) shows up as a sharp rise in one or two hops rather than being smeared
// across several, long enough that a multi-minute track still reduces to a
// few thousand envelope samples instead of one per audio sample.
constexpr double kHopSeconds = 0.01;

// Tempo search range: covers a slow ballad up through a fast punk/metal
// backbeat. Lags outside this range are never scored, so a strong but
// musically irrelevant periodicity elsewhere (e.g. a 16th-note hi-hat) can't
// be mistaken for the beat -- though a periodicity *inside* this range that
// isn't the beat (the classic octave-error case) still can be.
constexpr double kMinBpm = 60.0;
constexpr double kMaxBpm = 200.0;

std::size_t hop_frame_count(std::uint32_t sample_rate) {
  return std::max<std::size_t>(1, static_cast<std::size_t>(kHopSeconds *
                                                             static_cast<double>(sample_rate)));
}

// Short-time RMS energy per hop, then half-wave rectified frame-to-frame
// difference -- a standard onset-strength function. Rises in energy
// (attacks) score positively; sustained loudness or decay contributes
// nothing, so the autocorrelation below responds to *when notes start*
// rather than to "the track is loud right now," which raw energy would not
// distinguish.
std::vector<double> onset_envelope(std::span<const float> samples, std::size_t channels,
                                    std::size_t frame_count, std::size_t hop_frames) {
  const std::size_t num_hops = frame_count / hop_frames;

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
    energy[h] = std::sqrt(sum_sq / static_cast<double>(hop_frames * channels));
  }

  std::vector<double> onset(num_hops, 0.0);
  for (std::size_t h = 1; h < num_hops; ++h) {
    onset[h] = std::max(0.0, energy[h] - energy[h - 1]);
  }
  return onset;
}

}  // namespace

std::optional<double> detect_tempo_bpm(const AudioBuffer& buffer) {
  const auto channels = static_cast<std::size_t>(buffer.channel_count());
  const auto frame_count = buffer.frame_count();
  const auto sample_rate = buffer.sample_rate();
  if (channels == 0 || frame_count == 0 || sample_rate == 0) {
    return std::nullopt;
  }

  const std::size_t hop_frames = hop_frame_count(sample_rate);
  const double hop_seconds = static_cast<double>(hop_frames) / static_cast<double>(sample_rate);
  const auto envelope = onset_envelope(buffer.samples(), channels, frame_count, hop_frames);

  const auto min_lag =
      std::max<std::size_t>(1, static_cast<std::size_t>(60.0 / kMaxBpm / hop_seconds));
  const auto max_lag = static_cast<std::size_t>(60.0 / kMinBpm / hop_seconds);

  // Need at least two full periods at the slowest tempo searched to get a
  // meaningful score at the largest lag -- short of that, "too short to
  // analyze" is a real limit, not just caution.
  if (envelope.size() < 2 * max_lag) {
    return std::nullopt;
  }

  // Autocorrelation, averaged rather than summed: the number of overlapping
  // pairs shrinks as lag grows, so a plain sum would favor small lags for
  // having more terms rather than for being a better period.
  std::size_t best_lag = min_lag;
  double best_score = -1.0;
  for (std::size_t lag = min_lag; lag <= max_lag; ++lag) {
    const std::size_t n = envelope.size() - lag;
    double sum = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
      sum += envelope[i] * envelope[i + lag];
    }
    const double score = sum / static_cast<double>(n);
    if (score > best_score) {
      best_score = score;
      best_lag = lag;
    }
  }

  // Onset values are never negative, so autocorrelation scores are never
  // negative either; a best score of zero means nothing in range
  // correlated with anything -- silence or a click track with no attacks.
  if (best_score <= 0.0) {
    return std::nullopt;
  }

  const double period_seconds = static_cast<double>(best_lag) * hop_seconds;
  return 60.0 / period_seconds;
}

double speed_for_target_bpm(double source_bpm, double target_bpm) {
  assert(source_bpm > 0.0);
  return target_bpm / source_bpm;
}

}  // namespace pocket
