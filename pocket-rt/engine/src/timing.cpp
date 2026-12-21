#include "pocket/timing.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <numbers>

namespace pocket {

namespace {

// Enough to find the interval around any pending hit; older beats are dropped.
constexpr std::size_t kBeatHistory = 8;

}  // namespace

TimingScorer::TimingScorer(std::uint32_t sample_rate)
    : sample_rate_(sample_rate), min_hit_gap_(sample_rate / 20) {}

void TimingScorer::set_latency_ms(double latency_ms) {
  latency_frames_ = latency_ms / 1000.0 * sample_rate_;
}

void TimingScorer::set_subdivision(int subdivision) {
  assert(subdivision >= 1);
  subdivision_ = subdivision;
}

void TimingScorer::add(const TimingEvent& event) {
  const auto frame = static_cast<double>(event.frame);
  if (event.kind == TimingEvent::Kind::beat) {
    beats_.push_back(frame);
    if (beats_.size() > kBeatHistory) {
      beats_.pop_front();
    }
  } else {
    if (last_hit_ && event.frame < *last_hit_ + min_hit_gap_) {
      return;
    }
    last_hit_ = event.frame;
    pending_hits_.push_back(frame - latency_frames_);
  }
  score_pending();
}

void TimingScorer::score_pending() {
  while (!pending_hits_.empty()) {
    const double hit = pending_hits_.front();
    if (beats_.empty() || hit < beats_.front()) {
      pending_hits_.pop_front();  // before any beat we know of: nothing to score against
      continue;
    }
    const auto next = std::upper_bound(beats_.begin(), beats_.end(), hit);
    if (next == beats_.end()) {
      return;  // its next beat hasn't been heard yet, and nor has any later hit's
    }
    pending_hits_.pop_front();

    const double start = *(next - 1);
    const double interval = *next - start;

    // A seek or loop wrap makes one interval much longer or shorter than its
    // neighbour, and a grid across it means nothing.
    if (next - 1 != beats_.begin()) {
      const double previous = start - *(next - 2);
      if (interval < 0.5 * previous || interval > 1.5 * previous) {
        continue;
      }
    }

    const double step = interval / subdivision_;
    const double grid = start + std::round((hit - start) / step) * step;
    offsets_ms_.push_back((hit - grid) / sample_rate_ * 1000.0);
  }
}

TimingStats TimingScorer::stats() const {
  TimingStats stats;
  stats.count = offsets_ms_.size();
  if (stats.count == 0) {
    return stats;
  }

  double sum = 0.0;
  std::size_t on_time = 0;
  for (const double offset : offsets_ms_) {
    sum += offset;
    if (std::abs(offset) <= kOnTimeMs) {
      ++on_time;
    }
  }
  const auto n = static_cast<double>(stats.count);
  stats.mean_ms = sum / n;

  double squares = 0.0;
  for (const double offset : offsets_ms_) {
    squares += (offset - stats.mean_ms) * (offset - stats.mean_ms);
  }
  stats.spread_ms = std::sqrt(squares / n);
  stats.on_time = static_cast<double>(on_time) / n;
  return stats;
}

LatencyEstimate estimate_latency(std::span<const double> offsets_ms, double beat_ms) {
  assert(!offsets_ms.empty() && beat_ms > 0.0);
  const double to_angle = 2.0 * std::numbers::pi / beat_ms;

  double x = 0.0;
  double y = 0.0;
  for (const double offset : offsets_ms) {
    x += std::cos(offset * to_angle);
    y += std::sin(offset * to_angle);
  }
  double latency = std::atan2(y, x) / to_angle;
  if (latency < -kMaxEarlyMs) {
    latency += beat_ms;
  }

  // Each offset's distance from the latency, taken the short way round.
  double squares = 0.0;
  for (const double offset : offsets_ms) {
    const double d = std::remainder(offset - latency, beat_ms);
    squares += d * d;
  }

  LatencyEstimate estimate;
  estimate.latency_ms = latency;
  estimate.spread_ms = std::sqrt(squares / static_cast<double>(offsets_ms.size()));
  return estimate;
}

void TimingScorer::reset() {
  beats_.clear();
  pending_hits_.clear();
  offsets_ms_.clear();
  last_hit_.reset();
}

}  // namespace pocket
