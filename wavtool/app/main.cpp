#include <iostream>
#include <ostream>
#include <span>
#include <string_view>

#include "wavtool/version.hpp"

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

int not_implemented(std::string_view command) {
  std::cerr << "wavtool: '" << command << "' is not implemented yet\n";
  return kRuntimeError;
}

bool is_known_command(std::string_view command) {
  return command == "info" || command == "gain" || command == "mono" ||
         command == "trim";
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

  if (is_known_command(command)) {
    return not_implemented(command);
  }

  std::cerr << "wavtool: unknown command '" << command << "'\n\n";
  print_usage(std::cerr);
  return kUsageError;
}
