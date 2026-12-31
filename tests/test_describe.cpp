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

struct Config {
  int port = 0;
};

struct Existing {};

} // namespace

TEST_CASE("describe enumerates singleton to-binding", "[describe]") {
  const auto injector =
      ctorwire::make_injector(ctorwire::bind<ILogger>().to<ConsoleLogger>().as_singleton());
  constexpr auto descriptors = decltype(injector)::describe();
  STATIC_REQUIRE(descriptors.size() == 1);
  REQUIRE(descriptors.at(0).kind == "to");
  REQUIRE(descriptors.at(0).lifetime == "singleton");
  REQUIRE(descriptors.at(0).service.contains("ILogger"));
  REQUIRE(descriptors.at(0).impl.contains("ConsoleLogger"));
}

TEST_CASE("describe captures factory bindings as transient", "[describe]") {
  const auto injector = ctorwire::make_injector(ctorwire::factory<Config>([] { return Config{}; }));
  constexpr auto descriptors = decltype(injector)::describe();
  REQUIRE(descriptors.at(0).kind == "factory");
  REQUIRE(descriptors.at(0).lifetime == "transient");
}

TEST_CASE("describe captures instance bindings as fixed", "[describe]") {
  const auto injector = ctorwire::make_injector(ctorwire::instance<int>(7));
  constexpr auto descriptors = decltype(injector)::describe();
  REQUIRE(descriptors.at(0).kind == "instance");
  REQUIRE(descriptors.at(0).lifetime == "fixed");
}

TEST_CASE("describe captures to_ref bindings", "[describe]") {
  Existing existing;
  const auto injector = ctorwire::make_injector(ctorwire::bind<Existing>().to_ref(existing));
  constexpr auto descriptors = decltype(injector)::describe();
  REQUIRE(descriptors.at(0).kind == "ref");
  REQUIRE(descriptors.at(0).lifetime == "n/a");
}

TEST_CASE("describe also covers multi-bindings and scoped lifetime", "[describe]") {
  const auto injector =
      ctorwire::make_injector(ctorwire::bind_many<ILogger>().to<ConsoleLogger>(),
                              ctorwire::bind<ILogger>().to<ConsoleLogger>().as_scoped());
  constexpr auto descriptors = decltype(injector)::describe();
  STATIC_REQUIRE(descriptors.size() == 2);
  REQUIRE(descriptors.at(0).kind == "multi");
  REQUIRE(descriptors.at(1).kind == "to");
  REQUIRE(descriptors.at(1).lifetime == "scoped");
}

TEST_CASE("descriptor labels report named-binding tags", "[describe]") {
  struct Primary {};
  const auto injector = ctorwire::make_injector(
      ctorwire::bind<ILogger, Primary>().to<ConsoleLogger>().as_singleton());
  constexpr auto descriptors = decltype(injector)::describe();
  STATIC_REQUIRE(descriptors.size() == 1);
  REQUIRE(descriptors.at(0).label.contains("Primary"));
}

TEST_CASE("describe preserves memoization and individual multi-entry lifetimes", "[describe]") {
  const auto injector = ctorwire::make_injector(
      ctorwire::memoized_factory<int>([] { return 1; }),
      ctorwire::bind_many<ILogger>().to_singleton<ConsoleLogger>().to_scoped<ConsoleLogger>());
  constexpr auto graph = decltype(injector)::describe();
  STATIC_REQUIRE(graph.size() == 3);
  REQUIRE(graph.at(0).lifetime == "memoized");
  REQUIRE(graph.at(1).lifetime == "singleton");
  REQUIRE(graph.at(2).lifetime == "scoped");
  REQUIRE(graph.at(2).impl.contains("ConsoleLogger"));
}

TEST_CASE("describe reports unique bindings and empty multi collections", "[describe]") {
  const auto injector = ctorwire::make_injector(
      ctorwire::bind<ILogger>().to<ConsoleLogger>().as_unique(), ctorwire::bind_many<Config>());
  constexpr auto graph = decltype(injector)::describe();
  STATIC_REQUIRE(graph.size() == 2);
  REQUIRE(graph.at(0).kind == "unique");
  REQUIRE(graph.at(0).lifetime == "transient");
  REQUIRE(graph.at(1).kind == "multi");
  REQUIRE(graph.at(1).impl == "<empty>");
  REQUIRE(graph.at(1).lifetime == "n/a");
}

TEST_CASE("child describe lists only child registrations", "[describe]") {
  const auto parent =
      ctorwire::make_injector(ctorwire::bind<ILogger>().to<ConsoleLogger>().as_singleton());
  const auto child = ctorwire::make_child_injector(parent, ctorwire::instance<int>(5));
  constexpr auto graph = decltype(child)::describe();
  STATIC_REQUIRE(graph.size() == 1);
  REQUIRE(graph.at(0).kind == "instance");
}
