#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <vector>

#include "pocket/audio_buffer.hpp"
#include "pocket/wsola.hpp"

using pocket::AudioBuffer;

namespace {

constexpr std::uint32_t kSampleRate = 44100;

// A one-second 220 Hz tone gives WSOLA plenty of windows to splice across --
// long silence or DC buffers can't exercise the correlation search at all,
// since every candidate offset scores identically.
std::vector<float> sine_tone(double frequency_hz, std::size_t frame_count) {
  std::vector<float> samples(frame_count);
  for (std::size_t i = 0; i < frame_count; ++i) {
    const double t = static_cast<double>(i) / static_cast<double>(kSampleRate);
    samples[i] = static_cast<float>(std::sin(2.0 * std::numbers::pi * frequency_hz * t));
  }
  return samples;
}

double rms(std::span<const float> samples) {
  double sum_sq = 0.0;
  for (const float s : samples) {
    sum_sq += static_cast<double>(s) * static_cast<double>(s);
  }
  return std::sqrt(sum_sq / static_cast<double>(samples.size()));
}

}  // namespace

TEST_CASE("wsola_stretch shortens playback when speed > 1", "[wsola]") {
  const AudioBuffer buf(kSampleRate, 1, sine_tone(220.0, kSampleRate));

  const auto out = pocket::wsola_stretch(buf, 2.0);

  CHECK(out.frame_count() == kSampleRate / 2);
  // Same sample rate on purpose: WSOLA changes duration, not pitch, so the
  // stretched buffer still plays back at the source rate.
  CHECK(out.sample_rate() == buf.sample_rate());
}

TEST_CASE("wsola_stretch lengthens playback when speed < 1", "[wsola]") {
  const AudioBuffer buf(kSampleRate, 1, sine_tone(220.0, kSampleRate));

  const auto out = pocket::wsola_stretch(buf, 0.5);

  CHECK(out.frame_count() == kSampleRate * 2);
}

TEST_CASE("wsola_stretch leaves frame count unchanged at speed 1", "[wsola]") {
  const AudioBuffer buf(kSampleRate, 1, sine_tone(220.0, kSampleRate));

  const auto out = pocket::wsola_stretch(buf, 1.0);

  CHECK(out.frame_count() == buf.frame_count());
}

TEST_CASE("wsola_stretch preserves channel count and interleaving", "[wsola]") {
  const auto left = sine_tone(220.0, kSampleRate);
  const auto right = sine_tone(330.0, kSampleRate);
  std::vector<float> interleaved(left.size() * 2);
  for (std::size_t i = 0; i < left.size(); ++i) {
    interleaved[i * 2] = left[i];
    interleaved[i * 2 + 1] = right[i];
  }
  const AudioBuffer buf(kSampleRate, 2, interleaved);

  const auto out = pocket::wsola_stretch(buf, 1.5);

  CHECK(out.channel_count() == 2);
  CHECK(out.frame_count() == static_cast<std::size_t>(static_cast<double>(kSampleRate) / 1.5));
  CHECK(out.samples().size() == out.frame_count() * 2);
}

TEST_CASE("wsola_stretch keeps a silent buffer silent", "[wsola]") {
  const AudioBuffer silence(kSampleRate, 1, std::vector<float>(kSampleRate, 0.0f));

  const auto out = pocket::wsola_stretch(silence, 1.5);

  for (const float sample : out.samples()) {
    CHECK(sample == 0.0f);
  }
}

TEST_CASE("wsola_stretch roughly preserves signal energy", "[wsola]") {
  // The Hann-window overlap-add is normalized by accumulated window weight
  // (see wsola.cpp), so a steady tone's RMS should survive stretching aside
  // from minor edge effects at the very start/end of the buffer.
  const AudioBuffer buf(kSampleRate, 1, sine_tone(220.0, kSampleRate));
  const double input_rms = rms(buf.samples());

  const auto slower = pocket::wsola_stretch(buf, 0.75);
  const auto faster = pocket::wsola_stretch(buf, 1.25);

  CHECK(rms(slower.samples()) == Catch::Approx(input_rms).margin(0.05));
  CHECK(rms(faster.samples()) == Catch::Approx(input_rms).margin(0.05));
}

TEST_CASE("wsola_stretch handles input shorter than one analysis window", "[wsola]") {
  // 100 frames at 44.1 kHz is far under the ~882-frame (20 ms) window, so
  // this exercises the window-shrinks-to-fit fallback instead of crashing.
  const AudioBuffer buf(kSampleRate, 1, sine_tone(220.0, 100));

  const auto out = pocket::wsola_stretch(buf, 1.5);

  CHECK(out.frame_count() == static_cast<std::size_t>(100.0 / 1.5));
}

TEST_CASE("wsola_stretch handles a single-frame buffer", "[wsola]") {
  const AudioBuffer buf(kSampleRate, 1, std::vector<float>{0.5f});

  const auto out = pocket::wsola_stretch(buf, 0.5);

  CHECK(out.frame_count() == 2);
}
