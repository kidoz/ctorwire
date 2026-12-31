#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <memory>
#include <string>

namespace {

struct Config {
  std::string name;
  int port = 0;
};

struct Service {
  Config config; // NOLINT(misc-non-private-member-variables-in-classes)
};

struct ICounter {
  ICounter() = default;
  ICounter(const ICounter&) = default;
  ICounter(ICounter&&) = default;
  ICounter& operator=(const ICounter&) = default;
  ICounter& operator=(ICounter&&) = default;
  virtual ~ICounter() = default;
  [[nodiscard]] virtual int value() const = 0;
};

struct FixedCounter final : ICounter {
  explicit FixedCounter(int v) : v_{v} {}
  [[nodiscard]] int value() const override {
    return v_;
  }

private:
  int v_;
};

} // namespace

template <> struct ctorwire::dependencies<Service> {
  using type = ctorwire::types<Config>;
};

TEST_CASE("instance binding returns the same value each resolve", "[instance]") {
  auto injector =
      ctorwire::make_injector(ctorwire::instance<Config>(Config{.name = "fixed", .port = 8080}));

  auto first = injector.resolve<Config>();
  auto second = injector.resolve<Config>();

  REQUIRE(first.name == "fixed");
  REQUIRE(first.port == 8080);
  REQUIRE(second.name == first.name);
  REQUIRE(second.port == first.port);
}

TEST_CASE("instance binding feeds dependent services via create", "[instance]") {
  auto injector = ctorwire::make_injector(
      ctorwire::instance<Config>(Config{.name = "from-instance", .port = 4242}));

  auto service = injector.create<Service>();
  REQUIRE(service.config.name == "from-instance");
  REQUIRE(service.config.port == 4242);
}

TEST_CASE("instance<shared_ptr<I>> resolves as the supplied shared_ptr", "[instance]") {
  const auto fixed = std::make_shared<FixedCounter>(99);
  auto injector = ctorwire::make_injector(ctorwire::instance<std::shared_ptr<ICounter>>(fixed));

  const auto first = injector.resolve<std::shared_ptr<ICounter>>();
  const auto second = injector.resolve<std::shared_ptr<ICounter>>();

  REQUIRE(first.get() == fixed.get());
  REQUIRE(second.get() == fixed.get());
  REQUIRE(first->value() == 99);
}
