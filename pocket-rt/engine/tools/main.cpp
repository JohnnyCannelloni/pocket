#include <charconv>
#include <chrono>
#include <cstddef>
#include <iostream>
#include <optional>
#include <ostream>
#include <span>
#include <string_view>
#include <thread>
#include <utility>

#include "pocket/audio_buffer.hpp"
#include "pocket/audio_file.hpp"
#include "pocket/click_track.hpp"
#include "pocket/error.hpp"
#include "pocket/io.hpp"
#include "pocket/player.hpp"
#include "pocket/tempo.hpp"
#include "pocket/wsola.hpp"

namespace {

std::optional<pocket::AudioBuffer> load(std::string_view path) {
  auto bytes = pocket::read_file(path);
  if (!bytes.ok()) {
    std::cerr << "pocket-rt: " << path << ": " << pocket::to_string(bytes.error()) << '\n';
    return std::nullopt;
  }
  auto audio = pocket::parse_audio_file(bytes.value(), path);
  if (!audio.ok()) {
    std::cerr << "pocket-rt: " << path << ": " << pocket::to_string(audio.error()) << '\n';
    return std::nullopt;
  }
  return std::move(audio).value();
}

std::optional<double> parse_double(std::string_view text) {
  double value = 0;
  const char* begin = text.data();
  const char* end = text.data() + text.size();
  const auto parse_result = std::from_chars(begin, end, value);
  if (parse_result.ec != std::errc{} || parse_result.ptr != end) {
    return std::nullopt;
  }
  return value;
}

}  // namespace

int main(int argc, char** argv) {
  const std::span<char*> args(argv, static_cast<std::size_t>(argc));

  if (args.size() < 2 || args.size() > 4) {
    std::cerr << "usage: pocket-rt <file.wav|file.mp3> [bpm] [speed]\n";
    return 2;
  }

  auto buffer = load(args[1]);
  if (!buffer) {
    return 1;
  }

  // Detected from the untouched source, before any click track or speed
  // change is mixed in. Print-only: this is a manual sanity check, not
  // something the rest of the CLI acts on, and detection can be wrong (see
  // pocket/tempo.hpp) -- a human comparing this against a song they know
  // the real tempo of is the only real validation for it.
  if (const auto bpm = pocket::detect_tempo_bpm(*buffer)) {
    std::cout << "detected tempo: " << *bpm << " BPM (estimate, verify by ear)\n";
  } else {
    std::cout << "detected tempo: none (buffer too short or no clear rhythmic pulse)\n";
  }
  if (const auto grid = pocket::track_beats(*buffer)) {
    std::cout << "tracked beats: " << grid->beat_seconds.size() << " beats, " << grid->bpm
              << " BPM (median), first beat at " << grid->beat_seconds.front() << " s\n";
  } else {
    std::cout << "tracked beats: none\n";
  }

  if (args.size() >= 3) {
    const auto bpm = parse_double(args[2]);
    if (!bpm || *bpm <= 0) {
      std::cerr << "pocket-rt: '" << args[2] << "' is not a positive bpm\n";
      return 2;
    }
    buffer = pocket::add_click_track(*buffer, *bpm);
  }

  // Time-stretching runs *after* the click track is mixed in, not before:
  // the click needs to speed up along with the music, not stay independent
  // of it. Stretching the combined buffer keeps both locked together.
  if (args.size() == 4) {
    const auto speed = parse_double(args[3]);
    if (!speed || *speed <= 0) {
      std::cerr << "pocket-rt: '" << args[3] << "' is not a positive speed\n";
      return 2;
    }
    buffer = pocket::wsola_stretch(*buffer, *speed);
  }

  auto player = pocket::Player::create(*buffer, {}, false);
  if (!player) {
    std::cerr << "pocket-rt: could not open audio output device\n";
    return 1;
  }

  std::cout << "playing " << buffer->frame_count() << " frames at " << buffer->sample_rate()
            << " Hz...\n";
  player->start();
  while (!player->finished()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }

  return 0;
}
