#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <functional>
#include <memory>
#include <string>
#include <type_traits>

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

namespace {

struct Session {
  int id = 1;
};

struct Probe {
  std::shared_ptr<Session> via_resolver;
  std::shared_ptr<Session> via_injector;
};

} // namespace

TEST_CASE("resolver-aware factory sees a scope entered during the same resolve",
          "[factory][scoped]") {
  ctorwire::scope outer;
  ctorwire::scope inner;
  std::function<void()> enter_inner;
  std::function<std::shared_ptr<Session>()> resolve_top;

  auto injector = ctorwire::make_injector(
      ctorwire::bind<Session>().to<Session>().as_scoped(),
      ctorwire::factory<Probe>([&](auto& resolver) {
        enter_inner();
        return Probe{resolver.template resolve<std::shared_ptr<Session>>(), resolve_top()};
      }));
  std::shared_ptr<void> keep_inner_guard;

  enter_inner = [&] {
    using Guard = decltype(injector.enter_scope(inner));
    keep_inner_guard = std::make_shared<Guard>(injector, inner);
  };
  resolve_top = [&] { return injector.resolve<std::shared_ptr<Session>>(); };

  const auto outer_guard = injector.enter_scope(outer);
  const auto outer_session = injector.resolve<std::shared_ptr<Session>>();
  const auto probe = injector.resolve<Probe>();

  REQUIRE(probe.via_resolver);
  REQUIRE(probe.via_injector);
  REQUIRE(probe.via_resolver.get() == probe.via_injector.get());
  REQUIRE(probe.via_resolver.get() != outer_session.get());
  keep_inner_guard.reset();
  static_cast<void>(outer_guard);
}

TEST_CASE("factory resolver is restricted to the callback", "[factory]") {
  auto injector = ctorwire::make_injector(ctorwire::factory<int>([](auto& resolver) {
    using View = std::remove_cvref_t<decltype(resolver)>;
    static_assert(!std::is_copy_constructible_v<View>);
    static_assert(!std::is_move_constructible_v<View>);
    static_assert(!std::is_copy_assignable_v<View>);
    static_assert(!std::is_move_assignable_v<View>);
    return 1;
  }));
  REQUIRE(injector.resolve<int>() == 1);
}

TEST_CASE("explicit unique and weak factories take precedence over fallback", "[factory]") {
  int calls = 0;
  const auto external = std::make_shared<int>(17);
  auto parent = ctorwire::make_injector(
      ctorwire::factory<std::unique_ptr<int>>([&calls] { return std::make_unique<int>(++calls); }),
      ctorwire::factory<std::weak_ptr<int>>([external] { return std::weak_ptr<int>{external}; }));
  auto child = ctorwire::make_child_injector(parent);
  REQUIRE(*child.resolve<std::unique_ptr<int>>() == 1);
  REQUIRE(*child.resolve<std::unique_ptr<int>>() == 2);
  REQUIRE(child.resolve<std::weak_ptr<int>>().lock() == external);
}
