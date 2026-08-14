#pragma once

#include <optional>

#include "pocket/audio_buffer.hpp"

namespace pocket {

// Plays an AudioBuffer once through the system's default output device.
//
// This is the one class so far where Rule of 0 doesn't apply: it owns a
// real OS resource (an open audio device), not just memory a container
// already manages. A default copy would double-own the device, and writing
// our own destructor suppresses the compiler-generated move anyway -- so
// the move constructor/assignment below are hand-written on purpose. Rule
// of 5, not Rule of 0, because the resource actually needs it.
class Player {
 public:
  // Construction can fail (no output device, unsupported format). Returns
  // nullopt rather than a ParseError -- a device failure isn't a WAV
  // parsing problem, and generalizing Result<T> to carry a second error
  // type isn't worth it for the one call site that would use it.
  [[nodiscard]] static std::optional<Player> create(const AudioBuffer& buffer);

  ~Player();

  Player(const Player&) = delete;
  Player& operator=(const Player&) = delete;
  Player(Player&& other) noexcept;
  Player& operator=(Player&& other) noexcept;

  void start();
  [[nodiscard]] bool finished() const noexcept;

 private:
  struct Impl;  // hides ma_device -- miniaudio.h is ~30k lines and has no
                // business leaking into every translation unit that just
                // wants to play a buffer.
  explicit Player(Impl* impl) noexcept : impl_(impl) {}

  Impl* impl_;
};

}  // namespace pocket
