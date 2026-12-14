#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <random>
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
// (5 ms) onset envelope in the first place.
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

// Clicks at exactly `beats` (seconds) on `duration_seconds` of silence.
AudioBuffer click_train(const std::vector<double>& beats, double duration_seconds) {
  const auto frames = static_cast<std::size_t>(duration_seconds * kSampleRate);
  const AudioBuffer silence(kSampleRate, 1, std::vector<float>(frames, 0.0f));
  return pocket::add_click_track(silence, beats);
}

// Beat times from `first` up to `duration`, spaced by `interval(t)`.
std::vector<double> beat_times(double first, double duration, double (*interval)(double)) {
  std::vector<double> beats;
  for (double t = first; t < duration; t += interval(t)) {
    beats.push_back(t);
  }
  return beats;
}

// Tracked beats must match the true ones one-for-one, each within `tolerance`.
void check_beats_match(const std::vector<double>& tracked, const std::vector<double>& truth,
                       double tolerance) {
  REQUIRE(tracked.size() == truth.size());
  for (std::size_t i = 0; i < truth.size(); ++i) {
    INFO("beat " << i << ": tracked " << tracked[i] << " s, true " << truth[i] << " s");
    CHECK(std::abs(tracked[i] - truth[i]) <= tolerance);
  }
}

// Mixes `sound` (one hit, at kSampleRate) into `out` at `seconds`.
void mix_at(std::vector<float>& out, const std::vector<float>& sound, double seconds) {
  const auto start = static_cast<std::size_t>(seconds * kSampleRate);
  for (std::size_t i = 0; i < sound.size() && start + i < out.size(); ++i) {
    out[start + i] += sound[i];
  }
}

// A decaying hit: a pitch-swept sine (kick), noise (snare/hat), or both.
std::vector<float> drum_hit(double duration, double decay, double start_hz, double end_hz,
                            double tone_gain, double noise_gain, std::uint32_t seed) {
  std::mt19937 rng(seed);
  std::uniform_real_distribution<double> noise(-1.0, 1.0);
  const auto frames = static_cast<std::size_t>(duration * kSampleRate);
  std::vector<float> hit(frames);
  double phase = 0.0;
  for (std::size_t i = 0; i < frames; ++i) {
    const double t = static_cast<double>(i) / kSampleRate;
    const double hz = start_hz + (end_hz - start_hz) * t / duration;
    phase += 2.0 * std::numbers::pi * hz / kSampleRate;
    const double sample = tone_gain * std::sin(phase) + noise_gain * noise(rng);
    hit[i] = static_cast<float>(std::exp(-t / decay) * sample);
  }
  return hit;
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

TEST_CASE("detect_tempo_bpm resolves a non-integer-hop tempo to a fraction of a BPM", "[tempo]") {
  constexpr double kBpm = 121.3;
  const auto beats = beat_times(0.37, 60.0, [](double) { return 60.0 / kBpm; });

  const auto detected = pocket::detect_tempo_bpm(click_train(beats, 60.0));

  REQUIRE(detected.has_value());
  CHECK(*detected == Catch::Approx(kBpm).margin(0.3));
}

TEST_CASE("track_beats places every beat of an off-grid click train", "[tempo]") {
  // 121.3 BPM doesn't fall on a whole number of hops, and the first beat
  // isn't at zero: a fixed grid from t = 0 at a rounded tempo would be
  // off by most of a beat well before the end.
  constexpr double kBpm = 121.3;
  const auto beats = beat_times(0.37, 60.0, [](double) { return 60.0 / kBpm; });

  const auto grid = pocket::track_beats(click_train(beats, 60.0));

  REQUIRE(grid.has_value());
  check_beats_match(grid->beat_seconds, beats, 0.010);
  CHECK(grid->bpm == Catch::Approx(kBpm).margin(0.3));
}

TEST_CASE("track_beats starts at the first attack, not in leading silence", "[tempo]") {
  constexpr double kBpm = 100.0;
  constexpr std::size_t kSilenceFrames = kSampleRate;  // 1 s
  auto samples = gated_tone(440.0, kBpm / 60.0, kSampleRate * 10);
  samples.insert(samples.begin(), kSilenceFrames, 0.0f);

  const auto grid = pocket::track_beats(AudioBuffer(kSampleRate, 1, samples));

  REQUIRE(grid.has_value());
  REQUIRE_FALSE(grid->beat_seconds.empty());
  CHECK(grid->beat_seconds.front() == Catch::Approx(1.0).margin(0.010));
  CHECK(grid->bpm == Catch::Approx(kBpm).margin(1.0));
}

TEST_CASE("track_beats follows a gradual tempo change", "[tempo]") {
  // Interval shrinks linearly from 110 to 130 BPM over the minute -- a
  // drummer rushing. A single fixed period would be ~8% off at either end.
  constexpr double kDuration = 60.0;
  const auto beats = beat_times(0.25, kDuration, [](double t) {
    const double start = 60.0 / 110.0;
    const double end = 60.0 / 130.0;
    return start + (end - start) * t / kDuration;
  });

  const auto grid = pocket::track_beats(click_train(beats, kDuration));

  REQUIRE(grid.has_value());
  check_beats_match(grid->beat_seconds, beats, 0.015);
}

TEST_CASE("track_beats finds the quarter-note pulse under eighth-note hi-hats", "[tempo]") {
  // Kick on 1 and 3, snare on 2 and 4, hi-hat on every eighth: the eighths
  // are the densest periodicity (190 BPM, still in the search range), but
  // the beat a drummer counts is 95.
  constexpr double kBpm = 95.0;
  constexpr double kDuration = 30.0;
  const double beat = 60.0 / kBpm;

  const auto kick = drum_hit(0.25, 0.06, 120.0, 45.0, 0.9, 0.0, 1);
  const auto snare = drum_hit(0.2, 0.05, 220.0, 180.0, 0.3, 0.5, 2);
  const auto hat = drum_hit(0.05, 0.01, 0.0, 0.0, 0.0, 0.25, 3);

  std::vector<float> samples(static_cast<std::size_t>(kDuration * kSampleRate), 0.0f);
  int index = 0;
  for (double t = 0.1; t < kDuration; t += beat, ++index) {
    mix_at(samples, index % 2 == 0 ? kick : snare, t);
    mix_at(samples, hat, t);
    mix_at(samples, hat, t + beat / 2);
  }
  const AudioBuffer drums(kSampleRate, 1, samples);

  const auto detected = pocket::detect_tempo_bpm(drums);
  const auto grid = pocket::track_beats(drums);

  REQUIRE(detected.has_value());
  CHECK(*detected == Catch::Approx(kBpm).margin(1.0));
  REQUIRE(grid.has_value());
  CHECK(grid->bpm == Catch::Approx(kBpm).margin(1.0));
}

TEST_CASE("track_beats returns nullopt for silence", "[tempo]") {
  const AudioBuffer silence(kSampleRate, 1, std::vector<float>(kSampleRate * 8, 0.0f));

  CHECK_FALSE(pocket::track_beats(silence).has_value());
}

TEST_CASE("track_beats returns nullopt for a buffer too short to analyze", "[tempo]") {
  const AudioBuffer clicks =
      pocket::add_click_track(AudioBuffer(kSampleRate, 1, std::vector<float>(kSampleRate, 0.0f)),
                               120.0);  // 1s, under the ~2s floor

  CHECK_FALSE(pocket::track_beats(clicks).has_value());
}
