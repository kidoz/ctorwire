#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <memory>

namespace {

struct Primary {};
struct Replica {};

struct IDb {
  IDb() = default;
  IDb(const IDb&) = default;
  IDb(IDb&&) = default;
  IDb& operator=(const IDb&) = default;
  IDb& operator=(IDb&&) = default;
  virtual ~IDb() = default;
  [[nodiscard]] virtual int kind() const = 0;
};

struct PrimaryDb final : IDb {
  [[nodiscard]] int kind() const override {
    return 1;
  }
};

struct ReplicaDb final : IDb {
  [[nodiscard]] int kind() const override {
    return 2;
  }
};

struct DefaultDb final : IDb {
  [[nodiscard]] int kind() const override {
    return 0;
  }
};

struct App {
  std::shared_ptr<IDb> primary;
  std::shared_ptr<IDb> replica;
};

} // namespace

template <> struct ctorwire::dependencies<App> {
  using type = ctorwire::types<ctorwire::named<Primary, std::shared_ptr<IDb>>,
                               ctorwire::named<Replica, std::shared_ptr<IDb>>>;
};

TEST_CASE("named bindings disambiguate by label", "[named]") {
  auto injector =
      ctorwire::make_injector(ctorwire::bind<IDb, Primary>().to<PrimaryDb>().as_singleton(),
                              ctorwire::bind<IDb, Replica>().to<ReplicaDb>().as_singleton());

  const auto primary = injector.resolve<ctorwire::named<Primary, std::shared_ptr<IDb>>>();
  const auto replica = injector.resolve<ctorwire::named<Replica, std::shared_ptr<IDb>>>();

  REQUIRE(primary->kind() == 1);
  REQUIRE(replica->kind() == 2);
  REQUIRE(primary.get() != replica.get());
}

TEST_CASE("default-label and named bindings coexist for the same service", "[named]") {
  auto injector =
      ctorwire::make_injector(ctorwire::bind<IDb>().to<DefaultDb>().as_singleton(),
                              ctorwire::bind<IDb, Primary>().to<PrimaryDb>().as_singleton());

  const auto fallback = injector.resolve<std::shared_ptr<IDb>>();
  const auto primary = injector.resolve<ctorwire::named<Primary, std::shared_ptr<IDb>>>();

  REQUIRE(fallback->kind() == 0);
  REQUIRE(primary->kind() == 1);
}

TEST_CASE("named bindings flow through the dependencies trait", "[named]") {
  auto injector =
      ctorwire::make_injector(ctorwire::bind<IDb, Primary>().to<PrimaryDb>().as_singleton(),
                              ctorwire::bind<IDb, Replica>().to<ReplicaDb>().as_singleton());

  const auto app = injector.create<App>();
  REQUIRE(app.primary->kind() == 1);
  REQUIRE(app.replica->kind() == 2);
}

TEST_CASE("named factory binding works", "[named]") {
  auto injector = ctorwire::make_injector(ctorwire::factory<int, Primary>([] { return 42; }),
                                          ctorwire::factory<int, Replica>([] { return 100; }));

  REQUIRE(injector.resolve<ctorwire::named<Primary, int>>() == 42);
  REQUIRE(injector.resolve<ctorwire::named<Replica, int>>() == 100);
}

TEST_CASE("named instance binding works", "[named]") {
  auto injector = ctorwire::make_injector(ctorwire::instance<int, Primary>(42),
                                          ctorwire::instance<int, Replica>(7));

  REQUIRE(injector.resolve<ctorwire::named<Primary, int>>() == 42);
  REQUIRE(injector.resolve<ctorwire::named<Replica, int>>() == 7);
}

TEST_CASE("named factories may resolve another label of the same type", "[named]") {
  auto injector = ctorwire::make_injector(
      ctorwire::instance<int, Primary>(41), ctorwire::factory<int, Replica>([](auto& resolver) {
        return resolver.template resolve<ctorwire::named<Primary, int>>() + 1;
      }));
  auto child = ctorwire::make_child_injector(injector);
  using Request = ctorwire::named<Replica, int>;
  REQUIRE(injector.resolve<Request>() == 42);
  REQUIRE(child.try_resolve<Request>().value() == 42);
  REQUIRE(injector.resolve_or<Request>(0) == 42);
}

TEST_CASE("a named shared factory can use another named implementation", "[named]") {
  using Db = std::shared_ptr<IDb>;
  auto injector =
      ctorwire::make_injector(ctorwire::bind<IDb, Primary>().to<PrimaryDb>().as_singleton(),
                              ctorwire::factory<Db, Replica>([](auto& resolver) {
                                return resolver.template resolve<ctorwire::named<Primary, Db>>();
                              }));
  REQUIRE(injector.try_resolve<ctorwire::named<Replica, Db>>().value() ==
          injector.resolve<ctorwire::named<Primary, Db>>());
}
