#pragma once

#include <optional>

#include "pocket/audio_buffer.hpp"

namespace pocket {

// Plays an AudioBuffer once through the system's default output device.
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
  [[nodiscard]] bool finished() const noexcept;

 private:
  struct Impl;  // hides ma_device so it doesn't leak into this header
  explicit Player(Impl* impl) noexcept : impl_(impl) {}

  Impl* impl_;
};

}  // namespace pocket
