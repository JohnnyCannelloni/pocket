#pragma once

#include <cstdint>
#include <optional>
#include <span>

namespace pocket {

enum class NoteEventType { NoteOn, NoteOff };

// A decoded MIDI note-on or note-off. No timestamp here -- that's added by
// whatever is receiving the raw bytes (see MidiInput), not by parsing itself.
struct NoteEvent {
  NoteEventType type;
  std::uint8_t channel;   // 0-15
  std::uint8_t note;      // 0-127, 60 = middle C
  std::uint8_t velocity;  // 0-127; meaningless (always 0) on a NoteOff
};

// Decodes one standard 3-byte MIDI channel-voice message: status byte, then
// two data bytes. Returns nullopt for anything that isn't note-on/note-off
// (control change, pitch bend, sysex, ...) or that doesn't look like a valid
// 3-byte message -- callers ignore what they don't understand rather than
// treating it as an error.
//
// Pure and stateless on purpose: this is the testable half of MIDI input,
// with zero dependency on RtMidi or any hardware. See MidiInput for the half
// that actually opens a port.
[[nodiscard]] std::optional<NoteEvent> parse_midi_message(std::span<const unsigned char> bytes);

}  // namespace pocket
