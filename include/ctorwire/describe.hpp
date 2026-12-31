#ifndef CTORWIRE_DESCRIBE_HPP
#define CTORWIRE_DESCRIBE_HPP

#include <algorithm>
#include <array>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>

#include "ctorwire/detail/binding.hpp"
#include "ctorwire/detail/diagnostics.hpp"
#include "ctorwire/detail/lifetime.hpp"

namespace ctorwire {

// binding_descriptor is a constexpr-friendly snapshot of a single binding's
// shape — service type, implementation, label, kind and lifetime — exposed for
// visualization and static analysis tooling.
struct binding_descriptor {  // NOLINT(readability-identifier-naming)
  std::string_view kind;     // "to" / "ref" / "factory" / "instance" / "multi" / "unique"
  std::string_view service;  // pretty service type name
  std::string_view impl;     // pretty implementation type name or "<n/a>" / "<empty>"
  std::string_view label;    // pretty label name (or "void" for default)
  std::string_view lifetime; // "transient" / "singleton" / "scoped" / "fixed" / "memoized" / "n/a"
};

namespace detail {

constexpr std::string_view lifetime_name(lifetime value) noexcept {
  switch (value) {
  case lifetime::transient:
    return "transient";
  case lifetime::singleton:
    return "singleton";
  case lifetime::scoped:
    return "scoped";
  }
  return "?";
}

template <typename Binding> constexpr binding_descriptor make_descriptor() noexcept {
  using btag = Binding::tag;
  if constexpr (std::is_same_v<btag, ToBindingTag>) {
    return {
        .kind = "to",
        .service = pretty_type_name<typename Binding::service_type>(),
        .impl = pretty_type_name<typename Binding::impl_type>(),
        .label = pretty_type_name<typename Binding::label>(),
        .lifetime = lifetime_name(Binding::lifetime_value),
    };
  } else if constexpr (std::is_same_v<btag, RefBindingTag>) {
    return {
        .kind = "ref",
        .service = pretty_type_name<typename Binding::service_type>(),
        .impl = pretty_type_name<typename Binding::impl_type>(),
        .label = pretty_type_name<typename Binding::label>(),
        .lifetime = "n/a",
    };
  } else if constexpr (std::is_same_v<btag, FactoryBindingTag>) {
    return {
        .kind = "factory",
        .service = pretty_type_name<typename Binding::service_type>(),
        .impl = "<n/a>",
        .label = pretty_type_name<typename Binding::label>(),
        .lifetime = Binding::memoized ? "memoized" : "transient",
    };
  } else if constexpr (std::is_same_v<btag, InstanceBindingTag>) {
    return {
        .kind = "instance",
        .service = pretty_type_name<typename Binding::service_type>(),
        .impl = "<n/a>",
        .label = pretty_type_name<typename Binding::label>(),
        .lifetime = "fixed",
    };
  } else if constexpr (std::is_same_v<btag, MultiBindingTag>) {
    return {
        .kind = "multi",
        .service = pretty_type_name<typename Binding::service_type>(),
        .impl = "<empty>",
        .label = pretty_type_name<typename Binding::label>(),
        .lifetime = "n/a",
    };
  } else if constexpr (std::is_same_v<btag, UniqueBindingTag>) {
    return {
        .kind = "unique",
        .service = pretty_type_name<typename Binding::service_type>(),
        .impl = pretty_type_name<typename Binding::impl_type>(),
        .label = pretty_type_name<typename Binding::label>(),
        .lifetime = "transient",
    };
  } else {
    return {.kind = "?", .service = "?", .impl = "?", .label = "?", .lifetime = "?"};
  }
}

template <typename Entry> constexpr binding_descriptor multi_descriptor() noexcept {
  auto result = make_descriptor<Entry>();
  result.kind = "multi";
  return result;
}

template <typename Binding> constexpr auto descriptors_for() noexcept {
  if constexpr (std::is_same_v<typename Binding::tag, MultiBindingTag>) {
    return []<typename... Entries>(types<Entries...>) {
      if constexpr (sizeof...(Entries) == 0) {
        return std::array{make_descriptor<Binding>()};
      } else {
        return std::array{multi_descriptor<Entries>()...};
      }
    }(typename Binding::entries{});
  } else {
    return std::array{make_descriptor<Binding>()};
  }
}

template <typename... Bindings> constexpr auto describe_bindings() noexcept {
  constexpr auto size = (0U + ... + descriptors_for<Bindings>().size());
  std::array<binding_descriptor, size> result{};
  if constexpr (size > 0) {
    auto output = result.begin();
    const auto append = [&output](const auto& items) {
      output = std::ranges::copy(items, output).out;
    };
    (append(descriptors_for<Bindings>()), ...);
  }
  return result;
}

} // namespace detail

// format_describe renders an array of binding_descriptors as a multi-line string.
// Used by try_resolve / try_create error messages and exposed publicly so tooling
// can produce the same human-readable view.
[[nodiscard]] inline std::string format_describe(std::span<const binding_descriptor> descriptors) {
  std::string out;
  for (const auto& d : descriptors) {
    out.append("  ");
    out.append(d.kind);
    out.append("  ");
    out.append(d.service);
    out.append(" -> ");
    out.append(d.impl);
    out.append("  [");
    out.append(d.lifetime);
    if (d.label != "void") {
      out.append(", label=");
      out.append(d.label);
    }
    out.append("]\n");
  }
  return out;
}

namespace detail {

inline std::string escape_quotes(std::string_view input) {
  std::string out;
  out.reserve(input.size());
  for (const char c : input) {
    if (c == '"' || c == '\\') {
      out.push_back('\\');
    }
    out.push_back(c);
  }
  return out;
}

} // namespace detail

// render_dot emits a GraphViz DOT graph. Each binding contributes a single edge
// from its service node to its implementation node, annotated with kind +
// lifetime + (optional) label.
[[nodiscard]] inline std::string render_dot(std::span<const binding_descriptor> descriptors) {
  std::string out = "digraph ctorwire {\n  rankdir=LR;\n  node [shape=box];\n";
  for (const auto& d : descriptors) {
    out.append("  \"");
    out.append(detail::escape_quotes(d.service));
    out.append("\" -> \"");
    out.append(detail::escape_quotes(d.impl));
    out.append("\" [label=\"");
    out.append(detail::escape_quotes(d.kind));
    out.append(" / ");
    out.append(detail::escape_quotes(d.lifetime));
    if (d.label != "void") {
      out.append(" (");
      out.append(detail::escape_quotes(d.label));
      out.push_back(')');
    }
    out.append("\"];\n");
  }
  out.append("}\n");
  return out;
}

// render_mermaid emits a Mermaid `flowchart LR` diagram with the same content
// as render_dot. Suitable for embedding in Markdown/MkDocs.
[[nodiscard]] inline std::string render_mermaid(std::span<const binding_descriptor> descriptors) {
  std::string out = "flowchart LR\n";
  std::size_t idx = 0;
  for (const auto& d : descriptors) {
    const auto src_id = "n" + std::to_string(idx) + "s";
    const auto dst_id = "n" + std::to_string(idx) + "i";
    out.append("  ")
        .append(src_id)
        .append("[\"")
        .append(detail::escape_quotes(d.service))
        .append("\"]");
    out.append(" -->|\"").append(detail::escape_quotes(d.kind)).append(" / ");
    out.append(detail::escape_quotes(d.lifetime));
    if (d.label != "void") {
      out.append(" (").append(detail::escape_quotes(d.label)).append(")");
    }
    out.append("\"| ")
        .append(dst_id)
        .append("[\"")
        .append(detail::escape_quotes(d.impl))
        .append("\"]\n");
    ++idx;
  }
  return out;
}

} // namespace ctorwire

#endif // CTORWIRE_DESCRIBE_HPP
