#include <catch2/catch_test_macros.hpp>

#include <ctorwire/ctorwire.hpp>

#include <memory>
#include <set>
#include <vector>

namespace {

struct IPlugin {
  IPlugin() = default;
  IPlugin(const IPlugin&) = default;
  IPlugin(IPlugin&&) = default;
  IPlugin& operator=(const IPlugin&) = default;
  IPlugin& operator=(IPlugin&&) = default;
  virtual ~IPlugin() = default;
  [[nodiscard]] virtual int id() const = 0;
};

struct PluginA final : IPlugin {
  [[nodiscard]] int id() const override {
    return 1;
  }
};

struct PluginB final : IPlugin {
  [[nodiscard]] int id() const override {
    return 2;
  }
};

struct PluginC final : IPlugin {
  [[nodiscard]] int id() const override {
    return 3;
  }
};

struct App {
  std::vector<std::shared_ptr<IPlugin>> plugins;
};

} // namespace

template <> struct ctorwire::dependencies<App> {
  using type = ctorwire::types<std::vector<std::shared_ptr<IPlugin>>>;
};

TEST_CASE("bind_many returns every registered implementation", "[multi]") {
  auto injector = ctorwire::make_injector(
      ctorwire::bind_many<IPlugin>().to<PluginA>().to<PluginB>().to<PluginC>());

  const auto plugins = injector.resolve<std::vector<std::shared_ptr<IPlugin>>>();
  REQUIRE(plugins.size() == 3);

  std::set<int> ids;
  for (const auto& p : plugins) {
    ids.insert(p->id());
  }
  REQUIRE(ids == std::set<int>{1, 2, 3});
}

TEST_CASE("bind_many with no impls resolves to an empty vector", "[multi]") {
  auto injector = ctorwire::make_injector(ctorwire::bind_many<IPlugin>());

  const auto plugins = injector.resolve<std::vector<std::shared_ptr<IPlugin>>>();
  REQUIRE(plugins.empty());
}

TEST_CASE("multi-binding feeds App through dependencies trait", "[multi]") {
  auto injector =
      ctorwire::make_injector(ctorwire::bind_many<IPlugin>().to<PluginA>().to<PluginB>());

  auto app = injector.create<App>();
  REQUIRE(app.plugins.size() == 2);
  REQUIRE(app.plugins.at(0)->id() == 1);
  REQUIRE(app.plugins.at(1)->id() == 2);
}

TEST_CASE("missing multi-binding resolves to an empty vector", "[multi]") {
  auto injector = ctorwire::make_injector();
  const auto plugins = injector.resolve<std::vector<std::shared_ptr<IPlugin>>>();
  REQUIRE(plugins.empty());
}

TEST_CASE("child injector falls through to parent multi-binding", "[multi]") {
  auto parent = ctorwire::make_injector(ctorwire::bind_many<IPlugin>().to<PluginA>().to<PluginB>());

  auto child = ctorwire::make_child_injector(parent);
  const auto plugins = child.resolve<std::vector<std::shared_ptr<IPlugin>>>();

  REQUIRE(plugins.size() == 2);
}

TEST_CASE("bind_many supports per-impl singleton lifetime", "[multi]") {
  auto injector =
      ctorwire::make_injector(ctorwire::bind_many<IPlugin>().to_singleton<PluginA>().to<PluginB>());

  auto first = injector.resolve<std::vector<std::shared_ptr<IPlugin>>>();
  auto second = injector.resolve<std::vector<std::shared_ptr<IPlugin>>>();

  REQUIRE(first.size() == 2);
  REQUIRE(second.size() == 2);
  // PluginA is singleton: same pointer across resolves.
  REQUIRE(first.at(0).get() == second.at(0).get());
  // PluginB is transient: different pointer each resolve.
  REQUIRE(first.at(1).get() != second.at(1).get());
}

TEST_CASE("child injector overrides parent multi-binding when one is local", "[multi]") {
  auto parent = ctorwire::make_injector(ctorwire::bind_many<IPlugin>().to<PluginA>().to<PluginB>());

  auto child = ctorwire::make_child_injector(parent, ctorwire::bind_many<IPlugin>().to<PluginC>());

  auto plugins = child.resolve<std::vector<std::shared_ptr<IPlugin>>>();
  REQUIRE(plugins.size() == 1);
  REQUIRE(plugins.at(0)->id() == 3);
}

TEST_CASE("scoped contributions are distinct across labels and positions", "[multi]") {
  struct A {};
  struct B {};
  using Plugins = std::vector<std::shared_ptr<IPlugin>>;
  auto injector = ctorwire::make_injector(
      ctorwire::bind_many<IPlugin, A>().to_scoped<PluginA>().to_scoped<PluginA>(),
      ctorwire::bind_many<IPlugin, B>().to_scoped<PluginA>());
  ctorwire::scope request;
  const auto guard = injector.enter_scope(request);
  const auto first = injector.resolve<ctorwire::named<A, Plugins>>();
  const auto second = injector.resolve<ctorwire::named<B, Plugins>>();
  REQUIRE(first.at(0) != first.at(1));
  REQUIRE(first.at(0) != second.at(0));
  REQUIRE(first == injector.resolve<ctorwire::named<A, Plugins>>());
}

TEST_CASE("same Impl registered twice as singleton yields two independent singletons", "[multi]") {
  auto injector = ctorwire::make_injector(
      ctorwire::bind_many<IPlugin>().to_singleton<PluginA>().to_singleton<PluginA>());
  const auto first = injector.resolve<std::vector<std::shared_ptr<IPlugin>>>();
  const auto second = injector.resolve<std::vector<std::shared_ptr<IPlugin>>>();
  REQUIRE(first.at(0) != first.at(1));
  REQUIRE(first.at(0) == second.at(0));
  REQUIRE(first.at(1) == second.at(1));
}

TEST_CASE("same Impl registered twice as transient yields fresh instances per entry", "[multi]") {
  auto injector =
      ctorwire::make_injector(ctorwire::bind_many<IPlugin>().to<PluginA>().to<PluginA>());
  const auto first = injector.resolve<std::vector<std::shared_ptr<IPlugin>>>();
  const auto second = injector.resolve<std::vector<std::shared_ptr<IPlugin>>>();
  REQUIRE(first.at(0) != first.at(1));
  REQUIRE(first.at(0) != second.at(0));
}
