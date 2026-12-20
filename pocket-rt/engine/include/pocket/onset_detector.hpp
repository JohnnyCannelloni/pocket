#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace pocket {

// Finds hits (a drum stroke, a pick attack, a strum) in a live mono input
// signal, one block at a time.
//
// A fast envelope (~1 ms) is compared against a slow one (~100 ms) that
// stands for the background level: a hit is the fast envelope jumping
// above both `ratio` times the background and an absolute floor. After a
// hit the detector waits out a 50 ms lockout, during which the background
// is raised to match the hit, and for the fast envelope to fall back below
// the threshold, so one stroke, or a note left ringing, counts once.
//
// process() never allocates, locks or does I/O: it runs on the audio thread.
class OnsetDetector {
 public:
  explicit OnsetDetector(std::uint32_t sample_rate);

  // 0 = only loud, sharp hits count; 1 = quiet ones do too. Default 0.5.
  void set_sensitivity(float sensitivity);

  // Scans `samples` and writes the frame index (within `samples`) of each
  // hit found into `hits`, in order. Returns how many were written; more
  // than fit in `hits` are dropped.
  std::size_t process(std::span<const float> samples, std::span<std::size_t> hits);

 private:
  float fast_coeff_;
  float slow_coeff_;
  std::size_t lockout_frames_;

  float ratio_ = 0.0f;
  float floor_ = 0.0f;

  float fast_ = 0.0f;
  float slow_ = 0.0f;
  std::size_t since_hit_;
  bool armed_ = true;
};

}  // namespace pocket
