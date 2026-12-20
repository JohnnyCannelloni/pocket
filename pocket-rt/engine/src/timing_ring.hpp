#pragma once

#include <array>
#include <atomic>
#include <cstddef>

#include "pocket/timing.hpp"

namespace pocket::detail {

// Single-producer, single-consumer queue of timing events: the audio
// callback pushes, the UI thread pops. Fixed size and lock-free, so the
// callback never allocates or waits; when it's full, push() drops the event.
class TimingRing {
 public:
  bool push(const TimingEvent& event) {
    const std::size_t head = head_.load(std::memory_order_relaxed);
    if (head - tail_.load(std::memory_order_acquire) == kCapacity) {
      return false;
    }
    events_[head % kCapacity] = event;
    head_.store(head + 1, std::memory_order_release);
    return true;
  }

  bool pop(TimingEvent& event) {
    const std::size_t tail = tail_.load(std::memory_order_relaxed);
    if (tail == head_.load(std::memory_order_acquire)) {
      return false;
    }
    event = events_[tail % kCapacity];
    tail_.store(tail + 1, std::memory_order_release);
    return true;
  }

 private:
  // A few seconds of beats and hits even if the UI stalls; it drains every
  // frame.
  static constexpr std::size_t kCapacity = 1024;

  std::array<TimingEvent, kCapacity> events_{};
  std::atomic<std::size_t> head_{0};  // written by the producer only
  std::atomic<std::size_t> tail_{0};  // written by the consumer only
};

}  // namespace pocket::detail
