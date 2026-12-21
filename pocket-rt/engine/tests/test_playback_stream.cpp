#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <numbers>
#include <span>
#include <vector>

#include "pocket/audio_buffer.hpp"
#include "pocket/playback_stream.hpp"

using pocket::AudioBuffer;
using pocket::PlaybackStream;

namespace {

constexpr std::uint32_t kSampleRate = 44100;
constexpr std::size_t kWindowFrames = kSampleRate / 50;  // the stretcher's 20 ms window
constexpr double kTwoMs = 0.002 * kSampleRate;

constexpr std::size_t seconds(double s) {
  return static_cast<std::size_t>(s * static_cast<double>(kSampleRate));
}

AudioBuffer sine_tone(double frequency_hz, std::size_t frame_count) {
  std::vector<float> samples(frame_count);
  for (std::size_t i = 0; i < frame_count; ++i) {
    const double t = static_cast<double>(i) / static_cast<double>(kSampleRate);
    samples[i] = static_cast<float>(0.5 * std::sin(2.0 * std::numbers::pi * frequency_hz * t));
  }
  return AudioBuffer(kSampleRate, 1, std::move(samples));
}

// Renders `frames` mono frames in `chunk`-sized calls; stops early if the
// stream runs out.
std::vector<float> render(PlaybackStream& stream, std::size_t frames, std::size_t chunk,
                          double speed, bool metronome) {
  std::vector<float> out(frames, 0.0f);
  std::size_t done = 0;
  while (done < frames) {
    const std::size_t n = std::min(chunk, frames - done);
    const std::size_t written = stream.render(std::span(out).subspan(done, n), speed, metronome);
    done += written;
    if (written < n) {
      out.resize(done);
      break;
    }
  }
  return out;
}

// Longest run of samples quieter than `threshold` -- a dropout in a steady
// tone shows up as a long one.
std::size_t longest_quiet_run(std::span<const float> samples, float threshold) {
  std::size_t longest = 0;
  std::size_t run = 0;
  for (const float s : samples) {
    run = std::abs(s) < threshold ? run + 1 : 0;
    longest = std::max(longest, run);
  }
  return longest;
}

double rms(std::span<const float> samples) {
  double sum = 0.0;
  for (const float s : samples) {
    sum += static_cast<double>(s) * static_cast<double>(s);
  }
  return std::sqrt(sum / static_cast<double>(samples.size()));
}

// Frames where a click starts in otherwise silent output: the first nonzero
// sample after at least 10 ms of silence.
std::vector<std::size_t> click_onsets(std::span<const float> samples) {
  std::vector<std::size_t> onsets;
  std::size_t silent = kSampleRate;  // the start counts as silence
  for (std::size_t i = 0; i < samples.size(); ++i) {
    if (samples[i] == 0.0f) {
      ++silent;
      continue;
    }
    if (silent >= kSampleRate / 100) {
      onsets.push_back(i);
    }
    silent = 0;
  }
  return onsets;
}

std::vector<double> beats_every_half_second(double from, double to) {
  std::vector<double> beats;
  for (double t = from; t < to; t += 0.5) {
    beats.push_back(t);
  }
  return beats;
}

}  // namespace

TEST_CASE("PlaybackStream advances position at the requested speed", "[playback_stream]") {
  const auto tone = sine_tone(220.0, seconds(10.0));

  for (const double speed : {0.75, 1.25}) {
    PlaybackStream stream(tone);
    const std::size_t frames = seconds(4.0);

    const auto out = render(stream, frames, 512, speed, false);

    REQUIRE(out.size() == frames);
    const double expected = speed * static_cast<double>(frames);
    CHECK(std::abs(static_cast<double>(stream.position()) - expected) <
          static_cast<double>(kWindowFrames));
  }
}

