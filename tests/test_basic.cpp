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

struct OrderedFirst {
  int n = 0;
};

struct OrderedSecond {
  int n = 0;
};

struct OrderedBoth {
  OrderedBoth(OrderedFirst first, OrderedSecond second) : first_n{first.n}, second_n{second.n} {}
  int first_n = 0;  // NOLINT(misc-non-private-member-variables-in-classes)
  int second_n = 0; // NOLINT(misc-non-private-member-variables-in-classes)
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

template <> struct ctorwire::dependencies<OrderedBoth> {
  using type = ctorwire::types<OrderedFirst, OrderedSecond>;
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

TEST_CASE("declared dependencies resolve left to right", "[basic]") {
  int sequence = 0;
  auto injector = ctorwire::make_injector(ctorwire::factory<OrderedFirst>([&sequence] {
                                            OrderedFirst value;
                                            value.n = ++sequence;
                                            return value;
                                          }),
                                          ctorwire::factory<OrderedSecond>([&sequence] {
                                            OrderedSecond value;
                                            value.n = ++sequence;
                                            return value;
                                          }));

  const auto both = injector.create<OrderedBoth>();
  REQUIRE(both.first_n == 1);
  REQUIRE(both.second_n == 2);
  const auto shared = injector.resolve<std::shared_ptr<OrderedBoth>>();
  REQUIRE(shared->first_n == 3);
  REQUIRE(shared->second_n == 4);
  const auto unique = injector.resolve<std::unique_ptr<OrderedBoth>>();
  REQUIRE(unique->first_n == 5);
  REQUIRE(unique->second_n == 6);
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

namespace {

struct FixedConfig {
  FixedConfig() = default;
  FixedConfig(const FixedConfig&) = delete;
  FixedConfig(FixedConfig&&) = delete;
  FixedConfig& operator=(const FixedConfig&) = delete;
  FixedConfig& operator=(FixedConfig&&) = delete;
  ~FixedConfig() = default;

  [[nodiscard]] int value() const {
    return value_;
  }

private:
  int value_ = 42;
};

class FixedConsumer {
public:
  FixedConsumer(const FixedConfig& config, int delta) : result_{config.value() + delta} {}
  [[nodiscard]] int result() const {
    return result_;
  }

private:
  int result_;
};

struct OpaqueService;

} // namespace

template <> struct ctorwire::dependencies<FixedConsumer> {
  using type = ctorwire::types<FixedConfig, int>;
};

TEST_CASE("immovable dependencies bind directly to const references", "[basic]") {
  auto injector = ctorwire::make_injector(ctorwire::instance<int>(1));
  REQUIRE(injector.create<FixedConsumer>().result() == 43);
  REQUIRE(injector.resolve<std::shared_ptr<FixedConsumer>>()->result() == 43);
  REQUIRE(injector.resolve<std::unique_ptr<FixedConsumer>>()->result() == 43);
}

TEST_CASE("an opaque service can be passed through a shared instance", "[basic]") {
  using Handle = std::shared_ptr<OpaqueService>;
  auto injector = ctorwire::make_injector(ctorwire::instance<Handle>({}));
  REQUIRE(injector.resolve<Handle>() == nullptr);
  REQUIRE(injector.resolve<std::weak_ptr<OpaqueService>>().expired());
}
