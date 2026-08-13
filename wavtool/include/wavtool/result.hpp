#pragma once

#include <utility>
#include <variant>

#include "wavtool/error.hpp"

namespace wavtool {

// Either a T or the ParseError that explains why there isn't one. Header-only:
// it's a thin, always-inlined wrapper over std::variant, not real logic, so
// there's nothing to put in a .cpp.
template <typename T>
class Result {
 public:
  // Implicit on purpose, so `return value;` and `return ParseError::X;` both
  // work at call sites without an explicit Result{...} wrapper.
  Result(T value) : data_(std::move(value)) {}    // NOLINT(google-explicit-constructor)
  Result(ParseError error) : data_(error) {}      // NOLINT(google-explicit-constructor)

  [[nodiscard]] bool ok() const noexcept { return std::holds_alternative<T>(data_); }
  explicit operator bool() const noexcept { return ok(); }

  // Precondition: ok(). Calling this after a failed result is a programmer
  // error, not a parse failure -- std::get throws std::bad_variant_access,
  // deliberately not folded into ParseError.
  [[nodiscard]] const T& value() const& { return std::get<T>(data_); }
  [[nodiscard]] T& value() & { return std::get<T>(data_); }
  [[nodiscard]] T&& value() && { return std::get<T>(std::move(data_)); }

  // Precondition: !ok(). Same std::get, same contract as value() above --
  // not noexcept, for the same reason.
  [[nodiscard]] ParseError error() const { return std::get<ParseError>(data_); }

 private:
  std::variant<T, ParseError> data_;
};

}  // namespace wavtool
