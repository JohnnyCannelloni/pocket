#include "pocket/midi_message.hpp"

namespace pocket {

namespace {

constexpr unsigned char kStatusKindMask = 0xF0;
constexpr unsigned char kChannelMask = 0x0F;
constexpr unsigned char kNoteOffKind = 0x80;
constexpr unsigned char kNoteOnKind = 0x90;

// MIDI data bytes always have the high bit clear; a byte with it set in a
// data position means this isn't the 3-byte message we think it is (e.g. a
// new status byte arrived before the previous message's data did).
bool is_data_byte(unsigned char byte) { return (byte & 0x80) == 0; }

}  // namespace

std::optional<NoteEvent> parse_midi_message(std::span<const unsigned char> bytes) {
  if (bytes.size() != 3 || !is_data_byte(bytes[1]) || !is_data_byte(bytes[2])) {
    return std::nullopt;
  }

  const unsigned char kind = bytes[0] & kStatusKindMask;
  if (kind != kNoteOnKind && kind != kNoteOffKind) {
    return std::nullopt;  // not a note message -- CC, pitch bend, sysex, ...
  }

  NoteEvent event{};
  event.channel = static_cast<std::uint8_t>(bytes[0] & kChannelMask);
  event.note = bytes[1];
  event.velocity = bytes[2];
  // A note-on with velocity 0 is a note-off in disguise, a MIDI convention
  // that lets a device send running-status note-offs without a new status
  // byte -- fold it in here so callers only ever see one kind of "off".
  event.type =
      (kind == kNoteOnKind && event.velocity != 0) ? NoteEventType::NoteOn : NoteEventType::NoteOff;
  return event;
}

}  // namespace pocket
