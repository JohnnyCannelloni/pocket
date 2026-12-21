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

  // Runs on RtMidi's own capture thread -- never the main thread, never the
  // audio callback. Kept short: parse the bytes, timestamp, lock, push. No
  // allocation happens under the lock, but this thread has no real-time
  // deadline to protect anyway (see the class comment).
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
    return MidiInput(impl.release());
  } catch (const RtMidiError&) {
    return std::nullopt;
  }
}

MidiInput::~MidiInput() { delete impl_; }

MidiInput::MidiInput(MidiInput&& other) noexcept : impl_(other.impl_) { other.impl_ = nullptr; }

MidiInput& MidiInput::operator=(MidiInput&& other) noexcept {
  if (this != &other) {
    delete impl_;
    impl_ = other.impl_;
    other.impl_ = nullptr;
  }
  return *this;
}

std::vector<TimestampedNoteEvent> MidiInput::poll() {
  const std::lock_guard<std::mutex> lock(impl_->mutex);
  return std::exchange(impl_->pending, {});
}

}  // namespace pocket