TEST_CASE("PlaybackStream changes a song's length, not its pitch or level", "[playback_stream]") {
  const AudioBuffer tone = sine_tone(220.0, seconds(2.0));
  for (const double speed : {0.5, 0.75, 1.0, 1.25, 2.0}) {
    PlaybackStream stream(tone);
    const auto out = render(stream, seconds(5.0), 512, speed, false);

    // Rounded up to whole 10 ms hops.
    CHECK(static_cast<double>(out.size()) == Catch::Approx(2.0 / speed * kSampleRate).margin(882));

    // Away from the very ends: 0.5 / sqrt(2) RMS, and 220 upward zero
    // crossings a second.
    const auto middle = std::span<const float>(out).subspan(seconds(0.2), seconds(0.5));
    CHECK(rms(middle) == Catch::Approx(0.5 / std::numbers::sqrt2).margin(0.02));
    int crossings = 0;
    for (std::size_t i = 1; i < middle.size(); ++i) {
      crossings += middle[i - 1] < 0.0f && middle[i] >= 0.0f ? 1 : 0;
    }
    CHECK(std::abs(crossings - 110) <= 2);
  }
}

TEST_CASE("PlaybackStream keeps stereo channels apart", "[playback_stream]") {
  // Tone on the left, silence on the right.
  const AudioBuffer mono = sine_tone(220.0, seconds(1.0));
  std::vector<float> interleaved(mono.frame_count() * 2, 0.0f);
  for (std::size_t i = 0; i < mono.frame_count(); ++i) {
    interleaved[i * 2] = mono.samples()[i];
  }
  const AudioBuffer stereo(kSampleRate, 2, interleaved);
  PlaybackStream stream(stereo);

  std::vector<float> out(seconds(0.5) * 2);
  REQUIRE(stream.render(out, 1.5, false) == seconds(0.5));

  float left = 0.0f;
  float right = 0.0f;
  for (std::size_t i = 0; i < out.size(); i += 2) {
    left = std::max(left, std::abs(out[i]));
    right = std::max(right, std::abs(out[i + 1]));
  }
  CHECK(left > 0.4f);
  CHECK(right == 0.0f);
}

TEST_CASE("PlaybackStream handles sources shorter than one window", "[playback_stream]") {
  for (const std::size_t frames : {std::size_t{0}, std::size_t{1}, std::size_t{100}}) {
    const AudioBuffer tiny = sine_tone(220.0, frames);
    PlaybackStream stream(tiny);
    CHECK(render(stream, 1000, 64, 0.5, false).size() < 1000);  // ends, without crashing
  }
}

TEST_CASE("PlaybackStream picks up a speed change mid-stream without a gap",
          "[playback_stream]") {
  const auto tone = sine_tone(220.0, seconds(10.0));
  PlaybackStream stream(tone);

  auto out = render(stream, seconds(1.0), 512, 1.0, false);
  const auto after_first = static_cast<double>(stream.position());
  const auto slower = render(stream, seconds(2.0), 512, 0.5, false);
  const auto after_second = static_cast<double>(stream.position());

  const auto window = static_cast<double>(kWindowFrames);
  CHECK(std::abs(after_first - static_cast<double>(seconds(1.0))) < window);
  CHECK(std::abs((after_second - after_first) - static_cast<double>(seconds(1.0))) < window);

  out.insert(out.end(), slower.begin(), slower.end());
  REQUIRE(out.size() == seconds(3.0));
  // A 220 Hz tone only dips near zero for a few frames around each zero
  // crossing; anything longer than 1 ms would be a dropout.
  CHECK(longest_quiet_run(out, 0.05f) < kSampleRate / 1000);
}

