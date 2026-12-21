#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <optional>

namespace pocket::detail {

// Converts system time to Player's output frame clock, so events timed
// outside the audio callback (MIDI notes) can be compared with the beats.
//
// Every callback reports its start time and frame. Callbacks don't arrive
// evenly, so the link between the two clocks is averaged over many of them,
// which also follows the slow drift between the audio device and the system.
class StreamClock {
 public:
  using time_point = std::chrono::steady_clock::time_point;

  explicit StreamClock(std::uint32_t sample_rate) : sample_rate_(sample_rate) {}

  // Audio callback only: the block starting at `frame` was requested at `now`.
  void update(time_point now, std::uint64_t frame) {
    const std::int64_t measured =
        to_ns(now) - static_cast<std::int64_t>(static_cast<double>(frame) * 1e9 / sample_rate_);
    std::int64_t zero = frame_zero_ns_.load(std::memory_order_relaxed);
    // A jump this big is a dropout or a device change, not jitter.
    if (updates_ > 0 && std::abs(measured - zero) > kJumpNs) {
      updates_ = 0;
    }
    updates_ = std::min(updates_ + 1, kAverageOver);
    zero = updates_ == 1 ? measured : zero + (measured - zero) / updates_;
    frame_zero_ns_.store(zero, std::memory_order_relaxed);
  }

  // Forgets the link, since frames stop counting during a pause. Only while
  // the callback isn't running.
  void restart() {
    updates_ = 0;
    frame_zero_ns_.store(kUnknown, std::memory_order_relaxed);
  }

  // The output frame at `time`, or nullopt if no audio has run yet or it's
  // before the first frame. Safe from any thread.
  [[nodiscard]] std::optional<std::uint64_t> frame_at(time_point time) const {
    const std::int64_t zero = frame_zero_ns_.load(std::memory_order_relaxed);
    if (zero == kUnknown || to_ns(time) < zero) {
      return std::nullopt;
    }
    return static_cast<std::uint64_t>(static_cast<double>(to_ns(time) - zero) * sample_rate_ / 1e9);
  }

 private:
  static constexpr std::int64_t kUnknown = std::numeric_limits<std::int64_t>::min();
  static constexpr std::int64_t kJumpNs = 50'000'000;
  static constexpr std::int64_t kAverageOver = 64;  // callbacks, so well under a second

  static std::int64_t to_ns(time_point time) {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(time.time_since_epoch()).count();
  }

  double sample_rate_;
  std::int64_t updates_ = 0;  // callback only
  // System time at which frame 0 would have played, had it never paused.
  std::atomic<std::int64_t> frame_zero_ns_{kUnknown};
  static_assert(std::atomic<std::int64_t>::is_always_lock_free);
};

}  // namespace pocket::detail
