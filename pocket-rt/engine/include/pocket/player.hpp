#pragma once

#include <cstddef>
#include <optional>

#include "pocket/audio_buffer.hpp"

namespace pocket {

// Plays an AudioBuffer through the system's default output device, with
// pause/resume and restart-from-the-beginning for a practice tool that
// replays the same passage rather than just playing through once.
//
// Rule of 5, not Rule of 0: this owns a real OS resource (an open audio
// device), so copy is deleted and move is hand-written.
class Player {
 public:
  // Construction can fail (no output device). Returns nullopt rather than
  // a ParseError -- a device failure isn't a WAV parsing problem.
  [[nodiscard]] static std::optional<Player> create(const AudioBuffer& buffer);

  ~Player();

  Player(const Player&) = delete;
  Player& operator=(const Player&) = delete;
  Player(Player&& other) noexcept;
  Player& operator=(Player&& other) noexcept;

  void start();

  // Stops the device without resetting playback position: the cursor lives
  // in Impl, not the device, so resume() continues from exactly where
  // pause() left off.
  void pause();
  void resume();

  // Rewinds to the beginning without changing whether the device is
  // running -- call it mid-playback to loop a passage, or while paused to
  // have the next resume() start over. Useful for a practice tool repeating
  // the same section rather than playing straight through once.
  void restart();

  [[nodiscard]] bool finished() const noexcept;
  [[nodiscard]] std::size_t position_frames() const noexcept;

 private:
  struct Impl;  // hides ma_device so it doesn't leak into this header
  explicit Player(Impl* impl) noexcept : impl_(impl) {}

  Impl* impl_;
};

}  // namespace pocket
