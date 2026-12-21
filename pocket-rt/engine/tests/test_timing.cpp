#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "pocket/timing.hpp"

using Catch::Approx;
using pocket::TimingEvent;
using pocket::TimingScorer;

namespace {

constexpr std::uint32_t kSampleRate = 48000;
constexpr std::uint64_t kMs = kSampleRate / 1000;
constexpr std::uint64_t kBeat = 500 * kMs;  // 120 BPM

void beat(TimingScorer& scorer, std::uint64_t frame) {
  scorer.add({TimingEvent::Kind::beat, frame});
}

// Beats every half second from 0.
std::vector<std::uint64_t> beats(int count) {
  std::vector<std::uint64_t> frames;
  for (int k = 0; k < count; ++k) {
    frames.push_back(static_cast<std::uint64_t>(k) * kBeat);
  }
  return frames;
}

// Feeds beats and hits in time order, as Player::drain_timing would.
void play(TimingScorer& scorer, const std::vector<std::uint64_t>& beat_frames,
          const std::vector<std::uint64_t>& hit_frames) {
  std::vector<TimingEvent> events;
  for (const auto frame : beat_frames) {
    events.push_back({TimingEvent::Kind::beat, frame});
  }
  for (const auto frame : hit_frames) {
    events.push_back({TimingEvent::Kind::hit, frame});
  }
  std::stable_sort(events.begin(), events.end(),
                   [](const TimingEvent& a, const TimingEvent& b) { return a.frame < b.frame; });
  for (const auto& event : events) {
    scorer.add(event);
  }
}

}  // namespace

TEST_CASE("TimingScorer measures how early or late each hit is", "[timing]") {
  TimingScorer scorer(kSampleRate);
  play(scorer, beats(5), {2 * kBeat + 10 * kMs, 3 * kBeat - 15 * kMs});

  REQUIRE(scorer.offsets_ms().size() == 2);
  CHECK(scorer.offsets_ms()[0] == Approx(10.0));
  CHECK(scorer.offsets_ms()[1] == Approx(-15.0));
}

TEST_CASE("TimingScorer takes the latency off each hit", "[timing]") {
  TimingScorer scorer(kSampleRate);
  scorer.set_latency_ms(30.0);
  play(scorer, beats(4), {2 * kBeat + 40 * kMs});

  REQUIRE(scorer.offsets_ms().size() == 1);
  CHECK(scorer.offsets_ms()[0] == Approx(10.0));
}

TEST_CASE("TimingScorer scores against the chosen subdivision", "[timing]") {
  TimingScorer quarters(kSampleRate);
  TimingScorer eighths(kSampleRate);
  eighths.set_subdivision(2);
  for (TimingScorer* scorer : {&quarters, &eighths}) {
    play(*scorer, beats(3), {kBeat + kBeat / 2 + 5 * kMs});  // just behind the "and"
  }

  REQUIRE(eighths.offsets_ms().size() == 1);
  CHECK(eighths.offsets_ms()[0] == Approx(5.0));
  REQUIRE(quarters.offsets_ms().size() == 1);
  CHECK(quarters.offsets_ms()[0] == Approx(-245.0));
}

TEST_CASE("TimingScorer waits for the next beat before scoring a hit", "[timing]") {
  TimingScorer scorer(kSampleRate);
  play(scorer, beats(2), {kBeat + 10 * kMs});
  CHECK(scorer.offsets_ms().empty());

  beat(scorer, 2 * kBeat);
  REQUIRE(scorer.offsets_ms().size() == 1);
  CHECK(scorer.offsets_ms()[0] == Approx(10.0));
}

TEST_CASE("TimingScorer skips hits before the first beat and across a jump", "[timing]") {
  TimingScorer scorer(kSampleRate);
  // The jump from 3 to 8 beats in is a seek: one interval five times too long.
  play(scorer, {kBeat, 2 * kBeat, 3 * kBeat, 8 * kBeat, 9 * kBeat},
       {100, 5 * kBeat});  // before any beat, and inside the jump

  CHECK(scorer.offsets_ms().empty());
}

TEST_CASE("TimingScorer counts notes played together once", "[timing]") {
  TimingScorer scorer(kSampleRate);
  // A loose chord, then a separate hit 50 ms after its first note.
  play(scorer, beats(5),
       {2 * kBeat, 2 * kBeat + 5 * kMs, 2 * kBeat + 49 * kMs, 2 * kBeat + 50 * kMs});

  REQUIRE(scorer.offsets_ms().size() == 2);
  CHECK(scorer.offsets_ms()[0] == Approx(0.0));
  CHECK(scorer.offsets_ms()[1] == Approx(50.0));
}

TEST_CASE("TimingScorer stats sum up the offsets", "[timing]") {
  TimingScorer scorer(kSampleRate);
  play(scorer, beats(6),
       {1 * kBeat + 10 * kMs, 2 * kBeat - 10 * kMs, 3 * kBeat + 30 * kMs, 4 * kBeat - 30 * kMs});

  const auto stats = scorer.stats();
  CHECK(stats.count == 4);
  CHECK(stats.mean_ms == Approx(0.0).margin(1e-9));
  CHECK(stats.spread_ms == Approx(std::sqrt(500.0)));
  CHECK(stats.on_time == Approx(0.5));

  scorer.reset();
  CHECK(scorer.stats().count == 0);
  CHECK(scorer.offsets_ms().empty());
}

TEST_CASE("estimate_latency keeps playing slightly early as a small negative", "[timing]") {
  // Not 490 ms, which would score wrong as soon as the speed changes.
  const std::vector<double> offsets{-12.0, -8.0, -11.0, -9.0};
  CHECK(pocket::estimate_latency(offsets, 500.0).latency_ms == Approx(-10.0));
}

TEST_CASE("estimate_latency handles delays shorter and longer than half a beat", "[timing]") {
  constexpr double kBeatMs = 500.0;

  SECTION("short delay") {
    const std::vector<double> offsets{38.0, 42.0, 40.0, 41.0, 39.0};
    const auto estimate = pocket::estimate_latency(offsets, kBeatMs);
    CHECK(estimate.latency_ms == Approx(40.0).margin(0.1));
    CHECK(estimate.spread_ms < 2.0);
  }

  SECTION("a 300 ms delay scores as 200 ms early") {
    const std::vector<double> offsets{-200.0, -195.0, -205.0, -200.0};
    const auto estimate = pocket::estimate_latency(offsets, kBeatMs);
    CHECK(estimate.latency_ms == Approx(300.0).margin(0.1));
    CHECK(estimate.spread_ms < 5.0);
  }

  SECTION("a delay near half a beat, scored on both sides") {
    const std::vector<double> offsets{245.0, -245.0, 240.0, -240.0};
    const auto estimate = pocket::estimate_latency(offsets, kBeatMs);
    CHECK(estimate.latency_ms == Approx(250.0).margin(0.1));
    CHECK(estimate.spread_ms == Approx(7.9).margin(0.1));
  }

  SECTION("an unsteady delay shows up as spread") {
    const std::vector<double> offsets{100.0, 160.0, 90.0, 170.0};
    CHECK(pocket::estimate_latency(offsets, kBeatMs).spread_ms > 30.0);
  }
}
