#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <string>

namespace {

struct Config {
  std::string path;
  int retries = 0;
};

struct Service {
  Config config; // NOLINT(misc-non-private-member-variables-in-classes)
  [[nodiscard]] int retries() const {
    return config.retries;
  }
};

} // namespace

template <> struct ctorwire::dependencies<Service> {
  using type = ctorwire::types<Config>;
};

TEST_CASE("zero-argument factory produces value", "[factory]") {
  auto injector = ctorwire::make_injector(
      ctorwire::factory<Config>([] { return Config{.path = "app.toml", .retries = 3}; }));

  auto config = injector.resolve<Config>();
  REQUIRE(config.path == "app.toml");
  REQUIRE(config.retries == 3);
}

TEST_CASE("factory feeds dependent type via injector.create", "[factory]") {
  auto injector = ctorwire::make_injector(
      ctorwire::factory<Config>([] { return Config{.path = "settings.toml", .retries = 7}; }));

  auto service = injector.create<Service>();
  REQUIRE(service.config.path == "settings.toml");
  REQUIRE(service.retries() == 7);
}

TEST_CASE("resolver-aware factory pulls upstream values", "[factory]") {
  auto injector = ctorwire::make_injector(
      ctorwire::factory<Config>([] { return Config{.path = "base.toml", .retries = 1}; }),
      ctorwire::factory<Service>([](auto& resolver) {
        Config copy = resolver.template resolve<Config>();
        copy.retries += 10;
        return Service{.config = copy};
      }));

  auto service = injector.resolve<Service>();
  REQUIRE(service.config.path == "base.toml");
  REQUIRE(service.config.retries == 11);
}

namespace {

struct DualCallable {
  int operator()() const {
    return 1;
  }
  template <typename Resolver> int operator()(Resolver& /*resolver*/) const {
    return 2;
  }
};

} // namespace

TEST_CASE("factory prefers resolver-aware overload when both forms are invocable", "[factory]") {
  auto injector = ctorwire::make_injector(ctorwire::factory<int>(DualCallable{}));
  REQUIRE(injector.resolve<int>() == 2);
}
