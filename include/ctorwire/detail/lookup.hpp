#ifndef CTORWIRE_DETAIL_LOOKUP_HPP
#define CTORWIRE_DETAIL_LOOKUP_HPP

#include <array>
#include <cstddef>
#include <type_traits>

#include "ctorwire/detail/binding.hpp"

namespace ctorwire::detail {

// Lookup and ancestor queries use the exact same request/label predicate.
template <typename T, typename Label, typename... Bindings> struct Lookup {
  template <typename Binding>
  static constexpr bool matches =
      std::is_same_v<typename Binding::request_type, T> &&
      std::is_same_v<typename Binding::label, Label> &&
      (!is_unique_ptr_v<T> || std::is_same_v<typename Binding::tag, UniqueBindingTag>) &&
      (!is_vector_of_shared_v<T> || std::is_same_v<typename Binding::tag, MultiBindingTag>);

  template <typename Tag>
  static constexpr std::size_t count =
      (0U + ... + (matches<Bindings> && std::is_same_v<typename Bindings::tag, Tag> ? 1U : 0U));

  static constexpr bool found = (matches<Bindings> || ...);

  static consteval std::size_t index() {
    static_assert(count<ToBindingTag> <= 1,
                  "ctorwire: more than one binding matches requested service type");
    static_assert(count<RefBindingTag> <= 1,
                  "ctorwire: more than one reference binding matches requested service type");
    static_assert(count<InstanceBindingTag> <= 1,
                  "ctorwire: more than one instance binding matches requested service type");
    static_assert(count<FactoryBindingTag> <= 1,
                  "ctorwire: more than one factory binding matches requested service type");
    static_assert(count<UniqueBindingTag> <= 1,
                  "ctorwire: more than one unique binding matches requested service type");
    static_assert(count<MultiBindingTag> <= 1,
                  "ctorwire: more than one multi-binding matches requested service type");
    static_assert(count<InstanceBindingTag> == 0 || count<FactoryBindingTag> == 0,
                  "ctorwire: cannot have both instance and factory binding for the same service");
    static_assert((0U + ... + (matches<Bindings> ? 1U : 0U)) <= 1,
                  "ctorwire: conflicting bindings for the same service");
    std::size_t result = 0;
    for (const bool match : std::array<bool, sizeof...(Bindings)>{matches<Bindings>...}) {
      if (match) {
        break;
      }
      ++result;
    }
    return result;
  }
};

} // namespace ctorwire::detail

#endif // CTORWIRE_DETAIL_LOOKUP_HPP
