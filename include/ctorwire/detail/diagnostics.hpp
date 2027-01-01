#ifndef CTORWIRE_DETAIL_DIAGNOSTICS_HPP
#define CTORWIRE_DETAIL_DIAGNOSTICS_HPP

#include <string_view>

#if !defined(__clang__) && !defined(__GNUC__) && !defined(_MSC_VER)
#include <typeinfo>
#endif

namespace ctorwire::detail {

template <typename...> inline constexpr bool always_false_v = false;

// pretty_type_name<T>() returns a human-readable spelling of T's name,
// extracted from the compiler's pretty-printed function signature so the
// result is identical across translation units and does not depend on the
// platform's name-mangling convention. Falls back to typeid(T).name() on
// unknown compilers.
template <typename T> constexpr std::string_view pretty_type_name() noexcept {
#if defined(__clang__) || defined(__GNUC__)
  constexpr std::string_view fn{__PRETTY_FUNCTION__};
  constexpr auto begin = fn.find("T = ");
  if constexpr (begin == std::string_view::npos) {
    return fn;
  } else {
    constexpr auto start = begin + 4;
    // GCC appends aliases after the first semicolon.
    constexpr auto suffix = fn.find(';', start);
    constexpr auto end = suffix == std::string_view::npos ? fn.rfind(']') : suffix;
    auto name = fn;
    name.remove_prefix(start);
    if constexpr (end != std::string_view::npos && end > start) {
      name.remove_suffix(fn.size() - end);
    }
    return name;
  }
#elifdef _MSC_VER
  constexpr std::string_view fn{__FUNCSIG__};
  constexpr auto marker = std::string_view{"pretty_type_name<"};
  constexpr auto begin = fn.find(marker);
  if constexpr (begin == std::string_view::npos) {
    return fn;
  } else {
    constexpr auto start = begin + marker.size();
    constexpr auto end = fn.rfind(">(");
    auto name = fn;
    name.remove_prefix(start);
    if constexpr (end != std::string_view::npos && end > start) {
      name.remove_suffix(fn.size() - end);
    }
    return name;
  }
#else
  return std::string_view{typeid(T).name()};
#endif
}

} // namespace ctorwire::detail

#endif // CTORWIRE_DETAIL_DIAGNOSTICS_HPP
