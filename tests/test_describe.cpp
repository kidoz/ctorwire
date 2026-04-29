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
  auto injector =
      ctorwire::make_injector(ctorwire::bind<ILogger>().to<ConsoleLogger>().as_singleton());
  constexpr auto descriptors = decltype(injector)::describe();
  STATIC_REQUIRE(descriptors.size() == 1);
  REQUIRE(descriptors.at(0).kind == "to");
  REQUIRE(descriptors.at(0).lifetime == "singleton");
  REQUIRE(descriptors.at(0).service.contains("ILogger"));
  REQUIRE(descriptors.at(0).impl.contains("ConsoleLogger"));
}

TEST_CASE("describe captures factory bindings as transient", "[describe]") {
  auto injector = ctorwire::make_injector(ctorwire::factory<Config>([] { return Config{}; }));
  constexpr auto descriptors = decltype(injector)::describe();
  REQUIRE(descriptors.at(0).kind == "factory");
  REQUIRE(descriptors.at(0).lifetime == "transient");
}

TEST_CASE("describe captures instance bindings as fixed", "[describe]") {
  auto injector = ctorwire::make_injector(ctorwire::instance<int>(7));
  constexpr auto descriptors = decltype(injector)::describe();
  REQUIRE(descriptors.at(0).kind == "instance");
  REQUIRE(descriptors.at(0).lifetime == "fixed");
}

TEST_CASE("describe captures to_ref bindings", "[describe]") {
  Existing existing;
  auto injector = ctorwire::make_injector(ctorwire::bind<Existing>().to_ref(existing));
  constexpr auto descriptors = decltype(injector)::describe();
  REQUIRE(descriptors.at(0).kind == "ref");
  REQUIRE(descriptors.at(0).lifetime == "n/a");
}

TEST_CASE("describe also covers multi-bindings and scoped lifetime", "[describe]") {
  auto injector =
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
  auto injector = ctorwire::make_injector(
      ctorwire::bind<ILogger, Primary>().to<ConsoleLogger>().as_singleton());
  constexpr auto descriptors = decltype(injector)::describe();
  STATIC_REQUIRE(descriptors.size() == 1);
  REQUIRE(descriptors.at(0).label.contains("Primary"));
}