TEST_CASE("PlaybackStream loops a section seamlessly", "[playback_stream]") {
  const auto tone = sine_tone(220.0, seconds(10.0));
  const std::size_t loop_start = seconds(2.0);
  const std::size_t loop_end = seconds(4.0);
  PlaybackStream stream(tone);
  stream.set_loop(loop_start, loop_end);

  // Position 0 is outside the loop, so playback jumped to its start.
  CHECK(stream.position() == loop_start);

  std::vector<float> out;
  std::vector<float> chunk(512);
  while (out.size() < seconds(20.0)) {
    REQUIRE(stream.render(chunk, 1.0, false) == chunk.size());
    out.insert(out.end(), chunk.begin(), chunk.end());
    const std::size_t pos = stream.position();
    REQUIRE(pos >= loop_start);
    REQUIRE(pos < loop_end);
  }

  // The first frame after a seek has zero window weight, so a sample or two
  // of silence at the very start is expected; the wraps must not add more.
  CHECK(longest_quiet_run(out, 0.05f) < seconds(0.005));
}

TEST_CASE("PlaybackStream clamps a loop shorter than one window", "[playback_stream]") {
  const auto tone = sine_tone(220.0, seconds(1.0));
  PlaybackStream stream(tone);
  stream.set_loop(1000, 1100);

  const auto out = render(stream, seconds(0.5), 512, 0.7, false);

  CHECK(out.size() == seconds(0.5));
  CHECK(stream.position() >= 1000);
  CHECK(stream.position() < 1100);
}

TEST_CASE("PlaybackStream seek moves the position", "[playback_stream]") {
  const auto tone = sine_tone(220.0, seconds(10.0));
  PlaybackStream stream(tone);
  render(stream, seconds(1.0), 512, 1.0, false);

  stream.seek(seconds(6.0));
  CHECK(stream.position() == seconds(6.0));

  render(stream, seconds(1.0), 512, 1.0, false);
  CHECK(std::abs(static_cast<double>(stream.position()) - static_cast<double>(seconds(7.0))) <
        static_cast<double>(kWindowFrames));
}

TEST_CASE("PlaybackStream ends when the song does, unless looping", "[playback_stream]") {
  const auto tone = sine_tone(220.0, seconds(1.0));
  PlaybackStream stream(tone);

  const auto out = render(stream, seconds(5.0), 512, 1.0, false);

  // Rendering stops within a hop of the end.
  CHECK(out.size() >= seconds(1.0));
  CHECK(out.size() < seconds(1.0) + kWindowFrames);
  CHECK(stream.position() == seconds(1.0));
}

TEST_CASE("PlaybackStream clicks land on the beats at any speed", "[playback_stream]") {
  const AudioBuffer silence(kSampleRate, 1, std::vector<float>(seconds(12.0), 0.0f));
  const auto beats = beats_every_half_second(0.25, 12.0);

  for (const double speed : {0.75, 1.25}) {
    PlaybackStream stream(silence);
    stream.set_beats(beats);

    const auto out = render(stream, seconds(20.0), 512, speed, true);
    const auto onsets = click_onsets(out);

    REQUIRE(onsets.size() == beats.size());
    for (std::size_t i = 0; i < beats.size(); ++i) {
      const double expected = beats[i] / speed * kSampleRate;
      CHECK(std::abs(static_cast<double>(onsets[i]) - expected) <= kTwoMs);
    }
  }
}

TEST_CASE("PlaybackStream clicks stay on the beats across loop wraps", "[playback_stream]") {
  const AudioBuffer silence(kSampleRate, 1, std::vector<float>(seconds(10.0), 0.0f));
  const auto beats = beats_every_half_second(0.25, 10.0);
  const double loop_start = 2.0;
  const double loop_end = 4.0;

  for (const double speed : {0.75, 1.25}) {
    PlaybackStream stream(silence);
    stream.set_beats(beats);
    stream.set_loop(seconds(loop_start), seconds(loop_end));

    const auto out = render(stream, seconds(12.0), 512, speed, true);
    const auto onsets = click_onsets(out);

    // Output time of each beat inside the loop, pass after pass.
    std::vector<double> expected;
    for (int pass = 0;; ++pass) {
      const double pass_start = pass * (loop_end - loop_start);
      if (pass_start / speed >= 12.0) {
        break;
      }
      for (const double beat : beats_every_half_second(2.25, loop_end)) {
        const double t = (pass_start + beat - loop_start) / speed;
        if (t < 12.0) {
          expected.push_back(t * kSampleRate);
        }
      }
    }

    REQUIRE(onsets.size() == expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
      CHECK(std::abs(static_cast<double>(onsets[i]) - expected[i]) <= kTwoMs);
    }
  }
}

