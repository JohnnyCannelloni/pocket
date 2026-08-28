#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "pocket/midi_message.hpp"

namespace pocket {

// A captured note event plus the local time it arrived -- later compared
// against the song's beat grid to score timing.
struct TimestampedNoteEvent {
  NoteEvent event;
  std::chrono::steady_clock::time_point timestamp;
};

// Captures note-on/note-off events from one hardware MIDI input port.
//
// RtMidi delivers messages on a callback thread it owns internally, separate
// from both the main thread and the hard-real-time audio callback in
// player.cpp. That callback stashes parsed events behind a mutex; poll()
// (called from the main/analysis thread, never the audio thread) drains
// them. A plain mutex is deliberate, not a placeholder: nothing consumes
// these events under real timing pressure yet, so the lock-free SPSC ring
// buffer the design calls for eventually would be machinery with no reason
// to exist yet. Revisit once there's a real analysis-thread consumer.
//
// Rule of 5, not Rule of 0: owns a real OS MIDI port, same reasoning as
// Player owning an ma_device.
class MidiInput {
 public:
  // Port names as reported by the system, indexed by port number -- pass an
  // index to open(). Empty if no MIDI backend is available on this machine.
  [[nodiscard]] static std::vector<std::string> list_ports();

  // Returns nullopt if no MIDI backend is available or port_number is out of
  // range -- never throws, so a missing MIDI device is just an empty result,
  // not a crash.
  [[nodiscard]] static std::optional<MidiInput> open(unsigned int port_number);

  ~MidiInput();

  MidiInput(const MidiInput&) = delete;
  MidiInput& operator=(const MidiInput&) = delete;
  MidiInput(MidiInput&& other) noexcept;
  MidiInput& operator=(MidiInput&& other) noexcept;

  // Drains and returns every event captured since the last call.
  [[nodiscard]] std::vector<TimestampedNoteEvent> poll();

 private:
  struct Impl;  // hides RtMidiIn so it doesn't leak into this header
  explicit MidiInput(Impl* impl) noexcept : impl_(impl) {}

  Impl* impl_;
};

}  // namespace pocket
