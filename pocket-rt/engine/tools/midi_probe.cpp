// Lists MIDI input ports, then prints note events for ten seconds. A manual
// test: it needs a real MIDI device plugged in.
#include <charconv>
#include <chrono>
#include <cstddef>
#include <iostream>
#include <ostream>
#include <span>
#include <string_view>
#include <system_error>
#include <thread>

#include "pocket/midi_input.hpp"

int main(int argc, char** argv) {
  const std::span<char*> args(argv, static_cast<std::size_t>(argc));

  const auto ports = pocket::MidiInput::list_ports();
  if (ports.empty()) {
    std::cout << "no MIDI input ports found\n";
    return 0;
  }

  std::cout << "available MIDI input ports:\n";
  for (std::size_t i = 0; i < ports.size(); ++i) {
    std::cout << "  [" << i << "] " << ports[i] << '\n';
  }

  unsigned int port_number = 0;
  if (args.size() >= 2) {
    const std::string_view text = args[1];
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), port_number);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size()) {
      std::cerr << "'" << text << "' is not a port number\n";
      return 2;
    }
  }

  auto midi = pocket::MidiInput::open(port_number);
  if (!midi) {
    std::cerr << "could not open MIDI port " << port_number << '\n';
    return 1;
  }

  constexpr auto kListenDuration = std::chrono::seconds(10);
  std::cout << "listening on port " << port_number << " for " << kListenDuration.count()
            << "s -- play some notes...\n";

  const auto deadline = std::chrono::steady_clock::now() + kListenDuration;
  while (std::chrono::steady_clock::now() < deadline) {
    for (const auto& timestamped : midi->poll()) {
      const auto& event = timestamped.event;
      std::cout << (event.type == pocket::NoteEventType::NoteOn ? "note-on " : "note-off ")
                << "channel=" << static_cast<int>(event.channel)
                << " note=" << static_cast<int>(event.note)
                << " velocity=" << static_cast<int>(event.velocity) << '\n';
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }

  return 0;
}
