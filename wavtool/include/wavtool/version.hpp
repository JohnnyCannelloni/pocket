#pragma once

#include <string_view>

namespace wavtool {

// Deliberately trivial. This exists so wavlib has a real symbol, which makes the
// app-links-lib and test-links-lib paths genuinely exercised before any audio
// code lands. It gets deleted or replaced the moment something real needs it.
[[nodiscard]] std::string_view version() noexcept;

}  // namespace wavtool
