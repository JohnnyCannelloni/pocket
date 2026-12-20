#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <vector>

#include "pocket/onset_detector.hpp"

using pocket::OnsetDetector;

namespace {

constexpr std::uint32_t kSampleRate = 44100;
constexpr std::size_t kOneMs = kSampleRate / 1000;

constexpr std::size_t seconds(double s) {
  return static_cast<std::size_t>(s * static_cast<double>(kSampleRate));
}

// Deterministic white noise in [-1, 1].
class Noise {
 public:
  float next() {
    state_ = state_ * 1664525u + 1013904223u;
    return static_cast<float>(state_ >> 8) / static_cast<float>(1u << 23) - 1.0f;
  }

 private:
  std::uint32_t state_ = 1;
};

// Adds a drum-like hit at `at`: noise decaying with a `decay_s` time
// constant, lasting until the end of the buffer.
void add_hit(std::vector<float>& signal, std::size_t at, float amplitude, double decay_s) {
  Noise noise;
  for (std::size_t i = at; i < signal.size(); ++i) {
    const double t = static_cast<double>(i - at) / kSampleRate;
    signal[i] += amplitude * static_cast<float>(std::exp(-t / decay_s)) * noise.next();
  }
}

// Runs the whole signal through a detector in 512-frame blocks, as the
// audio callback would, and returns hit frames within the whole signal.
std::vector<std::size_t> detect(std::span<const float> signal, float sensitivity = 0.5f) {
  OnsetDetector detector(kSampleRate);
  detector.set_sensitivity(sensitivity);
  std::vector<std::size_t> found;
  std::array<std::size_t, 16> hits{};
  for (std::size_t start = 0; start < signal.size(); start += 512) {
    const auto block = signal.subspan(start, std::min<std::size_t>(512, signal.size() - start));
    const std::size_t count = detector.process(block, hits);
    for (std::size_t i = 0; i < count; ++i) {
      found.push_back(start + hits[i]);
    }
  }
  return found;
}

}  // namespace

TEST_CASE("OnsetDetector finds each hit within a millisecond", "[onset_detector]") {
  std::vector<float> signal(seconds(4.0), 0.0f);
  std::vector<std::size_t> onsets;
  for (std::size_t k = 0; k < 8; ++k) {
    // Uneven spacing and level, so nothing lines up with block edges.
    onsets.push_back(seconds(0.3) + k * seconds(0.43) + k * 7);
    add_hit(signal, onsets.back(), k % 2 == 0 ? 0.6f : 0.15f, 0.03);
  }

  const auto hits = detect(signal);
  REQUIRE(hits.size() == onsets.size());
  for (std::size_t k = 0; k < onsets.size(); ++k) {
    CHECK(hits[k] >= onsets[k]);
    CHECK(hits[k] <= onsets[k] + kOneMs);
  }
}

TEST_CASE("OnsetDetector keeps up with fast sixteenths", "[onset_detector]") {
  // Sixteenths at 120 BPM: 125 ms apart, each still ringing when the next
  // one lands.
  std::vector<float> signal(seconds(2.5), 0.0f);
  for (std::size_t k = 0; k < 16; ++k) {
    add_hit(signal, seconds(0.2) + k * seconds(0.125), 0.5f, 0.05);
  }
  CHECK(detect(signal).size() == 16);
}

TEST_CASE("OnsetDetector ignores silence and low noise", "[onset_detector]") {
  CHECK(detect(std::vector<float>(seconds(2.0), 0.0f)).empty());

  std::vector<float> hiss(seconds(2.0));
  Noise noise;
  for (float& sample : hiss) {
    sample = 0.003f * noise.next();
  }
  CHECK(detect(hiss).empty());
}

TEST_CASE("OnsetDetector counts a held note once", "[onset_detector]") {
  SECTION("steady tone") {
    std::vector<float> signal(seconds(3.0), 0.0f);
    for (std::size_t i = seconds(0.5); i < signal.size(); ++i) {
      const double t = static_cast<double>(i) / kSampleRate;
      signal[i] = static_cast<float>(0.5 * std::sin(2.0 * std::numbers::pi * 110.0 * t));
    }
    CHECK(detect(signal).size() == 1);
  }

  SECTION("long ring-out") {
    std::vector<float> signal(seconds(3.0), 0.0f);
    add_hit(signal, seconds(0.5), 0.8f, 0.8);
    CHECK(detect(signal).size() == 1);
  }
}

TEST_CASE("OnsetDetector doesn't trigger twice within the lockout", "[onset_detector]") {
  std::vector<float> flam(seconds(1.0), 0.0f);
  add_hit(flam, seconds(0.2), 0.5f, 0.01);
  add_hit(flam, seconds(0.2) + 20 * kOneMs, 0.5f, 0.01);
  CHECK(detect(flam).size() == 1);

  std::vector<float> apart(seconds(1.0), 0.0f);
  add_hit(apart, seconds(0.2), 0.5f, 0.01);
  add_hit(apart, seconds(0.2) + 80 * kOneMs, 0.5f, 0.01);
  CHECK(detect(apart).size() == 2);
}

TEST_CASE("OnsetDetector sensitivity decides whether quiet hits count", "[onset_detector]") {
  std::vector<float> signal(seconds(1.0), 0.0f);
  add_hit(signal, seconds(0.3), 0.04f, 0.03);
  CHECK(detect(signal, 0.0f).empty());
  CHECK(detect(signal, 1.0f).size() == 1);
}
