#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "pocket/audio_buffer.hpp"
#include "pocket/click_track.hpp"

using pocket::AudioBuffer;

namespace {

constexpr std::uint32_t kSampleRate = 44100;

bool any_nonzero(std::span<const float> samples) {
  return std::any_of(samples.begin(), samples.end(), [](float v) { return v != 0.0f; });
}

bool all_zero(std::span<const float> samples) {
  return std::all_of(samples.begin(), samples.end(), [](float v) { return v == 0.0f; });
}

}  // namespace

TEST_CASE("add_click_track places audible energy at every beat boundary", "[click_track]") {
  // 600 BPM at 44100 Hz -> a beat every 4410 frames, click is 1323 frames.
  const AudioBuffer silence(kSampleRate, 1, std::vector<float>(9000, 0.0f));

  const auto out = pocket::add_click_track(silence, 600.0);

  CHECK(any_nonzero(out.samples().subspan(0, 1323)));          // click at beat 0
  CHECK(any_nonzero(out.samples().subspan(4410, 1323)));       // click at beat 1
  CHECK(all_zero(out.samples().subspan(1323, 4410 - 1323)));   // silence in between
}

TEST_CASE("add_click_track preserves existing signal outside the click window",
          "[click_track]") {
  std::vector<float> samples(9000, 0.0f);
  samples[6000] = 0.25f;  // some existing audio well clear of any click

  const AudioBuffer buf(kSampleRate, 1, samples);
  const auto out = pocket::add_click_track(buf, 600.0);

  CHECK(out.samples()[6000] == 0.25f);
}

TEST_CASE("add_click_track clamps the mixed result to [-1, 1]", "[click_track]") {
  const AudioBuffer loud(kSampleRate, 1, std::vector<float>(1323, 1.0f));  // already at max

  const auto out = pocket::add_click_track(loud, 600.0);

  for (const float sample : out.samples()) {
    CHECK(sample <= 1.0f);
    CHECK(sample >= -1.0f);
  }
}

TEST_CASE("add_click_track places a click at each listed beat time", "[click_track]") {
  // 0.1 s and 0.25 s at 44100 Hz -> frames 4410 and 11025; click is 1323 frames.
  const AudioBuffer silence(kSampleRate, 1, std::vector<float>(20000, 0.0f));
  const std::vector<double> beats = {0.1, 0.25};

  const auto out = pocket::add_click_track(silence, beats);
  const auto samples = out.samples();

  CHECK(all_zero(samples.subspan(0, 4410)));                    // nothing before beat 0
  CHECK(samples[4410 + 1] != 0.0f);                             // click starts on its frame
  CHECK(all_zero(samples.subspan(4410 + 1323, 11025 - 4410 - 1323)));
  CHECK(samples[11025 + 1] != 0.0f);
  CHECK(all_zero(samples.subspan(11025 + 1323)));               // nothing after the last click
}

TEST_CASE("add_click_track matches the BPM overload on the same grid", "[click_track]") {
  const AudioBuffer silence(kSampleRate, 2, std::vector<float>(2 * 20000, 0.0f));
  const std::vector<double> beats = {0.0, 0.1, 0.2, 0.3, 0.4};  // 600 BPM

  const auto from_beats = pocket::add_click_track(silence, beats);
  const auto from_bpm = pocket::add_click_track(silence, 600.0);

  CHECK(std::equal(from_beats.samples().begin(), from_beats.samples().end(),
                   from_bpm.samples().begin(), from_bpm.samples().end()));
}

TEST_CASE("add_click_track ignores beat times outside the buffer", "[click_track]") {
  const AudioBuffer silence(kSampleRate, 1, std::vector<float>(9000, 0.0f));
  // 9000 frames is ~0.204 s; the last beat starts inside but its click
  // runs past the end and must be cut short, not overrun the buffer.
  const std::vector<double> beats = {-0.5, -1e-9, 9000.0 / kSampleRate, 10.0,
                                     8900.0 / kSampleRate};

  const auto out = pocket::add_click_track(silence, beats);

  CHECK(out.frame_count() == 9000);
  CHECK(all_zero(out.samples().subspan(0, 8900)));
  CHECK(any_nonzero(out.samples().subspan(8900)));
}
