#include "pocket/midi_input.hpp"

#include <memory>
#include <mutex>
#include <utility>

#include <RtMidi.h>

namespace pocket {

struct MidiInput::Impl {
  std::mutex mutex;
  std::vector<TimestampedNoteEvent> pending;
  // Last, so it's destroyed first: that closes the port, and on_message must
  // not run once the mutex and the queue are gone.
  RtMidiIn midi_in;

  // Runs on RtMidi's own thread.
  static void on_message(double /*delta_seconds*/, std::vector<unsigned char>* message,
                          void* user_data) {
    if (message == nullptr) {
      return;
    }
    const auto event = parse_midi_message(*message);
    if (!event) {
      return;
    }
    auto* impl = static_cast<Impl*>(user_data);
    const auto timestamp = std::chrono::steady_clock::now();
    const std::lock_guard<std::mutex> lock(impl->mutex);
    impl->pending.push_back(TimestampedNoteEvent{*event, timestamp});
  }
};

std::vector<std::string> MidiInput::list_ports() {
  std::vector<std::string> names;
  try {
    RtMidiIn probe;
    const unsigned int count = probe.getPortCount();
    names.reserve(count);
    for (unsigned int i = 0; i < count; ++i) {
      names.push_back(probe.getPortName(i));
    }
  } catch (const RtMidiError&) {
    // No compiled MIDI backend, or the query itself failed -- report zero
    // ports rather than letting an RtMidi exception escape the public API.
  }
  return names;
}

std::optional<MidiInput> MidiInput::open(unsigned int port_number) {
  try {
    auto impl = std::make_unique<Impl>();
    if (port_number >= impl->midi_in.getPortCount()) {
      return std::nullopt;
    }
    impl->midi_in.setCallback(&Impl::on_message, impl.get());
    impl->midi_in.openPort(port_number);
    return MidiInput(std::move(impl));
  } catch (const RtMidiError&) {
    return std::nullopt;
  }
}

// Out of line because Impl is only complete here.
MidiInput::MidiInput(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
MidiInput::~MidiInput() = default;
MidiInput::MidiInput(MidiInput&&) noexcept = default;
MidiInput& MidiInput::operator=(MidiInput&&) noexcept = default;

std::vector<TimestampedNoteEvent> MidiInput::poll() {
  const std::lock_guard<std::mutex> lock(impl_->mutex);
  return std::exchange(impl_->pending, {});
}

}  // namespace pocket
