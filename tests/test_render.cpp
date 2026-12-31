#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <array>

namespace {

struct ILogger {
  ILogger() = default;
  ILogger(const ILogger&) = default;
  ILogger(ILogger&&) = default;
  ILogger& operator=(const ILogger&) = default;
  ILogger& operator=(ILogger&&) = default;
  virtual ~ILogger() = default;
};

struct ConsoleLogger final : ILogger {};

struct Config {};

} // namespace

namespace {

[[nodiscard]] constexpr ctorwire::binding_descriptor
desc(std::string_view kind, std::string_view service, std::string_view impl, std::string_view label,
     std::string_view lifetime) {
  return {.kind = kind, .service = service, .impl = impl, .label = label, .lifetime = lifetime};
}

} // namespace

TEST_CASE("render_dot emits the exact DOT edge format", "[render]") {
  const std::array descriptors{
      desc("to", "ILogger", "ConsoleLogger", "void", "singleton"),
      desc("factory", "Config", "<n/a>", "Primary", "transient"),
  };

  const std::string expected =
      "digraph ctorwire {\n"
      "  rankdir=LR;\n"
      "  node [shape=box];\n"
      "  \"ILogger\" -> \"ConsoleLogger\" [label=\"to / singleton\"];\n"
      "  \"Config\" -> \"<n/a>\" [label=\"factory / transient (Primary)\"];\n"
      "}\n";
  REQUIRE(ctorwire::render_dot(descriptors) == expected);
}

TEST_CASE("render_mermaid emits the exact flowchart edge format", "[render]") {
  const std::array descriptors{
      desc("to", "ILogger", "ConsoleLogger", "void", "singleton"),
      desc("factory", "Config", "<n/a>", "void", "transient"),
  };

  const std::string expected = "flowchart LR\n"
                               "  n0s[\"ILogger\"] -->|\"to / singleton\"| n0i[\"ConsoleLogger\"]\n"
                               "  n1s[\"Config\"] -->|\"factory / transient\"| n1i[\"<n/a>\"]\n";
  REQUIRE(ctorwire::render_mermaid(descriptors) == expected);
}

TEST_CASE("renderers escape quotes and backslashes in descriptor fields", "[render]") {
  const std::array descriptors{desc("to", "A\"B", "C\\D", "L\"1", "scoped")};

  const auto dot = ctorwire::render_dot(descriptors);
  REQUIRE(dot.contains("\"A\\\"B\" -> \"C\\\\D\""));
  REQUIRE(dot.contains("(L\\\"1)"));

  const auto mermaid = ctorwire::render_mermaid(descriptors);
  REQUIRE(mermaid.contains("[\"A\\\"B\"]"));
  REQUIRE(mermaid.contains("[\"C\\\\D\"]"));
  REQUIRE(mermaid.contains("(L\\\"1)"));
}

TEST_CASE("format_describe emits exact fixed-delimiter lines with optional labels", "[render]") {
  const std::array descriptors{
      desc("to", "Plain", "Plain", "void", "transient"),
      desc("factory", "Config", "<n/a>", "Tag", "memoized"),
  };
  const std::string expected = "  to  Plain -> Plain  [transient]\n"
                               "  factory  Config -> <n/a>  [memoized, label=Tag]\n";
  REQUIRE(ctorwire::format_describe(descriptors) == expected);
}

TEST_CASE("render functions agree on descriptors produced by describe()", "[render]") {
  const auto injector =
      ctorwire::make_injector(ctorwire::bind<ILogger>().to<ConsoleLogger>().as_singleton());
  constexpr auto descriptors = decltype(injector)::describe();
  const auto dot = ctorwire::render_dot(descriptors);
  const auto mermaid = ctorwire::render_mermaid(descriptors);
  REQUIRE(dot.contains("ILogger"));
  REQUIRE(dot.contains("ConsoleLogger"));
  REQUIRE(mermaid.starts_with("flowchart LR\n"));
  REQUIRE(mermaid.contains("-->|\"to / singleton\"|"));
}
