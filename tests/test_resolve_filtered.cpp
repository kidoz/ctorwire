#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <memory>

namespace {

struct IPlugin {
  IPlugin() = default;
  IPlugin(const IPlugin&) = default;
  IPlugin(IPlugin&&) = default;
  IPlugin& operator=(const IPlugin&) = default;
  IPlugin& operator=(IPlugin&&) = default;
  virtual ~IPlugin() = default;
  [[nodiscard]] virtual int weight() const = 0;
};

struct LightPlugin final : IPlugin {
  [[nodiscard]] int weight() const override {
    return 1;
  }
};

struct HeavyPlugin final : IPlugin {
  [[nodiscard]] int weight() const override {
    return 10;
  }
};

struct GiantPlugin final : IPlugin {
  [[nodiscard]] int weight() const override {
    return 100;
  }
};

} // namespace

TEST_CASE("resolve_filtered keeps only impls satisfying the predicate", "[fold]") {
  auto injector =
      ctorwire::make_injector(ctorwire::bind_one_of<IPlugin, LightPlugin>().as_singleton(),
                              ctorwire::bind_one_of<IPlugin, HeavyPlugin>().as_singleton(),
                              ctorwire::bind_one_of<IPlugin, GiantPlugin>().as_singleton());

  const auto small = injector.resolve_filtered<IPlugin>(
      [](const std::shared_ptr<IPlugin>& p) { return p->weight() < 50; });

  REQUIRE(small.size() == 2);
}

TEST_CASE("child injector exposes resolve_filtered / fold_resolve", "[fold][child]") {
  auto parent =
      ctorwire::make_injector(ctorwire::bind_one_of<IPlugin, LightPlugin>().as_singleton());
  auto child = ctorwire::make_child_injector(
      parent, ctorwire::bind_one_of<IPlugin, HeavyPlugin>().as_singleton(),
      ctorwire::bind_one_of<IPlugin, GiantPlugin>().as_singleton());

  const auto small = child.resolve_filtered<IPlugin>(
      [](const std::shared_ptr<IPlugin>& p) { return p->weight() < 50; });
  REQUIRE(small.size() == 2);

  const int total = child.fold_resolve<IPlugin>(
      0, [](int acc, const std::shared_ptr<IPlugin>& p) { return acc + p->weight(); });
  REQUIRE(total == 1 + 10 + 100);
}

TEST_CASE("fold_resolve aggregates contributions across all bindings", "[fold]") {
  auto injector =
      ctorwire::make_injector(ctorwire::bind_one_of<IPlugin, LightPlugin>().as_singleton(),
                              ctorwire::bind_one_of<IPlugin, HeavyPlugin>().as_singleton(),
                              ctorwire::bind_one_of<IPlugin, GiantPlugin>().as_singleton());

  const int total = injector.fold_resolve<IPlugin>(
      0, [](int acc, const std::shared_ptr<IPlugin>& p) { return acc + p->weight(); });

  REQUIRE(total == 1 + 10 + 100);
}
