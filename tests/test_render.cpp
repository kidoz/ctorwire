#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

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

TEST_CASE("render_dot emits a GraphViz digraph with one edge per binding", "[render]") {
  const auto injector =
      ctorwire::make_injector(ctorwire::bind<ILogger>().to<ConsoleLogger>().as_singleton(),
                              ctorwire::factory<Config>([] { return Config{}; }));
  constexpr auto descriptors = decltype(injector)::describe();

  const auto dot = ctorwire::render_dot(descriptors);
  REQUIRE(dot.starts_with("digraph ctorwire {"));
  REQUIRE(dot.contains("ILogger"));
  REQUIRE(dot.contains("ConsoleLogger"));
  REQUIRE(dot.contains("Config"));
  REQUIRE(dot.contains("singleton"));
}

TEST_CASE("render_mermaid emits a flowchart LR diagram", "[render]") {
  const auto injector =
      ctorwire::make_injector(ctorwire::bind<ILogger>().to<ConsoleLogger>().as_singleton());
  constexpr auto descriptors = decltype(injector)::describe();

  const auto mermaid = ctorwire::render_mermaid(descriptors);
  REQUIRE(mermaid.starts_with("flowchart LR"));
  REQUIRE(mermaid.contains("--> "));
  REQUIRE(mermaid.contains("ILogger"));
  REQUIRE(mermaid.contains("ConsoleLogger"));
}
