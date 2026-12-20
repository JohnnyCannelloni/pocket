#include "pocket/onset_detector.hpp"

#include <algorithm>
#include <cmath>

namespace pocket {

namespace {

// One-pole smoothing coefficient for a time constant in seconds.
float smoothing(double seconds, std::uint32_t sample_rate) {
  return static_cast<float>(1.0 - std::exp(-1.0 / (seconds * static_cast<double>(sample_rate))));
}

}  // namespace

OnsetDetector::OnsetDetector(std::uint32_t sample_rate)
    : fast_coeff_(smoothing(0.001, sample_rate)),
      slow_coeff_(smoothing(0.1, sample_rate)),
      lockout_frames_(sample_rate / 20),
      since_hit_(sample_rate / 20) {
  set_sensitivity(0.5f);
}

void OnsetDetector::set_sensitivity(float sensitivity) {
  const float s = std::clamp(sensitivity, 0.0f, 1.0f);
  // Ratio 4 down to 1.5 over the background, and a floor from -20 dBFS down
  // to -50 dBFS (of the rectified, smoothed signal).
  ratio_ = 4.0f - 2.5f * s;
  floor_ = std::pow(10.0f, (-20.0f - 30.0f * s) / 20.0f);
}

std::size_t OnsetDetector::process(std::span<const float> samples, std::span<std::size_t> hits) {
  std::size_t found = 0;
  for (std::size_t i = 0; i < samples.size(); ++i) {
    const float level = std::abs(samples[i]);
    // Threshold from the background as it was before this sample, so a hit
    // doesn't raise its own bar.
    const float threshold = std::max(slow_ * ratio_, floor_);
    fast_ += fast_coeff_ * (level - fast_);
    slow_ += slow_coeff_ * (level - slow_);
    if (since_hit_ < lockout_frames_) {
      // Through the lockout the background is held up to the hit's own
      // peak, so the ripple of a held low note can't re-trigger once the
      // lockout ends; a later hit has to stand out from this one.
      slow_ = std::max(slow_, fast_ / ratio_);
      ++since_hit_;
    }

    if (fast_ < threshold) {
      armed_ = true;
      continue;
    }
    if (armed_ && since_hit_ >= lockout_frames_) {
      if (found < hits.size()) {
        hits[found++] = i;
      }
      armed_ = false;
      since_hit_ = 0;
    }
  }
  return found;
}

}  // namespace pocket
