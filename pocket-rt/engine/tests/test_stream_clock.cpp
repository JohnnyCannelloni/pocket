#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <cstdint>

#include "stream_clock.hpp"

using pocket::detail::StreamClock;
using namespace std::chrono_literals;

namespace {

constexpr std::uint32_t kSampleRate = 48000;
constexpr std::uint64_t kBlock = 480;  // 10 ms

const StreamClock::time_point kStart{1000s};

// How far `frame` is from where it should be, in ms.
double error_ms(std::optional<std::uint64_t> frame, double expected) {
  REQUIRE(frame.has_value());
  return std::abs(static_cast<double>(*frame) - expected) / kSampleRate * 1000.0;
}

}  // namespace

TEST_CASE("StreamClock knows nothing until audio runs", "[stream_clock]") {
  StreamClock clock(kSampleRate);
  CHECK_FALSE(clock.frame_at(kStart));

  clock.update(kStart, 0);
  CHECK(clock.frame_at(kStart + 1s) == kSampleRate);
  CHECK_FALSE(clock.frame_at(kStart - 1s));
}

TEST_CASE("StreamClock evens out callbacks that come in bursts", "[stream_clock]") {
  StreamClock clock(kSampleRate);
  // Pairs of blocks requested together every 20 ms.
  for (std::uint64_t k = 0; k < 400; ++k) {
    clock.update(kStart + 20ms * (k / 2), k * kBlock);
    if (k > 100) {
      // On average a block is requested 5 ms before its even spacing.
      const auto time = kStart + 10ms * k;
      CHECK(error_ms(clock.frame_at(time), static_cast<double>(k * kBlock + kBlock / 2)) < 0.2);
    }
  }
}

TEST_CASE("StreamClock follows a device that runs slightly fast", "[stream_clock]") {
  StreamClock clock(kSampleRate);
  // 100 ppm fast: 6 ms ahead after a minute.
  std::chrono::nanoseconds elapsed{0};
  for (std::uint64_t k = 0; k < 6000; ++k) {
    clock.update(kStart + elapsed, k * kBlock);
    elapsed += 9'999'000ns;
  }
  CHECK(error_ms(clock.frame_at(kStart + elapsed), 6000.0 * kBlock) < 0.2);
}

TEST_CASE("StreamClock picks up again after a pause or a dropout", "[stream_clock]") {
  StreamClock clock(kSampleRate);
  for (std::uint64_t k = 0; k < 200; ++k) {
    clock.update(kStart + 10ms * k, k * kBlock);
  }

  SECTION("pause") {
    clock.restart();
    CHECK_FALSE(clock.frame_at(kStart + 10s));
    clock.update(kStart + 10s, 200 * kBlock);
    CHECK(error_ms(clock.frame_at(kStart + 10s), 200.0 * kBlock) < 0.1);
  }
  SECTION("dropout") {
    clock.update(kStart + 3s, 200 * kBlock);
    CHECK(error_ms(clock.frame_at(kStart + 3s), 200.0 * kBlock) < 0.1);
  }
}
