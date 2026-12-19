#pragma once

#include <cstddef>
#include <optional>
#include <span>

#include "pocket/audio_buffer.hpp"

namespace pocket {

// Plays an AudioBuffer through the system's default output device,
// time-stretched live (see playback_stream.hpp): speed, metronome and loop
// can all change while it plays, without re-rendering or restarting.
//
// The setters below are lock-free and meant for the UI thread; the audio
// callback picks each change up at its next block (a few ms).
//
// Rule of 5, not Rule of 0: this owns a real OS resource (an open audio
// device), so copy is deleted and move is hand-written.
class Player {
 public:
  // `source` must outlive the Player. `beat_seconds` (source time, e.g. from
  // track_beats) is copied and drives the metronome; pass an empty span for
  // none. Construction can fail (no output device). Returns nullopt rather
  // than a ParseError -- a device failure isn't a parsing problem.
  [[nodiscard]] static std::optional<Player> create(const AudioBuffer& source,
                                                    std::span<const double> beat_seconds);

  ~Player();

  Player(const Player&) = delete;
  Player& operator=(const Player&) = delete;
  Player(Player&& other) noexcept;
  Player& operator=(Player&& other) noexcept;

  void start();

  // Stops the device without resetting playback position: the position
  // lives in Impl, not the device, so resume() continues from exactly where
  // pause() left off.
  void pause();
  void resume();

  // Rewinds to the beginning -- or to the loop start while a loop is set --
  // without changing whether the device is running.
  void restart();

  // Plays `beats` count-in clicks before playback continues (see
  // PlaybackStream::start_count_in). Call it before start() or resume().
  void count_in(std::size_t beats);

  // Pitch-preserving playback speed, 1 = original. Precondition: speed > 0.
  void set_speed(float speed);

  // Clicks on the beats passed to create(). Off by default.
  void set_metronome(bool on);

  // Loops source frames [start_frame, end_frame); if playback is outside
  // that range it jumps to start_frame. An empty range clears the loop.
  // Frame indices must fit in 32 bits (~27 hours at 44.1 kHz).
  void set_loop(std::size_t start_frame, std::size_t end_frame);
  void clear_loop();

  // True once the song played to its end with no loop set.
  [[nodiscard]] bool finished() const noexcept;

  // Source frame being heard -- an index into the buffer passed to
  // create(), whatever the speed.
  [[nodiscard]] std::size_t position_frames() const noexcept;

 private:
  struct Impl;  // hides ma_device so it doesn't leak into this header
  explicit Player(Impl* impl) noexcept : impl_(impl) {}

  Impl* impl_;
};

}  // namespace pocket
