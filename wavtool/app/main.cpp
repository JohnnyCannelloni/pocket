#include <charconv>
#include <cstddef>
#include <iostream>
#include <optional>
#include <ostream>
#include <span>
#include <string_view>
#include <utility>

#include "wavtool/audio_buffer.hpp"
#include "wavtool/audio_ops.hpp"
#include "wavtool/error.hpp"
#include "wavtool/io.hpp"
#include "wavtool/version.hpp"
#include "wavtool/wav.hpp"
#include "wavtool/wav_writer.hpp"

namespace {

// Exit-code convention for the whole tool:
//   0  success
//   1  runtime failure (missing file, unsupported format, write error)
//   2  usage error (unknown or missing command, wrong argument count)
constexpr int kOk = 0;
constexpr int kRuntimeError = 1;
constexpr int kUsageError = 2;

void print_usage(std::ostream& out) {
  out << "usage: wavtool <command> [args]\n"
         "\n"
         "commands:\n"
         "  info <in.wav>                            print format and duration\n"
         "  gain <in.wav> <out.wav> <factor>         scale all samples\n"
         "  mono <in.wav> <out.wav>                  downmix to one channel\n"
         "  trim <in.wav> <out.wav> <start> <end>    cut [start, end) seconds\n"
         "\n"
         "  --version                                print version and exit\n"
         "  --help                                   print this message\n";
}

std::optional<double> parse_double(std::string_view text) {
  double value = 0;
  const char* begin = text.data();
  const char* end = text.data() + text.size();
  const auto parse_result = std::from_chars(begin, end, value);
  if (parse_result.ec != std::errc{} || parse_result.ptr != end) {
    return std::nullopt;
  }
  return value;
}

// Reads and parses in_path, printing the reason and returning nullopt on
// failure. Shared by every subcommand that needs an AudioBuffer to work with.
std::optional<wavtool::AudioBuffer> load(std::string_view in_path) {
  auto bytes = wavtool::read_file(in_path);
  if (!bytes.ok()) {
    std::cerr << "wavtool: " << in_path << ": " << wavtool::to_string(bytes.error()) << '\n';
    return std::nullopt;
  }
  auto audio = wavtool::parse_wav(bytes.value());
  if (!audio.ok()) {
    std::cerr << "wavtool: " << in_path << ": " << wavtool::to_string(audio.error()) << '\n';
    return std::nullopt;
  }
  return std::move(audio).value();
}

bool save(const wavtool::AudioBuffer& buffer, std::string_view out_path) {
  const auto bytes = wavtool::encode_wav(buffer);
  const auto result = wavtool::write_file(out_path, bytes);
  if (!result.ok()) {
    std::cerr << "wavtool: " << out_path << ": " << wavtool::to_string(result.error()) << '\n';
    return false;
  }
  return true;
}

int run_info(std::span<char*> args) {
  if (args.size() != 1) {
    print_usage(std::cerr);
    return kUsageError;
  }
  const auto buffer = load(args[0]);
  if (!buffer) {
    return kRuntimeError;
  }

  const double duration_s =
      static_cast<double>(buffer->frame_count()) / static_cast<double>(buffer->sample_rate());
  std::cout << "sample rate: " << buffer->sample_rate() << " Hz\n"
            << "channels:    " << buffer->channel_count() << '\n'
            << "bit depth:   16-bit PCM\n"
            << "frames:      " << buffer->frame_count() << '\n'
            << "duration:    " << duration_s << " s\n";
  return kOk;
}

int run_gain(std::span<char*> args) {
  if (args.size() != 3) {
    print_usage(std::cerr);
    return kUsageError;
  }
  const auto factor = parse_double(args[2]);
  if (!factor) {
    std::cerr << "wavtool: gain: '" << args[2] << "' is not a number\n";
    return kUsageError;
  }
  const auto buffer = load(args[0]);
  if (!buffer) {
    return kRuntimeError;
  }
  const auto out = wavtool::apply_gain(*buffer, *factor);
  return save(out, args[1]) ? kOk : kRuntimeError;
}

int run_mono(std::span<char*> args) {
  if (args.size() != 2) {
    print_usage(std::cerr);
    return kUsageError;
  }
  const auto buffer = load(args[0]);
  if (!buffer) {
    return kRuntimeError;
  }
  const auto out = wavtool::to_mono(*buffer);
  return save(out, args[1]) ? kOk : kRuntimeError;
}

int run_trim(std::span<char*> args) {
  if (args.size() != 4) {
    print_usage(std::cerr);
    return kUsageError;
  }
  const auto start_s = parse_double(args[2]);
  const auto end_s = parse_double(args[3]);
  if (!start_s || !end_s) {
    std::cerr << "wavtool: trim: start/end must be numbers\n";
    return kUsageError;
  }
  const auto buffer = load(args[0]);
  if (!buffer) {
    return kRuntimeError;
  }

  const double sample_rate = static_cast<double>(buffer->sample_rate());
  const double frame_count = static_cast<double>(buffer->frame_count());
  const double start_frame_d = *start_s * sample_rate;
  const double end_frame_d = *end_s * sample_rate;

  if (*start_s < 0 || *end_s < *start_s || start_frame_d > frame_count ||
      end_frame_d > frame_count) {
    std::cerr << "wavtool: trim: [" << *start_s << ", " << *end_s << ") is out of range for a "
              << (frame_count / sample_rate) << "s file\n";
    return kUsageError;
  }

  const auto out = wavtool::trim(*buffer, static_cast<std::size_t>(start_frame_d),
                                  static_cast<std::size_t>(end_frame_d));
  return save(out, args[1]) ? kOk : kRuntimeError;
}

}  // namespace

int main(int argc, char** argv) {
  // A span over argv gives us .size() and bounds-checked indexing under ASan,
  // instead of carrying argc around by hand and hoping we compare it correctly.
  const std::span<char*> args(argv, static_cast<std::size_t>(argc));

  if (args.size() < 2) {
    print_usage(std::cerr);
    return kUsageError;
  }

  const std::string_view command(args[1]);
  const std::span<char*> rest = args.subspan(2);

  if (command == "--version") {
    std::cout << wavtool::version() << '\n';
    return kOk;
  }

  if (command == "--help") {
    // Asked-for help goes to stdout and succeeds; help printed *because you got
    // it wrong* goes to stderr and fails. That distinction is what lets
    // `wavtool --help | less` work while still failing a script on a typo.
    print_usage(std::cout);
    return kOk;
  }

  if (command == "info") {
    return run_info(rest);
  }
  if (command == "gain") {
    return run_gain(rest);
  }
  if (command == "mono") {
    return run_mono(rest);
  }
  if (command == "trim") {
    return run_trim(rest);
  }

  std::cerr << "wavtool: unknown command '" << command << "'\n\n";
  print_usage(std::cerr);
  return kUsageError;
}
