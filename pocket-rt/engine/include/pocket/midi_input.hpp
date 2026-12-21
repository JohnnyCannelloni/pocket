#pragma once

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "pocket/midi_message.hpp"

namespace pocket {

// A captured note event plus the local time it arrived.
struct TimestampedNoteEvent {
  NoteEvent event;
  std::chrono::steady_clock::time_point timestamp;
};

// Captures note-on/note-off events from one hardware MIDI input port.
//
// The trainer scores these notes as hits (see Player::frame_at). To check a
// device on its own, use pocket_midi_probe.
//
// RtMidi delivers messages on its own thread; they wait behind a mutex until
// poll() drains them. That's fine because the audio thread is never involved.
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

  MidiInput(MidiInput&&) noexcept;
  MidiInput& operator=(MidiInput&&) noexcept;

  // Drains and returns every event captured since the last call.
  [[nodiscard]] std::vector<TimestampedNoteEvent> poll();

 private:
  struct Impl;  // hides RtMidiIn so it doesn't leak into this header
  explicit MidiInput(std::unique_ptr<Impl> impl);

  std::unique_ptr<Impl> impl_;
};

}  // namespace pocket
