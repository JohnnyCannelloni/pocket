#include "pocket/wsola.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <span>
#include <utility>
#include <vector>

namespace pocket {

namespace {

// 20 ms is long enough to contain a full pitch period down to about 80 Hz (a
// low male voice or bass note has a ~12.5 ms period) while staying short
// enough that a transient inside one window doesn't smear -- the window
// length textbook WSOLA implementations use for speech and music alike.
constexpr double kWindowDurationSeconds = 0.02;

// 50% overlap is the ratio at which a Hann window satisfies COLA (constant
// overlap-add): two copies offset by half their length sum to a flat gain,
// so plain overlap-add needs no extra shaping to sound even.
constexpr double kOverlapRatio = 0.5;

// Splice points are searched within +-half a synthesis hop of the nominal
// analysis position. Wide enough to find a well-aligned splice for most
// musical fundamentals without drifting far enough to noticeably change the
// requested stretch factor.
constexpr double kToleranceRatio = 0.5;

std::vector<float> hann_window(std::size_t n) {
  std::vector<float> window(n);
  if (n == 1) {
    window[0] = 1.0f;
    return window;
  }
  for (std::size_t i = 0; i < n; ++i) {
    const double phase = 2.0 * std::numbers::pi * static_cast<double>(i) /
                          static_cast<double>(n - 1);
    window[i] = static_cast<float>(0.5 * (1.0 - std::cos(phase)));
  }
  return window;
}

// Downmixed to mono purely to drive the alignment search below: correlating
// one averaged signal (rather than an arbitrary single channel) is robust to
// channels differing in level, and applying the same splice offset to every
// channel keeps the stereo image intact.
std::vector<float> downmix(std::span<const float> samples, std::size_t channels,
                            std::size_t frame_count) {
  std::vector<float> mono(frame_count);
  for (std::size_t i = 0; i < frame_count; ++i) {
    float sum = 0.0f;
    for (std::size_t ch = 0; ch < channels; ++ch) {
      sum += samples[i * channels + ch];
    }
    mono[i] = sum / static_cast<float>(channels);
  }
  return mono;
}

// Nearly all of wsola_stretch's time is spent here. Summing into independent
// lanes lets the compiler use SIMD: it can't reorder a single running float
// sum on its own, because that changes the rounding.
float dot_product(std::span<const float> a, std::span<const float> b) {
  constexpr std::size_t kLanes = 16;
  std::array<float, kLanes> lanes{};

  const std::size_t vectorized = a.size() - a.size() % kLanes;
  for (std::size_t i = 0; i < vectorized; i += kLanes) {
    for (std::size_t lane = 0; lane < kLanes; ++lane) {
      lanes[lane] += a[i + lane] * b[i + lane];
    }
  }

  float sum = 0.0f;
  for (const float lane : lanes) {
    sum += lane;
  }
  for (std::size_t i = vectorized; i < a.size(); ++i) {
    sum += a[i] * b[i];
  }
  return sum;
}

// Finds the offset in [lo, hi] whose `length`-frame run most resembles the
// reference run at `reference_start` -- plain dot-product cross-correlation,
// maximized over candidates. Unnormalized: within a tolerance window this
// small (a few ms), energy doesn't swing enough for louder-but-worse-aligned
// candidates to win, so the extra normalization pass isn't worth the cost.
std::size_t best_offset(std::span<const float> mono, std::size_t reference_start,
                         std::size_t length, std::size_t lo, std::size_t hi) {
  const auto reference = mono.subspan(reference_start, length);
  std::size_t best = lo;
  float best_score = -std::numeric_limits<float>::infinity();
  for (std::size_t offset = lo; offset <= hi; ++offset) {
    const float score = dot_product(reference, mono.subspan(offset, length));
    if (score > best_score) {
      best_score = score;
      best = offset;
    }
  }
  return best;
}

}  // namespace

AudioBuffer wsola_stretch(const AudioBuffer& buffer, double speed) {
  assert(speed > 0.0);

  const auto channels = static_cast<std::size_t>(buffer.channel_count());
  const auto in_frames = buffer.frame_count();
  const auto in = buffer.samples();

  // Same output length formula as resample_speed, so the two are
  // interchangeable from the caller's point of view.
  const auto out_frames = static_cast<std::size_t>(static_cast<double>(in_frames) / speed);
  if (in_frames == 0 || out_frames == 0) {
    return AudioBuffer(buffer.sample_rate(), buffer.channel_count(),
                        std::vector<float>(out_frames * channels));
  }

  // A window must fit inside the input at least once. For input shorter
  // than the nominal window, this just shrinks the window to fit -- there's
  // too little audio for splicing to matter.
  const auto nominal_window = static_cast<std::size_t>(
      kWindowDurationSeconds * static_cast<double>(buffer.sample_rate()));
  const std::size_t window = std::clamp<std::size_t>(nominal_window, 1, in_frames);
  const auto hop_synth_d = static_cast<double>(window) * kOverlapRatio;
  const auto hop_synth = std::max<std::size_t>(1, static_cast<std::size_t>(hop_synth_d));
  const auto tolerance =
      static_cast<std::size_t>(static_cast<double>(hop_synth) * kToleranceRatio);
  const double hop_analysis = static_cast<double>(hop_synth) * speed;
  const std::size_t max_offset = in_frames - window;
  // Frames shared between one window's tail and the next window's head, once
  // both are placed hop_synth apart -- what the correlation search matches
  // on. Equals hop_synth exactly at 50% overlap; kept separate so an odd
  // window length (from clamping above) can't throw indices out of range.
  const std::size_t overlap_len = window - hop_synth;

  const std::vector<float> win = hann_window(window);
  const std::vector<float> mono = downmix(in, channels, in_frames);

  std::vector<float> out(out_frames * channels, 0.0f);
  std::vector<float> weight(out_frames, 0.0f);

  std::size_t prev_offset = 0;
  for (std::size_t m = 0;; ++m) {
    const std::size_t syn_pos = m * hop_synth;
    if (syn_pos >= out_frames) {
      break;
    }

    std::size_t offset = 0;
    if (m > 0) {
      const double nominal_d = static_cast<double>(m) * hop_analysis;
      const auto nominal =
          static_cast<std::size_t>(std::min(nominal_d, static_cast<double>(max_offset)));
      const std::size_t lo = tolerance > nominal ? 0 : nominal - tolerance;
      const std::size_t hi = std::min(max_offset, nominal + tolerance);
      // Reference is the tail of the previous window: the part that will
      // overlap this window's head once both are placed hop_synth apart.
      const std::size_t reference_start = prev_offset + hop_synth;
      offset = best_offset(mono, reference_start, overlap_len, lo, hi);
    }

    const std::size_t copy_frames = std::min(window, out_frames - syn_pos);
    for (std::size_t i = 0; i < copy_frames; ++i) {
      const float gain = win[i];
      weight[syn_pos + i] += gain;
      for (std::size_t ch = 0; ch < channels; ++ch) {
        out[(syn_pos + i) * channels + ch] += gain * in[(offset + i) * channels + ch];
      }
    }

    prev_offset = offset;
  }

  // Hann windows at 50% overlap sum to a flat gain in the interior, but the
  // very first and last windows only get partial coverage. Dividing out the
  // accumulated window weight fixes both cases instead of leaving a fade at
  // the start and end of the stretched output.
  for (std::size_t i = 0; i < out_frames; ++i) {
    if (weight[i] <= 0.0f) {
      continue;
    }
    for (std::size_t ch = 0; ch < channels; ++ch) {
      out[i * channels + ch] /= weight[i];
    }
  }

  return AudioBuffer(buffer.sample_rate(), buffer.channel_count(), std::move(out));
}

}  // namespace pocket
