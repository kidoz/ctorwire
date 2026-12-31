#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <memory>

namespace {

struct ICache {
  ICache() = default;
  ICache(const ICache&) = default;
  ICache(ICache&&) = default;
  ICache& operator=(const ICache&) = default;
  ICache& operator=(ICache&&) = default;
  virtual ~ICache() = default;
  [[nodiscard]] virtual int generation() const = 0;
};

struct InMemoryCache final : ICache {
  [[nodiscard]] int generation() const override {
    return 1;
  }
};

} // namespace

TEST_CASE("resolve<weak_ptr<I>> returns a non-owning weak reference", "[weak_ptr]") {
  auto injector =
      ctorwire::make_injector(ctorwire::bind<ICache>().to<InMemoryCache>().as_singleton());

  const auto strong = injector.resolve<std::shared_ptr<ICache>>();
  const auto weak = injector.resolve<std::weak_ptr<ICache>>();

  REQUIRE(weak.lock() != nullptr);
  REQUIRE(weak.lock().get() == strong.get());
}

TEST_CASE("weak_ptr stays alive while singleton is held by injector", "[weak_ptr]") {
  auto injector =
      ctorwire::make_injector(ctorwire::bind<ICache>().to<InMemoryCache>().as_singleton());

  // Even without taking a separate strong reference, the singleton is kept
  // alive by the binding inside the injector — so the weak_ptr is valid.
  const auto weak = injector.resolve<std::weak_ptr<ICache>>();
  REQUIRE(!weak.expired());
  REQUIRE(weak.lock()->generation() == 1);
}

TEST_CASE("weak_ptr from a transient resolve expires immediately", "[weak_ptr]") {
  auto injector =
      ctorwire::make_injector(ctorwire::bind<ICache>().to<InMemoryCache>().as_transient());

  const auto weak = injector.resolve<std::weak_ptr<ICache>>();
  // The transient shared_ptr created during resolution is dropped
  // before we examine the weak ref, so it has expired.
  REQUIRE(weak.expired());
}

TEST_CASE("scoped weak_ptr stays alive with scope cache and expires after clear", "[weak_ptr]") {
  auto injector = ctorwire::make_injector(ctorwire::bind<ICache>().to<InMemoryCache>().as_scoped());
  ctorwire::scope request;
  const auto guard = injector.enter_scope(request);

  const auto weak = injector.resolve<std::weak_ptr<ICache>>();
  REQUIRE(!weak.expired());

  // The scope cache retains the strong handle until clear() or scope destruction.
  injector.exit_scope();
  REQUIRE(!weak.expired());
  request.clear();
  REQUIRE(weak.expired());
}

TEST_CASE("weak_ptr from instance<shared_ptr> and factory<shared_ptr> handles", "[weak_ptr]") {
  const auto external = std::make_shared<InMemoryCache>();
  struct Tag {};
  auto injector = ctorwire::make_injector(
      ctorwire::instance<std::shared_ptr<ICache>, Tag>(external),
      ctorwire::factory<std::shared_ptr<ICache>>([] { return std::make_shared<InMemoryCache>(); }));
  using NamedWeak = ctorwire::named<Tag, std::weak_ptr<ICache>>;
  const auto instance_weak = injector.resolve<NamedWeak>();
  const auto factory_weak = injector.resolve<std::weak_ptr<ICache>>();
  REQUIRE(!instance_weak.expired());
  REQUIRE(instance_weak.lock().get() == external.get());
  // Fresh factory handle is dropped before weak_ptr is returned.
  REQUIRE(factory_weak.expired());
}
