#ifndef CTORWIRE_ERROR_HPP
#define CTORWIRE_ERROR_HPP

#include <source_location>
#include <string>
#include <utility>

namespace ctorwire {

struct error { // NOLINT(readability-identifier-naming)
  std::string message;
  std::source_location location = std::source_location::current();

  error() = default;

  explicit error(std::string what, std::source_location loc = std::source_location::current())
      : message{std::move(what)}, location{loc} {}
};

} // namespace ctorwire

#endif // CTORWIRE_ERROR_HPP
