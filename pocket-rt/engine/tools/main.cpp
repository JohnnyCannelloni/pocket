// Plays a file from the command line, without the GUI.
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
#include <vector>

#include "pocket/audio_buffer.hpp"
#include "pocket/audio_file.hpp"
#include "pocket/error.hpp"
#include "pocket/io.hpp"
#include "pocket/player.hpp"
#include "pocket/tempo.hpp"

namespace {

std::optional<pocket::AudioBuffer> load(std::string_view path) {
  auto bytes = pocket::read_file(path);
  if (!bytes.ok()) {
    std::cerr << "pocket_engine_cli: " << path << ": " << pocket::to_string(bytes.error()) << '\n';
    return std::nullopt;
  }
  auto audio = pocket::parse_audio_file(bytes.value(), path);
  if (!audio.ok()) {
    std::cerr << "pocket_engine_cli: " << path << ": " << pocket::to_string(audio.error()) << '\n';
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
    std::cerr << "usage: pocket_engine_cli <file.wav|file.mp3> [bpm] [speed]\n";
    return 2;
  }

  const auto buffer = load(args[1]);
  if (!buffer) {
    return 1;
  }

  const auto grid = pocket::track_beats(*buffer);
  if (grid) {
    std::cout << "tracked beats: " << grid->beat_seconds.size() << " beats, " << grid->bpm
              << " BPM (median), first beat at " << grid->beat_seconds.front() << " s\n";
  } else {
    std::cout << "tracked beats: none (too short or no clear pulse)\n";
  }

  // With a bpm, clicks on a fixed grid from the start of the file.
  std::vector<double> clicks;
  if (args.size() >= 3) {
    const auto bpm = parse_double(args[2]);
    if (!bpm || *bpm <= 0) {
      std::cerr << "pocket_engine_cli: '" << args[2] << "' is not a positive bpm\n";
      return 2;
    }
    const double duration = static_cast<double>(buffer->frame_count()) / buffer->sample_rate();
    for (int beat = 0; beat * 60.0 / *bpm < duration; ++beat) {
      clicks.push_back(beat * 60.0 / *bpm);
    }
  }

  double speed = 1.0;
  if (args.size() == 4) {
    const auto parsed = parse_double(args[3]);
    if (!parsed || *parsed <= 0) {
      std::cerr << "pocket_engine_cli: '" << args[3] << "' is not a positive speed\n";
      return 2;
    }
    speed = *parsed;
  }

  auto player = pocket::Player::create(*buffer, clicks, false);
  if (!player) {
    std::cerr << "pocket_engine_cli: could not open audio output device\n";
    return 1;
  }
  player->set_speed(static_cast<float>(speed));
  player->set_metronome(true);

  std::cout << "playing " << buffer->frame_count() << " frames at " << buffer->sample_rate()
            << " Hz...\n";
  player->start();
  while (!player->finished()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }

  return 0;
}
