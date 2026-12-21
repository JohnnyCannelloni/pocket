#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

#include "pocket/audio_buffer.hpp"

namespace pocket {

// Changes a song's speed without changing its pitch, live: speed, loop and
// metronome can all change while it plays.
//
// It uses WSOLA: 20 ms windows of the source are overlapped every 10 ms (one
// hop), and each window is nudged by a few ms to where it best lines up with
// the one before, which avoids clicks and buzzing at the joins.
//
// All allocation happens in the constructor and set_beats(). render(),
// seek(), set_loop(), clear_loop() and position() never allocate, lock, log
// or do I/O, so they are safe to call from the real-time audio thread.
// Not thread-safe: one thread drives it (Player's audio callback does).
class PlaybackStream {
 public:
  // Keeps a pointer to `source`, which must outlive the stream.
  explicit PlaybackStream(const AudioBuffer& source);
  explicit PlaybackStream(const AudioBuffer&& temporary) = delete;

  // Beat times in source seconds (e.g. from track_beats) for the metronome.
  // Copies, so call it before playback starts, not from the audio thread.
  void set_beats(std::span<const double> beat_seconds);

  // Restarts the stretcher at `source_frame` (clamped to the song). With a
  // loop set, a frame outside the loop goes to the loop start instead.
  void seek(std::size_t source_frame);

  // Loops [start_frame, end_frame) in source frames. If playback is outside
  // that range it jumps to start_frame. An empty range clears the loop.
  void set_loop(std::size_t start_frame, std::size_t end_frame);
  void clear_loop();

  // Plays `beats` clicks before the song continues, spaced at the local beat
  // interval played back at `speed`, timed so the next beat lands where the
  // click after the last would. If the position isn't on a beat, the audio
  // leading up to that beat plays in under the last clicks as a pickup.
  // Replaces any count-in already in progress; does nothing without beats.
  void start_count_in(std::size_t beats, double speed);

  // Fills interleaved `out` (frames * channels) at `speed`, mixing clicks on
  // the beats when `metronome` is on. Speed is applied per 10 ms hop, so a
  // change takes effect within one hop. Returns frames written: fewer than
  // requested only at the end of the song when not looping.
  //
  // Precondition: speed > 0.
  std::size_t render(std::span<float> out, double speed, bool metronome);

  // Source frame of the audio about to be heard, i.e. of the next frame
  // render() will write.
  [[nodiscard]] std::size_t position() const;

  // Frames in the last render() call's `out` where a beat or count-in click
  // starts, in order -- whether or not the metronome is on. That's when the
  // beat is heard, so a caller can time a player's hits against it.
  [[nodiscard]] std::span<const std::size_t> rendered_beats() const;

 private:
  bool produce_hop(double speed, bool metronome);
  void mix_count_in(std::span<float> out);
  void note_beat(std::size_t frame);
  [[nodiscard]] std::size_t find_click_start(double hop_start, double speed) const;

  const AudioBuffer* source_;
  std::size_t channels_;
  std::size_t frame_count_;

  // WSOLA geometry, fixed at construction (see playback_stream.cpp).
  std::size_t window_;
  std::size_t hop_;
  std::size_t tolerance_;
  std::size_t max_offset_;

  std::vector<float> hann_;
  std::vector<float> mono_;  // downmix of the source, drives the splice search

  // Overlap-add accumulator for the window being built, frame 0 = the next
  // output frame. Holds the previous windows' tails between hops.
  std::vector<float> accum_;
  std::vector<float> weight_;

  // The ready-to-play hop and how much of it render() has handed out.
  std::vector<float> ready_;
  std::size_t ready_len_ = 0;
  std::size_t ready_pos_ = 0;
  double ready_source_ = 0.0;  // nominal source frame of ready_[0]
  double ready_speed_ = 1.0;
  std::size_t ready_beat_ = 0;  // frame in ready_ where a beat starts, or hop_ for none

  double next_pos_ = 0.0;  // nominal source frame of the next window
  std::size_t prev_offset_ = 0;
  bool first_window_ = true;  // no previous window to splice against

  bool looping_ = false;
  std::size_t loop_start_ = 0;
  std::size_t loop_end_ = 0;

  std::vector<double> beat_frames_;  // sorted, in source frames
  std::vector<float> click_;
  std::size_t click_pos_ = 0;  // == click_.size() when no click is playing

  // Count-in, in output frames since start_count_in(). Silence plays until
  // pre_roll_left_ runs out, then the song; the clicks are mixed over both.
  std::size_t pre_roll_left_ = 0;
  std::size_t count_clicks_left_ = 0;
  double count_elapsed_ = 0.0;
  double next_count_click_ = 0.0;
  double count_interval_ = 0.0;
  std::size_t count_click_pos_ = 0;  // own cursor, so it never fights the metronome's

  // One hop holds at most one beat, so even a large render() call stays well
  // under this; any beyond it are dropped rather than allocated for.
  static constexpr std::size_t kMaxRenderedBeats = 64;
  std::array<std::size_t, kMaxRenderedBeats> rendered_beats_{};
  std::size_t rendered_beat_count_ = 0;
};

}  // namespace pocket
