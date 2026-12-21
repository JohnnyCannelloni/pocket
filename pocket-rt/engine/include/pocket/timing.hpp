#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <vector>

namespace pocket {

// A beat as heard, or a hit as played, stamped with Player's output frame
// clock (frames since the device started, pauses excluded).
struct TimingEvent {
  enum class Kind : std::uint8_t { beat, hit };
  Kind kind = Kind::beat;
  std::uint64_t frame = 0;
};

struct TimingStats {
  std::size_t count = 0;
  double mean_ms = 0.0;    // < 0 = early (rushing), > 0 = late (dragging)
  double spread_ms = 0.0;  // standard deviation: how consistent the hits are
  double on_time = 0.0;    // fraction of hits within kOnTimeMs of the grid
};

// How close to the grid counts as on time.
inline constexpr double kOnTimeMs = 20.0;

// People tend to play slightly ahead of a click. With MIDI that can outweigh
// the setup's delay, so a latency may come out this far below zero.
inline constexpr double kMaxEarlyMs = 50.0;

struct LatencyEstimate {
  double latency_ms = 0.0;  // in [-kMaxEarlyMs, beat_ms - kMaxEarlyMs)
  double spread_ms = 0.0;   // how much the delay wobbled from hit to hit
};

// Works out the setup's round-trip latency from hits played along with the
// beats, scored with no latency on a quarter-note grid.
//
// An offset is only known up to a whole beat -- a 300 ms delay at 120 BPM
// scores as 200 ms early -- so the offsets are averaged on a circle one
// beat around rather than on a line. That gives the same latency whether
// the delay is short or longer than half a beat, and a latency of one beat
// less or more scores every hit the same anyway.
//
// Precondition: offsets_ms not empty, beat_ms > 0.
[[nodiscard]] LatencyEstimate estimate_latency(std::span<const double> offsets_ms, double beat_ms);

// Scores hits against the beats they were played to. Runs on the UI thread.
//
// The grid is each pair of consecutive beats split into `subdivision` equal
// steps (1 = quarters, 2 = eighths, 4 = sixteenths), so it follows the song's
// real beats rather than a fixed tempo. A hit is scored against the nearest
// grid point once the beat after it has arrived, i.e. up to a beat late.
//
// Hits within 50 ms of the last counted one are ignored, so the notes of a
// chord, or kick and hi-hat together, score once. OnsetDetector already
// spaces its hits that way; MIDI notes arrive one by one.
class TimingScorer {
 public:
  explicit TimingScorer(std::uint32_t sample_rate);

  // Round-trip audio latency to take off each hit (output to ears, plus
  // instrument to input). Applies to hits added from now on.
  void set_latency_ms(double latency_ms);

  // Precondition: subdivision >= 1.
  void set_subdivision(int subdivision);

  // Beats must come in frame order, and so must hits; how the two kinds
  // interleave doesn't matter. Player::drain_timing gives them that way.
  void add(const TimingEvent& event);

  // Offsets of all hits scored since construction or reset(), oldest first.
  [[nodiscard]] const std::vector<double>& offsets_ms() const { return offsets_ms_; }
  [[nodiscard]] TimingStats stats() const;

  void reset();

 private:
  void score_pending();

  double sample_rate_;
  std::uint64_t min_hit_gap_;
  double latency_frames_ = 0.0;
  int subdivision_ = 1;

  std::deque<double> beats_;  // the last few beat frames
  std::deque<double> pending_hits_;  // latency-adjusted, waiting for their next beat
  std::vector<double> offsets_ms_;
  std::optional<std::uint64_t> last_hit_;  // as played, before latency
};

}  // namespace pocket
