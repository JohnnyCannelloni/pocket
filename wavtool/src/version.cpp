#include "wavtool/version.hpp"

namespace wavtool {

std::string_view version() noexcept {
  // A string literal has static storage duration, so a view of it is valid for
  // the whole program -- there is no owner that can outlive the view. This is
  // exactly the case where returning a string_view is safe; returning one that
  // views a local std::string would be a dangling-view bug.
  return "wavtool 0.1.0";
}

}  // namespace wavtool
