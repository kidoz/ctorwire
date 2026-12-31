#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <memory>

namespace {

struct Config {
  int value = 0;
};

struct Service {
  Config config;
};

struct Bare {};

struct SharedConfig {
  int value = 0;
};

struct SharedConcrete {
  explicit SharedConcrete(SharedConfig config_arg) : config{config_arg} {}

  SharedConfig config; // NOLINT(misc-non-private-member-variables-in-classes)
};

struct SharedRoot {
  explicit SharedRoot(std::shared_ptr<SharedConcrete> service_arg)
      : service{std::move(service_arg)} {}

  std::shared_ptr<SharedConcrete> service; // NOLINT(misc-non-private-member-variables-in-classes)
};

} // namespace

template <> struct ctorwire::dependencies<Service> {
  using type = ctorwire::types<Config>;
};

template <> struct ctorwire::dependencies<SharedConcrete> {
  using type = ctorwire::types<SharedConfig>;
};

template <> struct ctorwire::dependencies<SharedRoot> {
  using type = ctorwire::types<std::shared_ptr<SharedConcrete>>;
};

TEST_CASE("concrete type with no dependencies is value-initialized", "[basic]") {
  auto injector = ctorwire::make_injector();
  const auto bare = injector.create<Bare>();
  static_cast<void>(bare);
  SUCCEED("default-constructible types create cleanly");
}

TEST_CASE("dependencies trait defaults to empty", "[basic]") {
  using deps = ctorwire::dependencies_t<Bare>;
  STATIC_REQUIRE(deps::size == 0);
}

TEST_CASE("concrete type with single value dependency injects through ctor", "[basic]") {
  auto injector = ctorwire::make_injector();
  const auto service = injector.create<Service>();
  REQUIRE(service.config.value == 0);
}

TEST_CASE("specialized dependencies trait reports declared list size", "[basic]") {
  using deps = ctorwire::dependencies_t<Service>;
  STATIC_REQUIRE(deps::size == 1);
}

TEST_CASE("shared concrete resolution uses declared dependencies", "[basic]") {
  auto injector = ctorwire::make_injector(
      ctorwire::factory<SharedConfig>([] { return SharedConfig{.value = 42}; }));

  auto service = injector.resolve<std::shared_ptr<SharedConcrete>>();
  REQUIRE(service != nullptr);
  REQUIRE(service->config.value == 42);

  auto root = injector.create<SharedRoot>();
  REQUIRE(root.service != nullptr);
  REQUIRE(root.service->config.value == 42);
}
