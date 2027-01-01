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

struct PluginD final : IPlugin {
  [[nodiscard]] int id() const override {
    return 4;
  }
};

} // namespace

TEST_CASE("bind_one_of registers each impl with a unique label", "[bind_one_of]") {
  auto injector = ctorwire::make_injector(ctorwire::bind_one_of<IPlugin, PluginA>().as_singleton(),
                                          ctorwire::bind_one_of<IPlugin, PluginB>().as_singleton(),
                                          ctorwire::bind_one_of<IPlugin, PluginC>().as_singleton());

  const auto plugins = injector.resolve_all<IPlugin>();
  REQUIRE(plugins.size() == 3);

  std::set<int> ids;
  for (const auto& p : plugins) {
    ids.insert(p->id());
  }
  REQUIRE(ids == std::set<int>{1, 2, 3});
}

TEST_CASE("bind_one_of supports per-impl lifetimes", "[bind_one_of]") {
  auto injector = ctorwire::make_injector(ctorwire::bind_one_of<IPlugin, PluginA>().as_singleton(),
                                          ctorwire::bind_one_of<IPlugin, PluginB>().as_transient());

  const auto first = injector.resolve_all<IPlugin>();
  const auto second = injector.resolve_all<IPlugin>();
  REQUIRE(first.size() == 2);
  REQUIRE(second.size() == 2);
}

TEST_CASE("resolve_all combines bind_one_of + bind_many + factory contributions", "[bind_one_of]") {
  auto injector = ctorwire::make_injector(
      ctorwire::bind_one_of<IPlugin, PluginA>().as_singleton(),
      ctorwire::bind_many<IPlugin>().to<PluginB>().to<PluginC>(),
      ctorwire::factory<std::shared_ptr<IPlugin>>([] { return std::make_shared<PluginD>(); }));

  const auto plugins = injector.resolve_all<IPlugin>();
  REQUIRE(plugins.size() == 4);

  std::set<int> ids;
  for (const auto& p : plugins) {
    ids.insert(p->id());
  }
  REQUIRE(ids == std::set<int>{1, 2, 3, 4});
}

TEST_CASE("resolve_all combines labeled to, to_ref, and instance<shared_ptr> contributions",
          "[bind_one_of]") {
  struct TagB {};
  struct TagRef {};
  struct TagInst {};
  PluginB ref_target;
  const auto external = std::make_shared<PluginC>();
  auto injector =
      ctorwire::make_injector(ctorwire::bind<IPlugin, TagB>().to<PluginB>().as_transient(),
                              ctorwire::bind<IPlugin, TagRef>().to_ref(ref_target),
                              ctorwire::instance<std::shared_ptr<IPlugin>, TagInst>(external));

  const auto plugins = injector.resolve_all<IPlugin>();
  REQUIRE(plugins.size() == 3);
  REQUIRE(plugins.at(0)->id() == 2);
  REQUIRE(plugins.at(1).get() == &ref_target);
  REQUIRE(plugins.at(2).get() == external.get());
}

TEST_CASE("differently labeled bind_many collections merge in resolve_all", "[bind_one_of]") {
  struct LabelA {};
  struct LabelB {};
  auto injector = ctorwire::make_injector(ctorwire::bind_many<IPlugin, LabelA>().to<PluginA>(),
                                          ctorwire::bind_many<IPlugin, LabelB>().to<PluginB>());
  REQUIRE(injector.resolve_all<IPlugin>().size() == 2);
}

TEST_CASE("child resolve_all includes parent contributions", "[bind_one_of]") {
  auto parent = ctorwire::make_injector(ctorwire::bind_one_of<IPlugin, PluginA>().as_singleton());
  auto child = ctorwire::make_child_injector(
      parent, ctorwire::bind_one_of<IPlugin, PluginB>().as_singleton());

  const auto plugins = child.resolve_all<IPlugin>();
  REQUIRE(plugins.size() == 2);
  REQUIRE(plugins.at(0)->id() == 1);
  REQUIRE(plugins.at(1)->id() == 2);

  std::set<int> ids;
  for (const auto& p : plugins) {
    ids.insert(p->id());
  }
  REQUIRE(ids == std::set<int>{1, 2});
}

TEST_CASE("explicit collections resolve by label and contribute to aggregation", "[bind_one_of]") {
  using Plugins = std::vector<std::shared_ptr<IPlugin>>;
  struct Extra {};
  const auto plugin = std::make_shared<PluginA>();
  auto parent = ctorwire::make_injector(ctorwire::instance<Plugins>({plugin}));
  auto child = ctorwire::make_child_injector(parent, ctorwire::factory<Plugins, Extra>([] {
                                               return Plugins{std::make_shared<PluginB>()};
                                             }));
  REQUIRE(child.resolve<Plugins>() == Plugins{plugin});
  const auto extra = child.resolve<ctorwire::named<Extra, Plugins>>();
  REQUIRE(extra.size() == 1);
  REQUIRE(extra.front()->id() == 2);
  const auto all = child.resolve_all<IPlugin>();
  REQUIRE(all.size() == 2);
  REQUIRE(all.front() == plugin);
  REQUIRE(all.back()->id() == 2);
}
