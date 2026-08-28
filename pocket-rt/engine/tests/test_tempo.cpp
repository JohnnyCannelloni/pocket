#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "pocket/audio_buffer.hpp"
#include "pocket/click_track.hpp"
#include "pocket/tempo.hpp"

using pocket::AudioBuffer;

namespace {

constexpr std::uint32_t kSampleRate = 44100;

// Autocorrelation-based detection reports a period, not an exact frequency;
// a few percent off is a good estimate, not a bug. Exact floating-point
// equality would also be the wrong thing to assert against a hop-quantized
// (10 ms) lag search in the first place.
constexpr double kTolerance = 0.05;

bool within_tolerance(double detected, double expected) {
  return std::abs(detected - expected) <= expected * kTolerance;
}

// A continuous tone gated by a fast-attack, exponentially-decaying envelope
// retriggered every beat -- a tremolo/gate effect, distinct from
// add_click_track's near-silent-between-clicks percussion. Deliberately has
// a sharp attack rather than a smooth swell: the detector's onset function
// (see tempo.cpp) responds to *rising* energy, so a signal that never has a
// clear rise -- e.g. a plain sine amplitude modulator, which swells and
// fades gradually -- is close to the "no strong pulse" case the header
// warns about and isn't a reliable thing to assert an exact tempo against.
std::vector<float> gated_tone(double tone_hz, double beat_hz, std::size_t frame_count) {
  const double period_seconds = 1.0 / beat_hz;
  const double decay_time_constant = 0.08;  // fast decay: mostly silent between attacks

  std::vector<float> samples(frame_count);
  for (std::size_t i = 0; i < frame_count; ++i) {
    const double t = static_cast<double>(i) / static_cast<double>(kSampleRate);
    const double phase = std::fmod(t, period_seconds);
    const double envelope = std::exp(-phase / decay_time_constant);
    const double carrier = std::sin(2.0 * std::numbers::pi * tone_hz * t);
    samples[i] = static_cast<float>(envelope * carrier);
  }
  return samples;
}

}  // namespace

TEST_CASE("detect_tempo_bpm recovers the tempo of a click train", "[tempo]") {
  constexpr double kBpm = 120.0;
  constexpr std::size_t kDurationFrames = kSampleRate * 8;  // 8s -> 16 beats at 120 BPM

  const AudioBuffer silence(kSampleRate, 1, std::vector<float>(kDurationFrames, 0.0f));
  const auto clicks = pocket::add_click_track(silence, kBpm);

  const auto detected = pocket::detect_tempo_bpm(clicks);

  REQUIRE(detected.has_value());
  CHECK(within_tolerance(*detected, kBpm));
}

TEST_CASE("detect_tempo_bpm recovers a different click-train tempo", "[tempo]") {
  constexpr double kBpm = 90.0;
  constexpr std::size_t kDurationFrames = kSampleRate * 8;

  const AudioBuffer silence(kSampleRate, 1, std::vector<float>(kDurationFrames, 0.0f));
  const auto clicks = pocket::add_click_track(silence, kBpm);

  const auto detected = pocket::detect_tempo_bpm(clicks);

  REQUIRE(detected.has_value());
  CHECK(within_tolerance(*detected, kBpm));
}

TEST_CASE("detect_tempo_bpm recovers the tempo of a gated tone", "[tempo]") {
  constexpr double kBpm = 100.0;
  constexpr double kBeatHz = kBpm / 60.0;
  constexpr std::size_t kDurationFrames = kSampleRate * 8;

  const AudioBuffer buf(kSampleRate, 1, gated_tone(440.0, kBeatHz, kDurationFrames));

  const auto detected = pocket::detect_tempo_bpm(buf);

  REQUIRE(detected.has_value());
  CHECK(within_tolerance(*detected, kBpm));
}

TEST_CASE("detect_tempo_bpm returns nullopt for silence", "[tempo]") {
  const AudioBuffer silence(kSampleRate, 1, std::vector<float>(kSampleRate * 8, 0.0f));

  CHECK_FALSE(pocket::detect_tempo_bpm(silence).has_value());
}

TEST_CASE("detect_tempo_bpm returns nullopt for a buffer too short to analyze", "[tempo]") {
  const AudioBuffer clicks =
      pocket::add_click_track(AudioBuffer(kSampleRate, 1, std::vector<float>(kSampleRate, 0.0f)),
                               120.0);  // 1s, under the ~2s floor

  CHECK_FALSE(pocket::detect_tempo_bpm(clicks).has_value());
}

TEST_CASE("speed_for_target_bpm divides target by source", "[tempo]") {
  CHECK(pocket::speed_for_target_bpm(120.0, 90.0) == Catch::Approx(0.75));
  CHECK(pocket::speed_for_target_bpm(90.0, 120.0) == Catch::Approx(120.0 / 90.0));
  CHECK(pocket::speed_for_target_bpm(120.0, 120.0) == Catch::Approx(1.0));
}