TEST_CASE("PlaybackStream output doesn't depend on render chunk size", "[playback_stream]") {
  const auto tone = sine_tone(220.0, seconds(4.0));
  const auto beats = beats_every_half_second(0.25, 4.0);

  PlaybackStream reference_stream(tone);
  reference_stream.set_beats(beats);
  const auto reference = render(reference_stream, seconds(3.0), seconds(3.0), 0.8, true);
  REQUIRE(reference.size() == seconds(3.0));

  for (const std::size_t chunk : {std::size_t{1}, std::size_t{37}, std::size_t{512},
                                  std::size_t{4096}}) {
    PlaybackStream stream(tone);
    stream.set_beats(beats);
    CHECK(render(stream, seconds(3.0), chunk, 0.8, true) == reference);
  }
}

namespace {

// Beats every 0.5 s from 0.5 s to 9.5 s.
std::vector<double> half_second_beats() {
  std::vector<double> beats;
  for (double t = 0.5; t < 9.9; t += 0.5) {
    beats.push_back(t);
  }
  return beats;
}

}  // namespace

TEST_CASE("PlaybackStream counts in four clicks that lead into the next beat",
          "[playback_stream]") {
  const AudioBuffer silence(kSampleRate, 1, std::vector<float>(seconds(10.0), 0.0f));
  const auto beats = half_second_beats();

  for (const double speed : {1.0, 0.75}) {
    PlaybackStream stream(silence);
    stream.set_beats(beats);
    stream.seek(seconds(1.0));  // on a beat
    stream.start_count_in(4, speed);

    // Metronome on, so the beat the count-in leads into clicks too.
    const auto out = render(stream, seconds(4.0), 512, speed, true);
    const auto onsets = click_onsets(out);
    REQUIRE(onsets.size() >= 6);
    const double interval = 0.5 / speed * kSampleRate;
    for (std::size_t k = 0; k < 6; ++k) {
      CHECK(std::abs(static_cast<double>(onsets[k]) - static_cast<double>(k) * interval) <= kTwoMs);
    }
  }
}

TEST_CASE("PlaybackStream count-in plays the audio before an off-beat position as a pickup",
          "[playback_stream]") {
  const AudioBuffer tone = sine_tone(220.0, seconds(10.0));
  PlaybackStream stream(tone);
  stream.set_beats(half_second_beats());
  stream.seek(seconds(1.25));  // halfway between the beats at 1.0 and 1.5
  stream.start_count_in(4, 1.0);

  // The beat at 1.5 s lands 2 s in, so the song starts 0.25 s before that.
  const auto out = render(stream, seconds(2.5), 512, 1.0, false);
  const std::span<const float> samples(out);
  CHECK(rms(samples.subspan(seconds(1.55), seconds(0.15))) < 1e-6);  // after the 4th click, before the song
  CHECK(rms(samples.subspan(seconds(1.80), seconds(0.15))) > 0.2);   // the pickup
}

TEST_CASE("PlaybackStream count-in does nothing without beats", "[playback_stream]") {
  const AudioBuffer tone = sine_tone(220.0, seconds(4.0));
  PlaybackStream with(tone);
  PlaybackStream without(tone);
  with.start_count_in(4, 1.0);

  CHECK(render(with, seconds(1.0), 512, 1.0, false) ==
        render(without, seconds(1.0), 512, 1.0, false));
}

