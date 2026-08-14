#pragma once

#include <string_view>

namespace pocket {

// Deliberately trivial, same reasoning as wavtool's version() -- exists so
// pocketlib has a real symbol and the link paths (app, tests) are genuinely
// exercised before any real engine code lands.
[[nodiscard]] std::string_view version() noexcept;

}  // namespace pocket
