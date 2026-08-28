#include <catch2/catch_test_macros.hpp>

#include <array>

#include "pocket/midi_message.hpp"

using pocket::NoteEventType;
using pocket::parse_midi_message;

TEST_CASE("parse_midi_message decodes a note-on", "[midi]") {
  const std::array<unsigned char, 3> bytes{0x90, 60, 100};

  const auto event = parse_midi_message(bytes);

  REQUIRE(event.has_value());
  CHECK(event->type == NoteEventType::NoteOn);
  CHECK(event->channel == 0);
  CHECK(event->note == 60);
  CHECK(event->velocity == 100);
}

TEST_CASE("parse_midi_message decodes a note-off", "[midi]") {
  const std::array<unsigned char, 3> bytes{0x80, 64, 40};

  const auto event = parse_midi_message(bytes);

  REQUIRE(event.has_value());
  CHECK(event->type == NoteEventType::NoteOff);
  CHECK(event->note == 64);
  CHECK(event->velocity == 40);
}

TEST_CASE("parse_midi_message treats a velocity-0 note-on as a note-off", "[midi]") {
  const std::array<unsigned char, 3> bytes{0x90, 60, 0};

  const auto event = parse_midi_message(bytes);

  REQUIRE(event.has_value());
  CHECK(event->type == NoteEventType::NoteOff);
}

TEST_CASE("parse_midi_message decodes the channel from the low nibble", "[midi]") {
  const std::array<unsigned char, 3> bytes{0x95, 60, 100};  // note-on, channel 5

  const auto event = parse_midi_message(bytes);

  REQUIRE(event.has_value());
  CHECK(event->channel == 5);
}

TEST_CASE("parse_midi_message ignores non-note channel-voice messages", "[midi]") {
  const std::array<unsigned char, 3> control_change{0xB0, 7, 127};
  const std::array<unsigned char, 3> pitch_bend{0xE0, 0, 64};

  CHECK_FALSE(parse_midi_message(control_change).has_value());
  CHECK_FALSE(parse_midi_message(pitch_bend).has_value());
}

TEST_CASE("parse_midi_message ignores system messages", "[midi]") {
  const std::array<unsigned char, 3> bytes{0xF0, 0x7E, 0x00};  // sysex start

  CHECK_FALSE(parse_midi_message(bytes).has_value());
}

TEST_CASE("parse_midi_message rejects a message that isn't 3 bytes", "[midi]") {
  const std::array<unsigned char, 2> too_short{0x90, 60};
  const std::array<unsigned char, 4> too_long{0x90, 60, 100, 0};

  CHECK_FALSE(parse_midi_message(too_short).has_value());
  CHECK_FALSE(parse_midi_message(too_long).has_value());
  CHECK_FALSE(parse_midi_message({}).has_value());
}

TEST_CASE("parse_midi_message rejects a data byte with the high bit set", "[midi]") {
  const std::array<unsigned char, 3> bad_note{0x90, 0x80, 100};
  const std::array<unsigned char, 3> bad_velocity{0x90, 60, 0x80};

  CHECK_FALSE(parse_midi_message(bad_note).has_value());
  CHECK_FALSE(parse_midi_message(bad_velocity).has_value());
}