TEST_CASE("PlaybackStream seek cancels a count-in", "[playback_stream]") {
  const AudioBuffer tone = sine_tone(220.0, seconds(10.0));
  PlaybackStream counted(tone);
  PlaybackStream plain(tone);
  counted.set_beats(half_second_beats());
  plain.set_beats(half_second_beats());

  counted.start_count_in(4, 1.0);
  counted.seek(seconds(2.0));
  plain.seek(seconds(2.0));

  CHECK(render(counted, seconds(1.0), 512, 1.0, false) ==
        render(plain, seconds(1.0), 512, 1.0, false));
}

namespace {

// Renders like render() above, but returns the frames rendered_beats()
// reported, made absolute.
std::vector<std::size_t> rendered_beat_frames(PlaybackStream& stream, std::size_t frames,
                                              double speed, bool metronome,
                                              std::vector<float>* out = nullptr) {
  std::vector<float> buffer(frames, 0.0f);
  std::vector<std::size_t> beat_frames;
  for (std::size_t done = 0; done < frames; done += 512) {
    const std::size_t n = std::min<std::size_t>(512, frames - done);
    stream.render(std::span(buffer).subspan(done, n), speed, metronome);
    for (const std::size_t frame : stream.rendered_beats()) {
      beat_frames.push_back(done + frame);
    }
  }
  if (out != nullptr) {
    *out = std::move(buffer);
  }
  return beat_frames;
}

void check_beats_match_clicks(PlaybackStream& clicked, PlaybackStream& silent, std::size_t frames,
                              double speed) {
  std::vector<float> out;
  const auto with_metronome = rendered_beat_frames(clicked, frames, speed, true, &out);
  const auto onsets = click_onsets(out);

  // click_onsets() finds the first nonzero sample, and the click's first
  // sample is 0, so it reads one frame late.
  REQUIRE(with_metronome.size() == onsets.size());
  for (std::size_t i = 0; i < onsets.size(); ++i) {
    CHECK(onsets[i] - with_metronome[i] <= 1);
  }
  // The beats are reported the same with the metronome off.
  CHECK(rendered_beat_frames(silent, frames, speed, false) == with_metronome);
}

}  // namespace

TEST_CASE("PlaybackStream reports each beat at the frame its click starts", "[playback_stream]") {
  const AudioBuffer silence(kSampleRate, 1, std::vector<float>(seconds(10.0), 0.0f));
  const auto beats = beats_every_half_second(0.25, 10.0);

  SECTION("at any speed") {
    for (const double speed : {1.0, 0.75}) {
      PlaybackStream clicked(silence);
      PlaybackStream silent(silence);
      clicked.set_beats(beats);
      silent.set_beats(beats);
      check_beats_match_clicks(clicked, silent, seconds(8.0), speed);
    }
  }

  SECTION("across loop wraps") {
    PlaybackStream clicked(silence);
    PlaybackStream silent(silence);
    for (PlaybackStream* stream : {&clicked, &silent}) {
      stream->set_beats(beats);
      stream->set_loop(seconds(2.0), seconds(4.0));
    }
    check_beats_match_clicks(clicked, silent, seconds(9.0), 1.25);
  }

  SECTION("through a count-in, without doubling a long intro's beats") {
    PlaybackStream clicked(silence);
    PlaybackStream silent(silence);
    for (PlaybackStream* stream : {&clicked, &silent}) {
      stream->set_beats(beats);
      stream->seek(seconds(4.25));  // on a beat, with a long "intro" before it
      stream->start_count_in(4, 1.0);
    }
    // Clicks and beats are 0.5 s apart all the way through: 4 count-in
    // clicks, then the song's beats.
    std::vector<float> out;
    const auto frames = rendered_beat_frames(clicked, seconds(4.0), 1.0, true, &out);
    REQUIRE(frames.size() == 8);
    for (std::size_t k = 0; k < frames.size(); ++k) {
      CHECK(std::abs(static_cast<double>(frames[k]) - static_cast<double>(k * seconds(0.5))) <=
            kTwoMs);
    }
    CHECK(rendered_beat_frames(silent, seconds(4.0), 1.0, false) == frames);
  }
}
