#ifndef CTORWIRE_DETAIL_LIFETIME_HPP
#define CTORWIRE_DETAIL_LIFETIME_HPP

#include <cstdint>

namespace ctorwire {

enum class lifetime : std::uint8_t {
  transient,
  singleton,
  scoped,
};

} // namespace ctorwire

#endif // CTORWIRE_DETAIL_LIFETIME_HPP
